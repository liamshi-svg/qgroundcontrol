#include "AirspaceMonitor.h"

#include <algorithm>
#include <cmath>

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFutureWatcher>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLoggingCategory>
#include <QtGui/QPolygonF>

#include "AirspaceCatalog.h"
#include "AirspaceDataset.h"
#include "AudioOutput.h"

using Catalog = AirspaceCore::Catalog;

namespace {

struct AirspaceShape
{
    const Catalog::Polygon* polygon = nullptr;
    QString key;
};

/// @return Polygon that a key made of the numbers of its zone, polygon and ring stands for, nullptr if there is none
const Catalog::Polygon* polygonForKey(const QList<Catalog::Zone>& zones, const QString& key, qsizetype& ring)
{
    const QStringList numbers = key.split(u'/');
    if (numbers.size() != 3) {
        return nullptr;
    }
    const qsizetype zone = numbers[0].toInt();
    const qsizetype polygon = numbers[1].toInt();
    ring = numbers[2].toInt();
    if (zone < 0 || zone >= zones.size() || polygon < 0 || polygon >= zones[zone].polygons.size() || ring < 0 ||
        ring >= zones[zone].polygons[polygon].rings.size()) {
        return nullptr;
    }
    return &zones[zone].polygons[polygon];
}

}  // namespace

AirspaceMonitor::AirspaceMonitor(QObject* parent)
    : QObject(parent)
{
    _positionTimeout.setSingleShot(true);
    _positionTimeout.setInterval(5000);
    connect(&_positionTimeout, &QTimer::timeout, this, [this]() {
        _position = {};
        _leaveTimer.stop();
        if (_connected && _catalog) {
            _setResult(Stale);
        }
    });

    // Position noise at a boundary must not repeat the announcements, so leaving a zone only counts after a while.
    _leaveTimer.setSingleShot(true);
    _leaveTimer.setInterval(10000);
    connect(&_leaveTimer, &QTimer::timeout, this, [this]() { _announceZone(_pendingZone); });

    // Properties set from QML arrive before this runs, so the data is read once.
    QMetaObject::invokeMethod(this, &AirspaceMonitor::reload, Qt::QueuedConnection);
}

QString AirspaceMonitor::dataFolder()
{
    return AirspaceCore::sharedDataDirectory(QCoreApplication::organizationName());
}

void AirspaceMonitor::setExtraDirectory(const QString& directory)
{
    if (_extraDirectory == directory) {
        return;
    }
    _extraDirectory = directory;
    emit extraDirectoryChanged();
    if (_started) {
        reload();
    }
}

void AirspaceMonitor::setVoiceAlerts(bool voiceAlerts)
{
    if (_voiceAlerts == voiceAlerts) {
        return;
    }
    _voiceAlerts = voiceAlerts;
    _leaveTimer.stop();
    _announcedZone = Clear;
    emit voiceAlertsChanged();
    _applyPosition();
}

void AirspaceMonitor::reload()
{
    _started = true;
    const QDir deployedBin(QCoreApplication::applicationDirPath());
    QStringList paths;
    if (!_extraDirectory.isEmpty()) {
        paths.append(_extraDirectory);
    }
    paths.append(dataFolder());
    paths.append(deployedBin.filePath(QStringLiteral("../airspace")));
#ifdef Q_OS_ANDROID
    paths.append(QStringLiteral("assets:/airspace"));
#endif
    const quint64 serial = ++_loadSerial;
    auto* watcher = new QFutureWatcher<std::shared_ptr<const Catalog>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, serial]() {
        watcher->deleteLater();
        if (serial != _loadSerial) {
            return;
        }
        _catalog = watcher->result();
        _loadFinished = true;
        _redHits.clear();
        emit catalogChanged();
        _applyPosition();
    });
    watcher->setFuture(QtConcurrent::run([paths]() { return Catalog::load(paths); }));
}

QString AirspaceMonitor::dataSource() const
{
    return _catalog ? _catalog->source : QString();
}

QString AirspaceMonitor::datasetDate() const
{
    return _catalog ? _catalog->date : QString();
}

QVariantMap AirspaceMonitor::mapPolygons(double south, double west, double north, double east) const
{
    if (!_catalog || !std::isfinite(south) || !std::isfinite(west) || !std::isfinite(north) || !std::isfinite(east) ||
        south >= north || west >= east) {
        return {};
    }

    const QRectF viewport(QPointF(west, south), QPointF(east, north));
    constexpr qsizetype maximumPolygonsPerLayer = 100;
    constexpr qsizetype maximumVerticesPerLayer = 30000;
    QVariantList polygons;
    QVariantList yellowLines;
    bool limited = false;
    const auto select = [&](const QList<Catalog::Zone>& zones) {
        QList<AirspaceShape> candidates;
        qsizetype totalVertices = 0;
        for (qsizetype zone = 0; zone < zones.size(); ++zone) {
            const auto& zonePolygons = zones[zone].polygons;
            for (qsizetype i = 0; i < zonePolygons.size(); ++i) {
                const auto& polygon = zonePolygons[i];
                const QRectF& bounds = polygon.bounds;
                if (!viewport.intersects(bounds) && !viewport.intersects(bounds.translated(-360, 0)) &&
                    !viewport.intersects(bounds.translated(360, 0))) {
                    continue;
                }
                candidates.append({&polygon, QStringLiteral("%1/%2/").arg(zone).arg(i)});
                for (const auto& ring : polygon.rings) {
                    totalVertices += ring.size();
                }
            }
        }
        if (candidates.size() <= maximumPolygonsPerLayer && totalVertices <= maximumVerticesPerLayer) {
            return candidates;
        }
        limited = true;
        // Retain the most visible shapes first when viewing a large area.
        const auto visibleArea = [&](const auto* polygon) {
            const QRectF bounds = polygon->bounds;
            double area = 0;
            for (const double offset : {-360.0, 0.0, 360.0}) {
                const auto overlap = viewport.intersected(bounds.translated(offset, 0));
                area = std::max(area, overlap.width() * overlap.height());
            }
            return area;
        };
        std::stable_sort(candidates.begin(), candidates.end(),
                         [&](const AirspaceShape& left, const AirspaceShape& right) {
                             return visibleArea(left.polygon) > visibleArea(right.polygon);
                         });
        QList<AirspaceShape> selected;
        qsizetype vertices = 0;
        for (const AirspaceShape& shape : candidates) {
            if (selected.size() == maximumPolygonsPerLayer) {
                break;
            }
            qsizetype count = 0;
            for (const auto& ring : shape.polygon->rings) {
                count += ring.size();
            }
            if (vertices + count <= maximumVerticesPerLayer || selected.isEmpty()) {
                selected.append(shape);
                vertices += count;
            }
        }
        return selected;
    };

    for (const AirspaceShape& shape : select(_catalog->red)) {
        polygons.append(QString(shape.key + u'0'));
    }
    for (const AirspaceShape& shape : select(_catalog->yellow)) {
        for (qsizetype ring = 0; ring < shape.polygon->rings.size(); ++ring) {
            yellowLines.append(QString(shape.key + QString::number(ring)));
        }
    }
    return {{QStringLiteral("limited"), limited},
            {QStringLiteral("polygons"), polygons},
            {QStringLiteral("yellowLines"), yellowLines}};
}

QVariantMap AirspaceMonitor::mapPolygon(const QString& key) const
{
    qsizetype ring = 0;
    const Catalog::Polygon* const polygon = _catalog ? polygonForKey(_catalog->red, key, ring) : nullptr;
    if (!polygon) {
        return {};
    }
    QVariantList holes;
    for (qsizetype i = 1; i < polygon->rings.size(); ++i) {
        const auto& hole = polygon->rings[i];
        holes.append(QVariant::fromValue(Catalog::mapCoordinates(hole, hole.size() - 1)));
    }
    const auto& outer = polygon->rings.first();
    return {{QStringLiteral("outer"), Catalog::mapCoordinates(outer, outer.size() - 1)},
            {QStringLiteral("holes"), holes}};
}

QVariantList AirspaceMonitor::mapYellowLine(const QString& key) const
{
    qsizetype ring = 0;
    const Catalog::Polygon* const polygon = _catalog ? polygonForKey(_catalog->yellow, key, ring) : nullptr;
    return polygon ? Catalog::mapCoordinates(polygon->rings[ring], polygon->rings[ring].size()) : QVariantList();
}

void AirspaceMonitor::resetVehicle(bool connected)
{
    _connected = connected;
    _positionTimeout.stop();
    _position = {};
    _redHits.clear();
    _leaveTimer.stop();
    _announcedZone = Clear;
    _applyPosition();
}

void AirspaceMonitor::acceptPosition(const QGeoCoordinate& coordinate)
{
    if (!_connected || !coordinate.isValid()) {
        return;
    }
    _positionTimeout.start();
    if (coordinate.latitude() == _position.latitude() && coordinate.longitude() == _position.longitude()) {
        return;
    }
    _position = coordinate;
    _applyPosition();
}

void AirspaceMonitor::_applyPosition()
{
    if (!_loadFinished) {
        _setResult(Loading);
        return;
    }
    if (!_catalog) {
        _setResult(MissingData);
        return;
    }
    if (!_connected || !_position.isValid()) {
        _setResult(_connected ? WaitingForPosition : Disconnected);
        return;
    }

    const QPointF point(_position.longitude(), _position.latitude());
    const auto red = Catalog::hits(_catalog->red, point);
    const auto yellow = Catalog::hits(_catalog->yellow, point);
    QSet<QString> ids;
    QStringList details;
    QStringList newReasons;
    for (const auto* zone : red) {
        ids.insert(zone->id);
        details.append(zone->detail);
        if (!_redHits.contains(zone->id)) {
            newReasons.append(zone->detail);
        }
    }
    for (const auto* zone : yellow) {
        details.append(zone->detail);
    }
    _redHits = std::move(ids);
    const State zone = !red.isEmpty() ? Red : (!yellow.isEmpty() ? Yellow : Clear);
    _setResult(zone, std::move(details));
    _updateAnnouncedZone(zone);
    if (!newReasons.isEmpty()) {
        emit redAlert(newReasons);
    }
}

void AirspaceMonitor::_updateAnnouncedZone(State zone)
{
    if (!_voiceAlerts) {
        return;
    }
    // Clear, Yellow and Red are ordered by severity
    if (zone >= _announcedZone) {
        _leaveTimer.stop();
        if (zone > _announcedZone) {
            _announceZone(zone);
        }
    } else if (!_leaveTimer.isActive() || zone != _pendingZone) {
        _pendingZone = zone;
        _leaveTimer.start();
    }
}

void AirspaceMonitor::_announceZone(State zone)
{
    QString message;
    if (zone == Red) {
        message = tr("Warning, the vehicle has entered a no-fly zone");
    } else if (zone == Yellow) {
        message = _announcedZone == Red ? tr("The vehicle has left the no-fly zone and is in a restricted zone")
                                        : tr("Caution, the vehicle has entered a restricted zone");
    } else {
        message = _announcedZone == Red ? tr("The vehicle has left the no-fly zone")
                                        : tr("The vehicle has left the restricted zone");
    }
    _announcedZone = zone;
    AudioOutput::instance()->say(message);
    emit zoneAnnounced(message);
}

void AirspaceMonitor::_setResult(State state, QStringList details)
{
    if (_state != state || _details != details) {
        _state = state;
        _details = std::move(details);
        emit resultChanged();
    }
}

#include "AirspaceMonitor.h"

#include <algorithm>
#include <cmath>

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFutureWatcher>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLoggingCategory>
#include <QtCore/QStandardPaths>
#include <QtCore/QtMath>
#include <QtGui/QPolygonF>

#include "AirspaceCatalog.h"
#include "AirspaceDataset.h"
#include "AppMessages.h"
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

/// Newest data first, so that data added by hand once does not hide what a newer app or an update brings
QStringList newestDataFirst(QStringList folders)
{
    const auto retrieved = [](const QString& folder) {
        const auto time = QDateTime::fromString(AirspaceCore::readInstalled(folder).retrievedAt, Qt::ISODate);
        // A date to come stems from a wrong clock, and would keep out all later data
        return time.isValid() && time <= QDateTime::currentDateTime().addDays(1) ? time.toSecsSinceEpoch() : 0;
    };
    QHash<QString, qint64> times;
    for (const QString& folder : std::as_const(folders)) {
        times.insert(folder, retrieved(folder));
    }
    std::stable_sort(folders.begin(), folders.end(),
                     [&times](const QString& a, const QString& b) { return times.value(a) > times.value(b); });
    return folders;
}

constexpr double kLookaheadSeconds = 15.;
constexpr double kMinimumApproachSpeed = 0.5;
/// What an approach takes to be over, so that a wavering course does not repeat its alerts
constexpr int kApproachOverMSecs = 10000;

/// Distance in m to begin to stop at: the delay of the link, gentle braking and a margin for the position error
double stoppingDistance(double speed)
{
    constexpr double delay = 1.5;
    constexpr double deceleration = 2.;
    constexpr double margin = 20.;
    return (speed * delay) + (speed * speed / (2. * deceleration)) + margin;
}

struct ZoneAhead
{
    const Catalog::Zone* zone = nullptr;
    double share = 2.;  ///< Of the way, 0 to 1
};

/// @return Zone that the way from one point to the other enters first
ZoneAhead firstZoneOnWay(const QList<Catalog::Zone>& zones, const QPointF& from, const QPointF& to)
{
    ZoneAhead first;
    const QPointF way = to - from;
    // A rectangle without a width intersects nothing
    const QRectF area = QRectF(from, to).normalized().adjusted(-1e-9, -1e-9, 1e-9, 1e-9);
    const auto cross = [](const QPointF& a, const QPointF& b) { return (a.x() * b.y()) - (a.y() * b.x()); };
    for (const Catalog::Zone& zone : zones) {
        for (const Catalog::Polygon& polygon : zone.polygons) {
            if (!polygon.bounds.intersects(area)) {
                continue;
            }
            for (const QPolygonF& ring : polygon.rings) {
                for (qsizetype i = 1; i < ring.size(); ++i) {
                    const QPointF edge = ring[i] - ring[i - 1];
                    const double divisor = cross(way, edge);
                    if (divisor == 0.) {
                        continue;
                    }
                    const QPointF start = ring[i - 1] - from;
                    const double share = cross(start, edge) / divisor;
                    const double alongEdge = cross(start, way) / divisor;
                    if (share >= 0. && share <= 1. && alongEdge >= 0. && alongEdge <= 1. && share < first.share) {
                        first = {&zone, share};
                    }
                }
            }
        }
    }
    return first;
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
        _setApproach(Clear);
        if (_connected && _catalog) {
            _setResult(Stale);
        }
    });

    // Position noise at a boundary must not repeat the announcements, so leaving a zone only counts after a while.
    _leaveTimer.setSingleShot(true);
    _leaveTimer.setInterval(10000);
    connect(&_leaveTimer, &QTimer::timeout, this, [this]() { _announceZone(_pendingZone); });

    _approachOverTimer.setSingleShot(true);
    _approachOverTimer.setInterval(kApproachOverMSecs);
    connect(&_approachOverTimer, &QTimer::timeout, this, [this]() {
        _announcedApproach = Clear;
        _stopRequested = false;
    });

    // Properties set from QML arrive before this runs, so the data is read once.
    QMetaObject::invokeMethod(this, &AirspaceMonitor::reload, Qt::QueuedConnection);
}

QString AirspaceMonitor::dataFolder()
{
    return AirspaceCore::sharedDataDirectory(QCoreApplication::organizationName());
}

QString AirspaceMonitor::updateFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("airspace"));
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
    paths.append(updateFolder());
    paths.append(dataFolder());
    paths.append(deployedBin.filePath(QStringLiteral("../airspace")));
    if (!QGC::runningUnitTests()) {
        paths.append(QStringLiteral(":/airspace"));
    }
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
        _yellowHits.clear();
        emit catalogChanged();
        _applyPosition();
    });
    watcher->setFuture(QtConcurrent::run([paths]() { return Catalog::load(newestDataFirst(paths)); }));
}

QString AirspaceMonitor::dataSource() const
{
    return _catalog ? _catalog->source : QString();
}

QString AirspaceMonitor::datasetDate() const
{
    return _catalog ? _catalog->date : QString();
}

QVariantMap AirspaceMonitor::lookup(const QGeoCoordinate& coordinate) const
{
    State state = _loadFinished ? MissingData : Loading;
    QStringList details;
    if (_catalog && coordinate.isValid()) {
        const QPointF point(coordinate.longitude(), coordinate.latitude());
        const auto red = Catalog::hits(_catalog->red, point);
        const auto yellow = Catalog::hits(_catalog->yellow, point);
        state = !red.isEmpty() ? Red : (!yellow.isEmpty() ? Yellow : Clear);
        for (const Catalog::Zone* zone : red + yellow) {
            details.append(zone->detail);
        }
    }
    return {{QStringLiteral("state"), static_cast<int>(state)}, {QStringLiteral("details"), details}};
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
    _yellowHits.clear();
    _leaveTimer.stop();
    _announcedZone = Clear;
    _approachOverTimer.stop();
    _announcedApproach = Clear;
    _stopRequested = false;
    _setApproach(Clear);
    _applyPosition();
}

void AirspaceMonitor::acceptPosition(const QGeoCoordinate& coordinate, qreal velocityNorth, qreal velocityEast)
{
    if (!_connected || !coordinate.isValid()) {
        return;
    }
    _positionTimeout.start();
    const QPointF velocity(velocityEast, velocityNorth);
    if (coordinate.latitude() == _position.latitude() && coordinate.longitude() == _position.longitude() &&
        velocity == _velocity) {
        return;
    }
    _position = coordinate;
    _velocity = velocity;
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
    QSet<QString> yellowIds;
    QStringList newYellowReasons;
    for (const auto* zone : yellow) {
        yellowIds.insert(zone->id);
        details.append(zone->detail);
        if (!_yellowHits.contains(zone->id)) {
            newYellowReasons.append(zone->detail);
        }
    }
    _redHits = std::move(ids);
    _yellowHits = std::move(yellowIds);
    const State zone = !red.isEmpty() ? Red : (!yellow.isEmpty() ? Yellow : Clear);
    _setResult(zone, std::move(details));
    _updateAnnouncedZone(zone);
    _updateApproach(zone);
    if (!newYellowReasons.isEmpty()) {
        emit yellowAlert(newYellowReasons);
    }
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
    _say(message);
}

void AirspaceMonitor::_updateApproach(State zone)
{
    const double speed = std::hypot(_velocity.x(), _velocity.y());
    ZoneAhead ahead;
    State aheadZone = Clear;
    double lookaheadSeconds = kLookaheadSeconds;
    if (zone != Red && speed >= kMinimumApproachSpeed) {
        // A slow vehicle covers less than its stopping distance in the usual time
        lookaheadSeconds = std::max(kLookaheadSeconds, stoppingDistance(speed) / speed);
        constexpr double metersPerDegree = 111320.;
        const QPointF from(_position.longitude(), _position.latitude());
        const double longitudeScale = std::max(0.01, std::cos(qDegreesToRadians(from.y())));
        const QPointF to =
            from + QPointF(_velocity.x() / longitudeScale, _velocity.y()) * (lookaheadSeconds / metersPerDegree);
        ahead = firstZoneOnWay(_catalog->red, from, to);
        if (ahead.zone) {
            aheadZone = Red;
        } else if (zone == Clear) {
            ahead = firstZoneOnWay(_catalog->yellow, from, to);
            aheadZone = ahead.zone ? Yellow : Clear;
        }
    }
    if (aheadZone == Clear) {
        _setApproach(Clear);
        if (!_approachOverTimer.isActive() && _announcedApproach != Clear) {
            _approachOverTimer.start();
        }
        return;
    }

    const double seconds = ahead.share * lookaheadSeconds;
    _setApproach(aheadZone, qCeil(seconds), ahead.zone->detail);
    if (aheadZone >= _announcedApproach) {
        _approachOverTimer.stop();
    } else if (!_approachOverTimer.isActive()) {
        _approachOverTimer.start();
    }
    if (aheadZone > _announcedApproach) {
        _announcedApproach = aheadZone;
        if (_voiceAlerts) {
            _say(aheadZone == Red ? tr("Warning, no-fly zone ahead") : tr("Caution, restricted zone ahead"));
        }
    }
    if (aheadZone == Red && !_stopRequested && seconds * speed <= stoppingDistance(speed)) {
        _stopRequested = true;
        emit stopNeeded();
    }
}

void AirspaceMonitor::_setApproach(State zone, int seconds, const QString& detail)
{
    if (_approachZone != zone || _approachSeconds != seconds || _approachDetail != detail) {
        _approachZone = zone;
        _approachSeconds = seconds;
        _approachDetail = detail;
        emit approachChanged();
    }
}

void AirspaceMonitor::announceStop()
{
    if (_voiceAlerts) {
        _say(tr("The vehicle was stopped before a no-fly zone"));
    }
}

void AirspaceMonitor::_say(const QString& message)
{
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

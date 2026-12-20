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

using Catalog = AirspaceCore::Catalog;

AirspaceMonitor::AirspaceMonitor(QObject* parent)
    : QObject(parent)
{
    _positionTimeout.setSingleShot(true);
    _positionTimeout.setInterval(5000);
    connect(&_positionTimeout, &QTimer::timeout, this, [this]() {
        _position = {};
        if (_connected && _catalog) {
            _setResult(Stale);
        }
    });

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
        QList<const Catalog::Polygon*> candidates;
        qsizetype totalVertices = 0;
        for (const auto& zone : zones) {
            for (const auto& polygon : zone.polygons) {
                const QRectF& bounds = polygon.bounds;
                if (!viewport.intersects(bounds) && !viewport.intersects(bounds.translated(-360, 0)) &&
                    !viewport.intersects(bounds.translated(360, 0))) {
                    continue;
                }
                candidates.append(&polygon);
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
                         [&](const auto* left, const auto* right) { return visibleArea(left) > visibleArea(right); });
        QList<const Catalog::Polygon*> selected;
        qsizetype vertices = 0;
        for (const auto* polygon : candidates) {
            if (selected.size() == maximumPolygonsPerLayer) {
                break;
            }
            qsizetype count = 0;
            for (const auto& ring : polygon->rings) {
                count += ring.size();
            }
            if (vertices + count <= maximumVerticesPerLayer || selected.isEmpty()) {
                selected.append(polygon);
                vertices += count;
            }
        }
        return selected;
    };

    const auto red = select(_catalog->red);
    for (const auto* polygon : red) {
        QVariantList holes;
        for (qsizetype i = 1; i < polygon->rings.size(); ++i) {
            const auto& ring = polygon->rings[i];
            holes.append(QVariant::fromValue(Catalog::mapCoordinates(ring, ring.size() - 1)));
        }
        const auto& outer = polygon->rings.first();
        polygons.append(QVariantMap{{QStringLiteral("red"), true},
                                    {QStringLiteral("outer"), Catalog::mapCoordinates(outer, outer.size() - 1)},
                                    {QStringLiteral("holes"), holes}});
    }
    for (const auto* polygon : select(_catalog->yellow)) {
        for (const auto& ring : polygon->rings) {
            yellowLines.append(QVariant::fromValue(Catalog::mapCoordinates(ring, ring.size())));
        }
    }
    return {{QStringLiteral("limited"), limited},
            {QStringLiteral("polygons"), polygons},
            {QStringLiteral("yellowLines"), yellowLines}};
}

void AirspaceMonitor::resetVehicle(bool connected)
{
    _connected = connected;
    _positionTimeout.stop();
    _position = {};
    _redHits.clear();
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
    _setResult(!red.isEmpty() ? Red : (!yellow.isEmpty() ? Yellow : Clear), std::move(details));
    if (!newReasons.isEmpty()) {
        emit redAlert(newReasons);
    }
}

void AirspaceMonitor::_setResult(State state, QStringList details)
{
    if (_state != state || _details != details) {
        _state = state;
        _details = std::move(details);
        emit resultChanged();
    }
}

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
#include <QtCore/QStandardPaths>
#include <QtGui/QPolygonF>

Q_LOGGING_CATEGORY(airspaceDataLog, "qgc.airspace.data")

struct AirspaceMonitor::Catalog
{
    struct Polygon
    {
        QList<QPolygonF> rings;
        QRectF bounds;
    };

    struct Zone
    {
        QString id;
        QString detail;
        QList<Polygon> polygons;
    };

    QString date;
    QList<Zone> red;
    QList<Zone> yellow;

    static QJsonObject readObject(const QString& path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024 * 1024) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }

    static bool readZones(const QDir& dir, const QString& layer, int expectedCount, QList<Zone>& zones)
    {
        const auto collection = readObject(dir.filePath(layer + QStringLiteral(".geojson")));
        const auto features = collection.value(QStringLiteral("features")).toArray();
        if (collection.value(QStringLiteral("type")).toString() != QStringLiteral("FeatureCollection") ||
            expectedCount <= 0 || features.size() != expectedCount) {
            qCWarning(airspaceDataLog) << layer << "feature count" << features.size() << "expected" << expectedCount;
            return false;
        }

        QSet<QString> ids;
        for (const auto& entry : features) {
            const auto feature = entry.toObject();
            const QString id = feature.value(QStringLiteral("id")).toVariant().toString();
            if (id.isEmpty() || ids.contains(id)) {
                qCWarning(airspaceDataLog) << layer << "missing or duplicate feature ID" << id;
                return false;
            }
            ids.insert(id);
            const auto properties = feature.value(QStringLiteral("properties")).toObject();
            const QString name = properties.value(QStringLiteral("name"))
                                     .toString(properties.value(QStringLiteral("空域名稱")).toString(id));
            const QString reason = properties.value(QStringLiteral("空域說明"))
                                       .toString(properties.value(QStringLiteral("description")).toString());
            const QString authority = properties.value(QStringLiteral("主管機關名稱")).toString();
            QStringList detail{name};
            if (!authority.isEmpty()) {
                detail.append(authority);
            }
            if (!reason.isEmpty()) {
                detail.append(reason);
            }
            Zone zone{id, detail.join(u'\n'), {}};
            const auto geometry = feature.value(QStringLiteral("geometry")).toObject();
            const auto type = geometry.value(QStringLiteral("type")).toString();
            const auto coordinates = geometry.value(QStringLiteral("coordinates")).toArray();
            if (coordinates.isEmpty() ||
                (type != QStringLiteral("Polygon") && type != QStringLiteral("MultiPolygon"))) {
                qCWarning(airspaceDataLog) << layer << id << "unsupported geometry" << type;
                return false;
            }
            QJsonArray polygons;
            if (type == QStringLiteral("Polygon")) {
                polygons.append(coordinates);
            } else {
                polygons = coordinates;
            }
            for (const auto& polygonValue : polygons) {
                Polygon polygon;
                for (const auto& ringValue : polygonValue.toArray()) {
                    QPolygonF ring;
                    for (const auto& pointValue : ringValue.toArray()) {
                        const auto pair = pointValue.toArray();
                        if (pair.size() < 2 || !pair[0].isDouble() || !pair[1].isDouble()) {
                            qCWarning(airspaceDataLog) << layer << id << "invalid position tuple";
                            return false;
                        }
                        const QPointF point(pair[0].toDouble(), pair[1].toDouble());
                        if (!QGeoCoordinate(point.y(), point.x()).isValid()) {
                            qCWarning(airspaceDataLog) << layer << id << "coordinate out of range";
                            return false;
                        }
                        ring.append(point);
                    }
                    if (ring.size() < 4 || ring.first() != ring.last()) {
                        qCWarning(airspaceDataLog) << layer << id << "invalid polygon ring";
                        return false;
                    }
                    polygon.rings.append(std::move(ring));
                }
                if (polygon.rings.isEmpty()) {
                    qCWarning(airspaceDataLog) << layer << id << "empty polygon";
                    return false;
                }
                polygon.bounds = polygon.rings.first().boundingRect();
                zone.polygons.append(std::move(polygon));
            }
            zones.append(std::move(zone));
        }
        return true;
    }

    static std::shared_ptr<const Catalog> load(const QStringList& directories)
    {
        for (const auto& path : directories) {
            const QDir dir(path);
            const auto manifest = readObject(dir.filePath(QStringLiteral("source-manifest.json")));
            if (manifest.isEmpty()) {
                continue;
            }
            auto catalog = std::make_shared<Catalog>();
            catalog->date = manifest.value(QStringLiteral("retrieved_at")).toString().left(10);
            if (!catalog->date.isEmpty() &&
                readZones(
                    dir, QStringLiteral("red"),
                    manifest.value(QStringLiteral("red")).toObject().value(QStringLiteral("loaded_count")).toInt(),
                    catalog->red) &&
                readZones(
                    dir, QStringLiteral("yellow"),
                    manifest.value(QStringLiteral("yellow")).toObject().value(QStringLiteral("loaded_count")).toInt(),
                    catalog->yellow)) {
                return catalog;
            }
            qCWarning(airspaceDataLog) << "Could not load airspace data at" << dir.absolutePath();
        }
        return {};
    }

    static bool onBoundary(const QPolygonF& ring, const QPointF& point)
    {
        constexpr double tolerance = 1e-10;
        for (qsizetype i = 1; i < ring.size(); ++i) {
            const QPointF edge = ring[i] - ring[i - 1];
            const QPointF delta = point - ring[i - 1];
            const double length = std::hypot(edge.x(), edge.y());
            if (length == 0.0) {
                continue;
            }
            const double along = QPointF::dotProduct(delta, edge) / length;
            if (along >= -tolerance && along <= length + tolerance &&
                std::abs(edge.x() * delta.y() - edge.y() * delta.x()) <= tolerance * length) {
                return true;
            }
        }
        return false;
    }

    static bool covers(const Polygon& polygon, const QPointF& point)
    {
        if (!polygon.bounds.contains(point)) {
            return false;
        }
        const auto& outer = polygon.rings.first();
        if (onBoundary(outer, point)) {
            return true;
        }
        if (!outer.containsPoint(point, Qt::OddEvenFill)) {
            return false;
        }
        for (qsizetype i = 1; i < polygon.rings.size(); ++i) {
            const auto& hole = polygon.rings[i];
            if (onBoundary(hole, point)) {
                return true;
            }
            if (hole.containsPoint(point, Qt::OddEvenFill)) {
                return false;
            }
        }
        return true;
    }

    static QList<const Zone*> hits(const QList<Zone>& zones, const QPointF& point)
    {
        QList<const Zone*> result;
        for (const auto& zone : zones) {
            for (const auto& polygon : zone.polygons) {
                if (covers(polygon, point)) {
                    result.append(&zone);
                    break;
                }
            }
        }
        return result;
    }

    static QVariantList mapCoordinates(const QPolygonF& path, qsizetype count)
    {
        QVariantList coordinates;
        coordinates.reserve(count);
        for (qsizetype i = 0; i < count; ++i) {
            coordinates.append(QVariant::fromValue(QGeoCoordinate(path[i].y(), path[i].x())));
        }
        return coordinates;
    }
};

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

    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QDir deployedBin(QCoreApplication::applicationDirPath());
    QStringList paths{QDir(appData).filePath(QStringLiteral("airspace")),
                      deployedBin.filePath(QStringLiteral("../airspace"))};
#ifdef Q_OS_ANDROID
    paths.append(QStringLiteral("assets:/airspace"));
#endif
    auto* watcher = new QFutureWatcher<std::shared_ptr<const Catalog>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]() {
        _catalog = watcher->result();
        _loadFinished = true;
        watcher->deleteLater();
        emit catalogChanged();
        _applyPosition();
    });
    watcher->setFuture(QtConcurrent::run([paths]() { return Catalog::load(paths); }));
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

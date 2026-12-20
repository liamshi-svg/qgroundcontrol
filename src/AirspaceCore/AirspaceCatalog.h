#pragma once

#include <algorithm>
#include <cmath>
#include <memory>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QLoggingCategory>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QVariantList>
#include <QtGui/QPolygonF>
#include <QtPositioning/QGeoCoordinate>

Q_DECLARE_LOGGING_CATEGORY(airspaceDataLog)

namespace AirspaceCore {

/// The airspace zones loaded from one data folder. Shared by TTGCS and the airspace updater, so that both
/// accept exactly the same data.
struct Catalog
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
    QString source;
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

    static bool readZone(const QString& layer, const QJsonObject& feature, const QString& id, Zone& zone)
    {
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
        zone = Zone{id, detail.join(u'\n'), {}};
        const auto geometry = feature.value(QStringLiteral("geometry")).toObject();
        const auto type = geometry.value(QStringLiteral("type")).toString();
        const auto coordinates = geometry.value(QStringLiteral("coordinates")).toArray();
        if (coordinates.isEmpty() || (type != QStringLiteral("Polygon") && type != QStringLiteral("MultiPolygon"))) {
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
        return true;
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
            Zone zone;
            if (!readZone(layer, feature, id, zone)) {
                return false;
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
            catalog->source = dir.absolutePath();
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

    /// True when the loader accepts this GeoJSON feature. It needs a unique, non-empty id.
    static bool isUsableFeature(const QJsonObject& feature)
    {
        const QString id = feature.value(QStringLiteral("id")).toVariant().toString();
        Zone zone;
        return !id.isEmpty() && readZone(QStringLiteral("feature"), feature, id, zone);
    }

    /// True when the folder holds a manifest and layers that can be loaded.
    static bool validateDirectory(const QString& directory) { return static_cast<bool>(load({directory})); }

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

}  // namespace AirspaceCore

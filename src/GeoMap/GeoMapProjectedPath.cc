/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "GeoMapProjectedPath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include <QtCore/QPointF>
#include <QtCore/QtMath>

#include "GeoMapCamera.h"
#include "GeoScene.h"
#include "SurfacePatchModel.h"
#include "TileMath.h"

namespace {

constexpr double kFootprintMinHeight = 2.0;
constexpr double kFootprintMaxDistance = 500.0;
constexpr double kFootprintMaxHeights = 10.0;
constexpr int kFootprintEdgeSegments = 4;  // the edges follow the terrain

}  // namespace

GeoMapProjectedPath::GeoMapProjectedPath(QObject* parent) : QObject(parent) {}

void GeoMapProjectedPath::setCoordinates(const QVariantList& coordinates)
{
    if (coordinates == _coordinates) {
        return;
    }
    _coordinates = coordinates;
    _rebuild();
    emit coordinatesChanged();
}

void GeoMapProjectedPath::setScene(GeoScene* scene)
{
    if (scene == _scene) {
        return;
    }
    if (_scene) {
        disconnect(_scene, nullptr, this, nullptr);
    }
    _scene = scene;
    if (_scene) {
        connect(_scene, &GeoScene::sceneOriginChanged, this, &GeoMapProjectedPath::_rebuild);
        connect(_scene, &GeoScene::terrainScaleChanged, this, &GeoMapProjectedPath::_rebuild);
        connect(_scene, &GeoScene::cameraChanged, this, &GeoMapProjectedPath::_connectCamera);
        connect(_scene, &QObject::destroyed, this, [this] {
            _scene = nullptr;
            _connectCamera();
            emit sceneChanged();
        });
    }
    _connectCamera();
    emit sceneChanged();
}

void GeoMapProjectedPath::setSurfaceModel(SurfacePatchModel* surfaceModel)
{
    if (surfaceModel == _surfaceModel) {
        return;
    }
    if (_surfaceModel) {
        disconnect(_surfaceModel, nullptr, this, nullptr);
    }
    _surfaceModel = surfaceModel;
    if (_surfaceModel) {
        connect(_surfaceModel, &SurfacePatchModel::terrainHeightsChanged, this,
                &GeoMapProjectedPath::_terrainHeightsChanged);
        connect(_surfaceModel, &QObject::destroyed, this, [this] {
            _surfaceModel = nullptr;
            _rebuild();
            emit surfaceModelChanged();
        });
    }
    _rebuild();
    emit surfaceModelChanged();
}

void GeoMapProjectedPath::setAltitudeMode(GeoMapItem::AltitudeMode mode)
{
    if (mode == _altitudeMode) {
        return;
    }
    _altitudeMode = mode;
    _rebuild();
    emit altitudeModeChanged();
}

void GeoMapProjectedPath::_connectCamera()
{
    GeoMapCamera* const camera = _scene ? _scene->camera() : nullptr;
    if (camera == _connectedCamera) {
        _rebuild();
        return;
    }
    if (_connectedCamera) {
        disconnect(_connectedCamera, nullptr, this, nullptr);
    }
    _connectedCamera = camera;
    if (_connectedCamera) {
        connect(_connectedCamera, &GeoMapCamera::scenePoseChanged, this, &GeoMapProjectedPath::_rebuild);
        connect(_connectedCamera, &GeoMapCamera::viewportSizeChanged, this, &GeoMapProjectedPath::_rebuild);
        connect(_connectedCamera, &GeoMapCamera::fieldOfViewChanged, this, &GeoMapProjectedPath::_rebuild);
        connect(_connectedCamera, &QObject::destroyed, this, [this] {
            _connectedCamera = nullptr;
            _rebuild();
        });
    }
    _rebuild();
}

void GeoMapProjectedPath::_terrainHeightsChanged()
{
    if (_altitudeMode == GeoMapItem::AltitudeMode::ClampToGround) {
        _rebuild();
    }
}

void GeoMapProjectedPath::_rebuild()
{
    QVariantList points;
    points.reserve(_coordinates.size());
    bool allProjected = !_coordinates.isEmpty();
    QVariantList lines;
    QVariantList line;
    const auto endLine = [&lines, &line] {
        if (!line.isEmpty()) {
            lines.append(QVariant(line));
            line.clear();
        }
    };
    // The point before, unless the line was ended there
    std::optional<QPointF> previousWorld;
    double previousSceneZ = 0.0;

    GeoMapCamera* const camera = _scene ? _scene->camera() : nullptr;

    for (const QVariant& variant : std::as_const(_coordinates)) {
        const QGeoCoordinate coordinate = variant.value<QGeoCoordinate>();
        if (!_scene || !camera || !coordinate.isValid()) {
            allProjected = false;
            endLine();
            previousWorld.reset();
            continue;
        }

        double altitude = 0.0;
        if (_altitudeMode == GeoMapItem::AltitudeMode::Absolute) {
            altitude = std::isfinite(coordinate.altitude()) ? coordinate.altitude() : 0.0;
        } else if (_surfaceModel) {
            altitude = _surfaceModel->terrainHeightAt(coordinate);
        }

        const QPointF world = TileMath::geoToWorld(coordinate);
        const double sceneZ = altitude * _scene->verticalScale() * _scene->terrainScale();
        if (previousWorld) {
            const auto segment = camera->worldSegmentToScreen(*previousWorld, previousSceneZ, world, sceneZ);
            if (segment) {
                if (line.isEmpty()) {
                    line.append(segment->from);
                }
                line.append(segment->to);
            }
            if (!segment || segment->toCut) {
                endLine();
            }
        }
        previousWorld = world;
        previousSceneZ = sceneZ;

        const auto screen = camera->worldToScreen(world, sceneZ);
        if (!screen) {
            allProjected = false;
            continue;
        }
        points.append(*screen);
    }

    if (points != _screenPoints) {
        _screenPoints = points;
        emit screenPointsChanged();
    }
    if (allProjected != _projected) {
        _projected = allProjected;
        emit projectedChanged();
    }
    endLine();
    if (lines != _screenLines) {
        _screenLines = lines;
        emit screenLinesChanged();
    }
}

QVariantList GeoMapProjectedPath::circleCoordinates(const QGeoCoordinate& center, double radiusMeters, int segments)
{
    QVariantList coordinates;
    if (!center.isValid() || radiusMeters <= 0.0 || segments < 3) {
        return coordinates;
    }
    coordinates.reserve(segments + 1);
    for (int i = 0; i <= segments; ++i) {
        const double azimuth = (360.0 * i) / segments;
        coordinates.append(QVariant::fromValue(center.atDistanceAndAzimuth(radiusMeters, azimuth)));
    }
    return coordinates;
}

QVariantList GeoMapProjectedPath::footprintCoordinates(const QGeoCoordinate& position, double azimuth, double pitch,
                                                       double height, double horizontalFov, double verticalFov)
{
    const auto isFov = [](double degrees) { return (degrees > 0.0) && (degrees < 180.0); };
    if (!position.isValid() || !std::isfinite(azimuth) || !std::isfinite(pitch) || !(height >= kFootprintMinHeight) ||
        !std::isfinite(height) || !isFov(horizontalFov) || !isFov(verticalFov)) {
        return {};
    }

    // Each row of the picture sees a line across the ground, at one angle below the horizon
    const double center = qDegreesToRadians(pitch);
    const double halfVertical = qDegreesToRadians(verticalFov) / 2.0;
    const double cut = std::atan(height / std::min(height * kFootprintMaxHeights, kFootprintMaxDistance));
    const double nearRow = std::max(center - halfVertical, cut - M_PI);
    const double farRow = std::min(center + halfVertical, -cut);
    if (nearRow >= farRow) {
        return {};
    }

    // x to the right of the vehicle and y ahead of it, as the camera looks
    const auto rowEnd = [&](double row, double side) {
        const double range = height / -std::sin(row);
        const double depth = range * std::cos(row - center);
        return QPointF(side * depth * std::tan(qDegreesToRadians(horizontalFov) / 2.0), range * std::cos(row));
    };
    const std::array corners{rowEnd(nearRow, -1.0), rowEnd(farRow, -1.0), rowEnd(farRow, 1.0), rowEnd(nearRow, 1.0)};

    QVariantList ring;
    ring.reserve((corners.size() * kFootprintEdgeSegments) + 1);
    for (size_t corner = 0; corner < corners.size(); ++corner) {
        const QPointF& from = corners[corner];
        const QPointF& to = corners[(corner + 1) % corners.size()];
        for (int segment = 0; segment < kFootprintEdgeSegments; ++segment) {
            const QPointF point = from + ((to - from) * segment / kFootprintEdgeSegments);
            const double bearing = azimuth + qRadiansToDegrees(std::atan2(point.x(), point.y()));
            ring.append(QVariant::fromValue(position.atDistanceAndAzimuth(std::hypot(point.x(), point.y()), bearing)));
        }
    }
    ring.append(ring.first());
    return ring;
}

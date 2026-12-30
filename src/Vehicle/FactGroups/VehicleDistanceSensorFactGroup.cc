#include "VehicleDistanceSensorFactGroup.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "MAVLinkLib.h"
#include "Vehicle.h"

VehicleDistanceSensorFactGroup::VehicleDistanceSensorFactGroup(QObject *parent)
    : FactGroup(1000, QStringLiteral(":/json/Vehicle/DistanceSensorFact.json"), parent)
{
    _addFact(&_rotationNoneFact);
    _addFact(&_rotationYaw45Fact);
    _addFact(&_rotationYaw90Fact);
    _addFact(&_rotationYaw135Fact);
    _addFact(&_rotationYaw180Fact);
    _addFact(&_rotationYaw225Fact);
    _addFact(&_rotationYaw270Fact);
    _addFact(&_rotationYaw315Fact);
    _addFact(&_rotationPitch90Fact);
    _addFact(&_rotationPitch270Fact);
    _addFact(&_minDistanceFact);
    _addFact(&_maxDistanceFact);

    _outdatedTimer.setInterval(PROXIMITY_TIMEOUT / 6);
    (void) connect(&_outdatedTimer, &QTimer::timeout, this, &VehicleDistanceSensorFactGroup::_clearOutdated);
}

void VehicleDistanceSensorFactGroup::handleMessage(Vehicle *vehicle, const mavlink_message_t &message)
{
    switch (message.msgid) {
        case MAVLINK_MSG_ID_DISTANCE_SENSOR:
            _handleDistanceSensor(message);
            break;
        case MAVLINK_MSG_ID_OBSTACLE_DISTANCE:
            _handleObstacleDistance(vehicle, message);
            break;
        default:
            break;
    }
}

void VehicleDistanceSensorFactGroup::_handleDistanceSensor(const mavlink_message_t& message)
{
    mavlink_distance_sensor_t distanceSensor{};
    mavlink_msg_distance_sensor_decode(&message, &distanceSensor);

    struct orientation2Fact_s {
        const MAV_SENSOR_ORIENTATION orientation;
        Fact *fact;
    };

    const orientation2Fact_s rgOrientation2Fact[] = {
        { MAV_SENSOR_ROTATION_NONE, rotationNone() },
        { MAV_SENSOR_ROTATION_YAW_45, rotationYaw45() },
        { MAV_SENSOR_ROTATION_YAW_90, rotationYaw90() },
        { MAV_SENSOR_ROTATION_YAW_135, rotationYaw135() },
        { MAV_SENSOR_ROTATION_YAW_180, rotationYaw180() },
        { MAV_SENSOR_ROTATION_YAW_225, rotationYaw225() },
        { MAV_SENSOR_ROTATION_YAW_270, rotationYaw270() },
        { MAV_SENSOR_ROTATION_YAW_315, rotationYaw315() },
        { MAV_SENSOR_ROTATION_PITCH_90, rotationPitch90() },
        { MAV_SENSOR_ROTATION_PITCH_270, rotationPitch270() },
    };

    for (const orientation2Fact_s &orientation2Fact : rgOrientation2Fact) {
        if (orientation2Fact.orientation == distanceSensor.orientation) {
            orientation2Fact.fact->setRawValue(distanceSensor.current_distance / 100.0); // cm to meters
            break;
        }
    }

    // The orientations around the vehicle are the first ones of the enum, in the order of _sectorFacts
    const bool around = distanceSensor.orientation < _sectorFacts.size();

    _setTelemetryAvailable(true);

    if (around) {
        SectorReading& reading = _distanceSensorReadings[distanceSensor.orientation];
        reading.meters = distanceSensor.current_distance / 100.0;
        reading.age.start();
        _setProximityRange(distanceSensor.min_distance / 100.0, distanceSensor.max_distance / 100.0);
        _updateSectors();
    } else if (!_proximityAvailable) {
        // One below the vehicle has another range, which must not replace that of the ones around it
        minDistance()->setRawValue(distanceSensor.min_distance / 100.0);
        maxDistance()->setRawValue(distanceSensor.max_distance / 100.0);
    }
}

void VehicleDistanceSensorFactGroup::_handleObstacleDistance(Vehicle* vehicle, const mavlink_message_t& message)
{
    mavlink_obstacle_distance_t obstacles{};
    mavlink_msg_obstacle_distance_decode(&message, &obstacles);

    const qreal increment = (std::isfinite(obstacles.increment_f) && (obstacles.increment_f != 0.F))
                                ? static_cast<qreal>(obstacles.increment_f)
                                : static_cast<qreal>(obstacles.increment);
    if ((increment == 0.) || !std::isfinite(obstacles.angle_offset)) {
        return;
    }

    qreal firstAngle = obstacles.angle_offset;
    if (obstacles.frame == MAV_FRAME_GLOBAL) {
        // Counted from north instead of from the nose
        const qreal heading = vehicle ? vehicle->heading()->rawValue().toDouble() : qQNaN();
        if (qIsNaN(heading)) {
            return;
        }
        firstAngle -= heading;
    }

    SectorReadings readings;
    const qreal halfWidth = qAbs(increment) / 2.;
    const int count = std::min(MAVLINK_MSG_OBSTACLE_DISTANCE_FIELD_DISTANCES_LEN,
                               static_cast<int>(std::ceil(360. / qAbs(increment))));
    for (int i = 0; i < count; ++i) {
        const uint16_t centimeters = obstacles.distances[i];
        if (centimeters == UINT16_MAX) {
            continue;
        }
        const double meters =
            (centimeters > obstacles.max_distance) ? std::numeric_limits<double>::infinity() : (centimeters / 100.0);
        for (size_t sector = 0; sector < readings.size(); ++sector) {
            const qreal angle = std::remainder(firstAngle + (i * increment) - (sector * 2. * HALF_SECTOR), 360.);
            const qreal from = std::max(angle - halfWidth, -HALF_SECTOR);
            const qreal to = std::min(angle + halfWidth, HALF_SECTOR);
            // Elements that only touch a sector do not belong to it
            if ((to - from) < 0.01) {
                continue;
            }
            SectorReading& reading = readings[sector];
            if (reading.age.isValid()) {
                reading.meters = std::min(reading.meters, meters);
                reading.from = std::min(reading.from, from);
                reading.to = std::max(reading.to, to);
            } else {
                reading.meters = meters;
                reading.from = from;
                reading.to = to;
                reading.age.start();
            }
        }
    }

    const bool anyKnown = std::any_of(readings.begin(), readings.end(),
                                      [](const SectorReading& reading) { return reading.age.isValid(); });
    if (!anyKnown && !_proximityAvailable) {
        return;
    }

    _obstacleDistanceReadings = readings;
    if (anyKnown) {
        _setTelemetryAvailable(true);
        _setProximityRange(obstacles.min_distance / 100.0, obstacles.max_distance / 100.0);
    }
    _updateSectors();
}

void VehicleDistanceSensorFactGroup::_setProximityRange(double minMeters, double maxMeters)
{
    // The widest of several sensors, so that nothing one of them sees counts as beyond the range
    minDistance()->setRawValue(_proximityAvailable ? std::min(minDistance()->rawValue().toDouble(), minMeters)
                                                   : minMeters);
    maxDistance()->setRawValue(_proximityAvailable ? std::max(maxDistance()->rawValue().toDouble(), maxMeters)
                                                   : maxMeters);

    if (!_proximityAvailable) {
        _proximityAvailable = true;
        _outdatedTimer.start();
        emit proximityAvailableChanged(true);
    }
}

void VehicleDistanceSensorFactGroup::_updateSectors()
{
    QList<qreal> coveredFrom(SECTOR_COUNT, -HALF_SECTOR);
    QList<qreal> coveredTo(SECTOR_COUNT, HALF_SECTOR);
    QList<qreal> distances(SECTOR_COUNT);
    bool anyKnown = false;

    for (size_t i = 0; i < SECTOR_COUNT; ++i) {
        const SectorReading& single = _distanceSensorReadings[i];
        const SectorReading& ring = _obstacleDistanceReadings[i];
        double meters = std::numeric_limits<double>::quiet_NaN();
        if (single.age.isValid()) {
            meters = single.meters;
        }
        if (ring.age.isValid()) {
            // fmin ignores a value that is not there
            meters = std::fmin(meters, ring.meters);
            if (!single.age.isValid()) {
                coveredFrom[i] = ring.from;
                coveredTo[i] = ring.to;
            }
        }
        anyKnown |= !qIsNaN(meters);
        distances[i] = qIsInf(meters) ? maxDistance()->rawValue().toDouble() : meters;
    }

    // Before the distances, which are judged by it
    if ((coveredFrom != _coveredFrom) || (coveredTo != _coveredTo)) {
        _coveredFrom = coveredFrom;
        _coveredTo = coveredTo;
        emit proximityCoverageChanged();
    }
    for (size_t i = 0; i < SECTOR_COUNT; ++i) {
        // NaN differs from itself, so setting it again would tell of a change
        if (!qIsNaN(distances[i]) || !qIsNaN(_sectorFacts[i]->rawValue().toDouble())) {
            _sectorFacts[i]->setRawValue(distances[i]);
        }
    }
    const bool sameDistances = std::equal(distances.cbegin(), distances.cend(), _distances.cbegin(),
                                          [](qreal a, qreal b) { return (a == b) || (qIsNaN(a) && qIsNaN(b)); });
    if (!sameDistances) {
        _distances = distances;
        emit proximityDistancesChanged();
    }
    _setProximityStale(!anyKnown);
}

void VehicleDistanceSensorFactGroup::_clearOutdated()
{
    for (SectorReadings* const readings : {&_distanceSensorReadings, &_obstacleDistanceReadings}) {
        for (SectorReading& reading : *readings) {
            if (reading.age.isValid() && reading.age.hasExpired(PROXIMITY_TIMEOUT.count())) {
                reading.age.invalidate();
            }
        }
    }
    _updateSectors();
}

void VehicleDistanceSensorFactGroup::_setProximityStale(bool stale)
{
    if (_proximityStale != stale) {
        _proximityStale = stale;
        emit proximityStaleChanged(_proximityStale);
    }
}

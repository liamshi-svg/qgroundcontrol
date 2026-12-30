#pragma once

#include "BaseClasses/VehicleTestManualConnect.h"

/// Tests DISTANCE_SENSOR and OBSTACLE_DISTANCE handling in VehicleDistanceSensorFactGroup using the
/// MockLink simulated proximity sensor ring (MockConfiguration::OptionEnableProximity).
class VehicleDistanceSensorFactGroupTest : public VehicleTestManualConnect
{
    Q_OBJECT

private slots:
    void _testProximityTelemetry();
    void _testProximityValuesUpdate();
    void _testNoProximityWithoutOption();
    void _testDownwardSensorStaysOut();
    void _testOutdatedValuesAreCleared();
    void _testObstacleRing();
    void _testObstacleRingFromNorth();
    void _testObstacleRingWithoutData();
    void _testNearerOfBothMessagesCounts();

private:
    void _startVehicle(MockConfiguration::Options options);
};

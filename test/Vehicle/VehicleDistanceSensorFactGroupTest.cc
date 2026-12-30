#include "VehicleDistanceSensorFactGroupTest.h"

#include <algorithm>
#include <array>
#include <iterator>

#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include "FactGroup.h"
#include "MockLink.h"
#include "MultiVehicleManager.h"
#include "UnitTest.h"
#include "Vehicle.h"
#include "VehicleDistanceSensorFactGroup.h"

namespace {

// MockLink::_sendDistanceSensors sweeps current distance between 2000cm - 1500cm and
// 2000cm + 1500cm, with fixed min/max distances of 20cm and 4000cm.
constexpr double kSweepMinMeters = 5.0;
constexpr double kSweepMaxMeters = 35.0;
constexpr double kSensorMinDistanceMeters = 0.2;
constexpr double kSensorMaxDistanceMeters = 40.0;

// Orientations MockLink sends
constexpr const char *kPopulatedFacts[] = {
    "rotationNone", "rotationYaw45", "rotationYaw90", "rotationYaw180", "rotationYaw270", "rotationYaw315",
};

// Orientations MockLink deliberately never sends
constexpr const char *kUnpopulatedFacts[] = {
    "rotationYaw135", "rotationYaw225",
};

void report(VehicleDistanceSensorFactGroup& group, MAV_SENSOR_ORIENTATION orientation, uint16_t centimeters,
            uint16_t maxCentimeters = 1200)
{
    const float quaternion[4]{};
    mavlink_message_t message{};
    (void) mavlink_msg_distance_sensor_pack(1, MAV_COMP_ID_AUTOPILOT1, &message, 0, 20, maxCentimeters, centimeters,
                                            MAV_DISTANCE_SENSOR_LASER, 10, orientation, 255, 0.F, 0.F, quaternion, 0);
    group.handleMessage(nullptr, message);
}

constexpr size_t RING_SIZE = MAVLINK_MSG_OBSTACLE_DISTANCE_FIELD_DISTANCES_LEN;
constexpr uint16_t RING_RANGE = 1200;
constexpr uint16_t RING_FREE = RING_RANGE + 1;
constexpr uint16_t RING_UNKNOWN = UINT16_MAX;

using Ring = std::array<uint16_t, RING_SIZE>;

Ring uniformRing(uint16_t centimeters)
{
    Ring ring;
    ring.fill(centimeters);
    return ring;
}

/// What a forward camera with 87 degrees reports: 5 degrees each, clockwise from the nose
Ring cameraRing()
{
    Ring ring = uniformRing(RING_UNKNOWN);
    std::fill_n(ring.begin(), 9, RING_FREE);
    std::fill_n(ring.rbegin(), 8, RING_FREE);
    return ring;
}

void reportRing(VehicleDistanceSensorFactGroup& group, const Ring& ring, MAV_FRAME frame = MAV_FRAME_BODY_FRD,
                Vehicle* vehicle = nullptr, float increment = 5.F, float offset = 0.F)
{
    mavlink_message_t message{};
    (void) mavlink_msg_obstacle_distance_pack(1, MAV_COMP_ID_OBSTACLE_AVOIDANCE, &message, 0,
                                              MAV_DISTANCE_SENSOR_UNKNOWN, ring.data(), 0, 40, RING_RANGE, increment,
                                              offset, static_cast<uint8_t>(frame));
    group.handleMessage(vehicle, message);
}

} // namespace

void VehicleDistanceSensorFactGroupTest::_startVehicle(MockConfiguration::Options options)
{
    QVERIFY2(!_mockLink, "MockLink already connected");

    QSignalSpy activeVehicleSpy(MultiVehicleManager::instance(), &MultiVehicleManager::activeVehicleChanged);
    QVERIFY(activeVehicleSpy.isValid());

    _mockLink = MockLink::startPX4MockLink(options);
    QVERIFY(_mockLink);

    QVERIFY_SIGNAL_WAIT(activeVehicleSpy, TestTimeout::longMs());
    _vehicle = MultiVehicleManager::instance()->activeVehicle();
    QVERIFY(_vehicle);
}

void VehicleDistanceSensorFactGroupTest::_testProximityTelemetry()
{
    _startVehicle(MockConfiguration::OptionEnableProximity);

    FactGroup *const distanceSensors = _vehicle->distanceSensorFactGroup();
    QVERIFY(distanceSensors);

    // DISTANCE_SENSOR messages are sent from the 1Hz task loop
    QTRY_VERIFY_WITH_TIMEOUT(distanceSensors->telemetryAvailable(), TestTimeout::mediumMs());

    for (const char *factName : kPopulatedFacts) {
        Fact *const fact = distanceSensors->getFact(QString::fromLatin1(factName));
        QVERIFY2(fact, factName);
        QTRY_VERIFY2_WITH_TIMEOUT(!qIsNaN(fact->rawValue().toDouble()), factName, TestTimeout::mediumMs());

        const double distance = fact->rawValue().toDouble();
        QVERIFY2((distance >= kSweepMinMeters) && (distance <= kSweepMaxMeters),
                 qPrintable(QStringLiteral("%1: distance %2 outside expected sweep range").arg(QLatin1String(factName)).arg(distance)));
    }

    for (const char *factName : kUnpopulatedFacts) {
        Fact *const fact = distanceSensors->getFact(QString::fromLatin1(factName));
        QVERIFY2(fact, factName);
        QVERIFY2(qIsNaN(fact->rawValue().toDouble()),
                 qPrintable(QStringLiteral("%1: should never receive data").arg(QLatin1String(factName))));
    }

    Fact *const minDistanceFact = distanceSensors->getFact(QStringLiteral("minDistance"));
    QVERIFY(minDistanceFact);
    QCOMPARE(minDistanceFact->rawValue().toDouble(), kSensorMinDistanceMeters);

    Fact *const maxDistanceFact = distanceSensors->getFact(QStringLiteral("maxDistance"));
    QVERIFY(maxDistanceFact);
    QCOMPARE(maxDistanceFact->rawValue().toDouble(), kSensorMaxDistanceMeters);

    _disconnectMockLink();
}

void VehicleDistanceSensorFactGroupTest::_testProximityValuesUpdate()
{
    _startVehicle(MockConfiguration::OptionEnableProximity);

    FactGroup *const distanceSensors = _vehicle->distanceSensorFactGroup();
    QVERIFY(distanceSensors);

    Fact *const rotationNone = distanceSensors->getFact(QStringLiteral("rotationNone"));
    QVERIFY(rotationNone);
    QTRY_VERIFY_WITH_TIMEOUT(!qIsNaN(rotationNone->rawValue().toDouble()), TestTimeout::mediumMs());

    // MockLink sweeps the simulated distances, so subsequent 1Hz updates must change the value
    const double initialDistance = rotationNone->rawValue().toDouble();
    QTRY_VERIFY_WITH_TIMEOUT(rotationNone->rawValue().toDouble() != initialDistance, TestTimeout::mediumMs());

    _disconnectMockLink();
}

void VehicleDistanceSensorFactGroupTest::_testNoProximityWithoutOption()
{
    _startVehicle(MockConfiguration::OptionNone);

    FactGroup *const distanceSensors = _vehicle->distanceSensorFactGroup();
    QVERIFY(distanceSensors);

    // VIBRATION is sent unconditionally from the same 1Hz task loop as DISTANCE_SENSOR.
    // Waiting for two of them proves the loop has run without proximity messages.
    int vibrationCount = 0;
    const QMetaObject::Connection connection =
        connect(_vehicle, &Vehicle::mavlinkMessageReceived, this, [&vibrationCount](const mavlink_message_t &message) {
            if (message.msgid == MAVLINK_MSG_ID_VIBRATION) {
                vibrationCount++;
            }
        });
    QVERIFY(connection);

    QTRY_VERIFY_WITH_TIMEOUT(vibrationCount >= 2, TestTimeout::mediumMs());
    disconnect(connection);

    QVERIFY2(!distanceSensors->telemetryAvailable(), "Distance sensor telemetry should not arrive without OptionEnableProximity");

    _disconnectMockLink();
}

void VehicleDistanceSensorFactGroupTest::_testDownwardSensorStaysOut()
{
    VehicleDistanceSensorFactGroup group;
    report(group, MAV_SENSOR_ROTATION_PITCH_270, 480, 5000);
    QVERIFY(group.telemetryAvailable());
    QVERIFY(!group.proximityAvailable());
    QCOMPARE(group.maxDistance()->rawValue().toDouble(), 50.);

    report(group, MAV_SENSOR_ROTATION_YAW_315, 184);
    report(group, MAV_SENSOR_ROTATION_PITCH_270, 480, 5000);
    QVERIFY(group.proximityAvailable());
    QCOMPARE(group.rotationYaw315()->rawValue().toDouble(), 1.84);
    QCOMPARE(group.rotationPitch270()->rawValue().toDouble(), 4.8);
    QCOMPARE(group.maxDistance()->rawValue().toDouble(), 12.);
}

void VehicleDistanceSensorFactGroupTest::_testOutdatedValuesAreCleared()
{
    VehicleDistanceSensorFactGroup group;
    QSignalSpy staleSpy(&group, &VehicleDistanceSensorFactGroup::proximityStaleChanged);
    report(group, MAV_SENSOR_ROTATION_YAW_315, 184);
    report(group, MAV_SENSOR_ROTATION_PITCH_270, 480);
    QVERIFY(!group.proximityStale());

    QVERIFY_SIGNAL_WAIT(staleSpy, TestTimeout::mediumMs());
    QVERIFY(group.proximityAvailable());
    QVERIFY(group.proximityStale());
    QVERIFY(qIsNaN(group.rotationYaw315()->rawValue().toDouble()));
    QCOMPARE(group.rotationPitch270()->rawValue().toDouble(), 4.8);

    report(group, MAV_SENSOR_ROTATION_NONE, 700);
    QVERIFY(!group.proximityStale());
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 7.);
}

void VehicleDistanceSensorFactGroupTest::_testObstacleRing()
{
    VehicleDistanceSensorFactGroup group;
    Ring ring = cameraRing();
    ring[RING_SIZE - 7] = 450;  // 35 degrees to the left
    reportRing(group, ring);

    QVERIFY(group.telemetryAvailable());
    QVERIFY(group.proximityAvailable());
    QVERIFY(!group.proximityStale());
    QCOMPARE(group.maxDistance()->rawValue().toDouble(), 12.);
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 12.);
    QCOMPARE(group.rotationYaw45()->rawValue().toDouble(), 12.);
    QCOMPARE(group.rotationYaw315()->rawValue().toDouble(), 4.5);
    for (Fact* const unseen : {group.rotationYaw90(), group.rotationYaw135(), group.rotationYaw180(),
                               group.rotationYaw225(), group.rotationYaw270()}) {
        QVERIFY2(qIsNaN(unseen->rawValue().toDouble()), qPrintable(unseen->name()));
    }

    // The camera ends 42.5 degrees to the right, within the sector around 45 degrees
    QCOMPARE(group.proximityCoveredFrom().at(0), -22.5);
    QCOMPARE(group.proximityCoveredTo().at(0), 22.5);
    QCOMPARE(group.proximityCoveredFrom().at(1), -22.5);
    QCOMPARE(group.proximityCoveredTo().at(1), -2.5);
    QCOMPARE(group.proximityCoveredTo().at(7), 22.5);

    // Touching the sensor is an obstacle, not a missing value
    ring[0] = 0;
    reportRing(group, ring);
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 0.);

    QTRY_VERIFY_WITH_TIMEOUT(group.proximityStale(), TestTimeout::mediumMs());
    QVERIFY(qIsNaN(group.rotationYaw315()->rawValue().toDouble()));

    // Counter-clockwise from behind: element 9 is 45 degrees before that, behind on the right
    ring = uniformRing(RING_FREE);
    ring[9] = 300;
    reportRing(group, ring, MAV_FRAME_BODY_FRD, nullptr, -5.F, 180.F);
    QCOMPARE(group.rotationYaw135()->rawValue().toDouble(), 3.);
    QCOMPARE(group.rotationYaw225()->rawValue().toDouble(), 12.);
}

void VehicleDistanceSensorFactGroupTest::_testObstacleRingFromNorth()
{
    _startVehicle(MockConfiguration::OptionNone);
    QTRY_VERIFY_WITH_TIMEOUT(!qIsNaN(_vehicle->heading()->rawValue().toDouble()), TestTimeout::mediumMs());

    // An obstacle where the nose points, told as an angle from north
    const double heading = _vehicle->heading()->rawValue().toDouble();
    Ring ring = uniformRing(RING_FREE);
    ring[0] = 300;
    VehicleDistanceSensorFactGroup group;
    reportRing(group, ring, MAV_FRAME_GLOBAL, _vehicle, 5.F, static_cast<float>(heading));
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 3.);
    QCOMPARE(group.rotationYaw180()->rawValue().toDouble(), 12.);

    // Without a heading the direction is not known
    VehicleDistanceSensorFactGroup lost;
    reportRing(lost, ring, MAV_FRAME_GLOBAL);
    QVERIFY(!lost.proximityAvailable());

    _disconnectMockLink();
}

void VehicleDistanceSensorFactGroupTest::_testObstacleRingWithoutData()
{
    VehicleDistanceSensorFactGroup group;
    reportRing(group, uniformRing(RING_UNKNOWN));
    QVERIFY(!group.proximityAvailable());

    reportRing(group, uniformRing(RING_FREE), MAV_FRAME_BODY_FRD, nullptr, 0.F);
    QVERIFY(!group.proximityAvailable());

    reportRing(group, uniformRing(500));
    QCOMPARE(group.rotationYaw90()->rawValue().toDouble(), 5.);
    QSignalSpy changedSpy(group.rotationYaw90(), &Fact::rawValueChanged);
    reportRing(group, uniformRing(RING_UNKNOWN));
    QVERIFY(qIsNaN(group.rotationYaw90()->rawValue().toDouble()));
    QVERIFY(group.proximityStale());
    reportRing(group, uniformRing(RING_UNKNOWN));
    QCOMPARE(changedSpy.count(), 1);
}

void VehicleDistanceSensorFactGroupTest::_testNearerOfBothMessagesCounts()
{
    VehicleDistanceSensorFactGroup group;
    Ring ring = cameraRing();
    ring[0] = 800;
    reportRing(group, ring);
    report(group, MAV_SENSOR_ROTATION_NONE, 350, 4000);
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 3.5);
    reportRing(group, ring);
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 3.5);
    ring[0] = 200;
    reportRing(group, ring);
    QCOMPARE(group.rotationNone()->rawValue().toDouble(), 2.);

    // The range is that of the sensor which sees furthest
    QCOMPARE(group.maxDistance()->rawValue().toDouble(), 40.);
}

UT_REGISTER_TEST(VehicleDistanceSensorFactGroupTest, TestLabel::Integration, TestLabel::Vehicle)

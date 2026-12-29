#include "ProximityRadarValuesTest.h"

#include <algorithm>
#include <array>

#include <QtCore/QScopeGuard>
#include <QtQml/QQmlComponent>
#include <QtQml/QJSValue>
#include <QtQml/QQmlEngine>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include "FactGroup.h"
#include "FlyViewSettings.h"
#include "MAVLinkLib.h"
#include "MockLink.h"
#include "MultiVehicleManager.h"
#include "SettingsManager.h"
#include "UnitTest.h"
#include "Vehicle.h"
#include "VehicleDistanceSensorFactGroup.h"

void ProximityRadarValuesTest::_testRadarValues()
{
    QVERIFY2(!_mockLink, "MockLink already connected");

    QSignalSpy activeVehicleSpy(MultiVehicleManager::instance(), &MultiVehicleManager::activeVehicleChanged);
    QVERIFY(activeVehicleSpy.isValid());

    _mockLink = MockLink::startPX4MockLink(MockConfiguration::OptionEnableProximity);
    QVERIFY(_mockLink);

    QVERIFY_SIGNAL_WAIT(activeVehicleSpy, TestTimeout::longMs());
    _vehicle = MultiVehicleManager::instance()->activeVehicle();
    QVERIFY(_vehicle);

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qml"));
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick
        import QGroundControl.FlyView

        ProximityRadarValues {}
    )", QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));

    const QScopedPointer<QObject> radarValues(
        component.createWithInitialProperties({{ QStringLiteral("vehicle"), QVariant::fromValue(_vehicle) }}));
    QVERIFY(radarValues);

    QSignalSpy rotationSpy(radarValues.data(), SIGNAL(rotationValueChanged()));
    QVERIFY(rotationSpy.isValid());

    // DISTANCE_SENSOR messages are sent from the 1Hz task loop
    QTRY_VERIFY_WITH_TIMEOUT(radarValues->property("telemetryAvailable").toBool(), TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(rotationSpy.count() > 0, TestTimeout::mediumMs());

    // rgRotationValues sector order: None, Yaw45, Yaw90, Yaw135, Yaw180, Yaw225, Yaw270, Yaw315.
    // MockLink populates all but Yaw135 (index 3) and Yaw225 (index 5).
    // Note: the QML values are cooked (unit-converted per app settings), so verify against
    // the fact group's cooked values rather than raw meters.
    const auto sectorPopulated = [&radarValues](int index) {
        return !qIsNaN(radarValues->property("rgRotationValues").toList().value(index).toDouble());
    };
    for (const int populatedIndex : { 0, 1, 2, 4, 6, 7 }) {
        QTRY_VERIFY2_WITH_TIMEOUT(sectorPopulated(populatedIndex),
                                  qPrintable(QStringLiteral("sector %1 never populated").arg(populatedIndex)),
                                  TestTimeout::mediumMs());
    }

    const QVariantList rotationValues = radarValues->property("rgRotationValues").toList();
    QCOMPARE(rotationValues.size(), 8);
    for (const int populatedIndex : { 0, 1, 2, 4, 6, 7 }) {
        const double distance = rotationValues.value(populatedIndex).toDouble();
        QVERIFY2(distance > 0.0,
                 qPrintable(QStringLiteral("sector %1: distance %2 should be positive").arg(populatedIndex).arg(distance)));
    }
    for (const int unpopulatedIndex : { 3, 5 }) {
        QVERIFY2(qIsNaN(rotationValues.value(unpopulatedIndex).toDouble()),
                 qPrintable(QStringLiteral("sector %1: should never receive data").arg(unpopulatedIndex)));
    }

    FactGroup *const distanceSensors = _vehicle->distanceSensorFactGroup();
    QVERIFY(distanceSensors);
    QCOMPARE(radarValues->property("maxDistance").toDouble(),
             distanceSensors->getFact(QStringLiteral("maxDistance"))->cookedValue().toDouble());

    _disconnectMockLink();
}

void ProximityRadarValuesTest::_testLevels()
{
    enum Level
    {
        Unknown,
        Free,
        Caution,
        Danger
    };

    VehicleDistanceSensorFactGroup group;
    const auto report = [&group](int orientation, uint16_t centimeters) {
        const float quaternion[4]{};
        mavlink_message_t message{};
        (void) mavlink_msg_distance_sensor_pack(1, MAV_COMP_ID_AUTOPILOT1, &message, 0, 20, 1200, centimeters,
                                                MAV_DISTANCE_SENSOR_LASER, 10, static_cast<uint8_t>(orientation), 255,
                                                0.F, 0.F, quaternion, 0);
        group.handleMessage(nullptr, message);
    };

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qml"));
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick
        import QGroundControl.FlyView

        ProximityRadarValues {
            id: values
            property var sensors
            vehicle: QtObject { property var distanceSensors: values.sensors }
        }
    )",
                      QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QScopedPointer<QObject> values(
        component.createWithInitialProperties({{QStringLiteral("sensors"), QVariant::fromValue(&group)}}));
    QVERIFY(values);
    const auto levels = [&values] {
        QList<int> result;
        for (const QVariant& level : values->property("levels").toList()) {
            result.append(level.toInt());
        }
        return result;
    };
    Fact* const fov = SettingsManager::instance()->flyViewSettings()->obstacleSensorFov();
    fov->setRawValue(87);

    QVERIFY(!values->property("available").toBool());
    const uint16_t distances[]{590, 610, 1200, 1200, 1200, 1200, 1200, 184};
    for (int i = 0; i < 8; ++i) {
        report(i, distances[i]);
    }
    QVERIFY(values->property("available").toBool());
    QCOMPARE(levels(), (QList<int>{Caution, Free, Unknown, Unknown, Unknown, Unknown, Unknown, Danger}));
    QCOMPARE(values->property("nearestSector").toInt(), 7);
    QCOMPARE(values->property("nearestLevel").toInt(), int(Danger));
    QVERIFY2(values->property("nearestText").toString().contains(QStringLiteral("1.8")) ||
                 values->property("nearestText").toString().contains(QStringLiteral("6.0")),
             qPrintable(values->property("nearestText").toString()));

    // What is reported is shown, even where no sensor is said to look
    report(4, 250);
    QCOMPARE(levels().at(4), int(Danger));
    report(4, 1200);

    fov->setRawValue(360);
    QCOMPARE(levels(), (QList<int>{Caution, Free, Free, Free, Free, Free, Free, Danger}));

    // Nothing within the range is not an obstacle at its end
    report(0, 1200);
    report(1, 1200);
    report(7, 1200);
    QVERIFY(values->property("nearestText").toString().startsWith(QLatin1Char('>')));

    // Nor is the end of a range shorter than the distance to warn at
    Fact* const caution = SettingsManager::instance()->flyViewSettings()->obstacleCautionDistance();
    const auto restoreCaution =
        qScopeGuard([caution, saved = caution->rawValue()] { caution->setRawValue(saved); });
    caution->setRawValue(20);
    QCOMPARE(levels().at(0), int(Free));

    // Only the part a camera covers counts as free
    std::array<uint16_t, MAVLINK_MSG_OBSTACLE_DISTANCE_FIELD_DISTANCES_LEN> ring;
    ring.fill(UINT16_MAX);
    std::fill_n(ring.begin(), 9, uint16_t{1201});
    mavlink_message_t ringMessage{};
    (void) mavlink_msg_obstacle_distance_pack(1, MAV_COMP_ID_OBSTACLE_AVOIDANCE, &ringMessage, 0,
                                              MAV_DISTANCE_SENSOR_UNKNOWN, ring.data(), 5, 40, 1200, 0.F, 0.F,
                                              MAV_FRAME_BODY_FRD);
    VehicleDistanceSensorFactGroup camera;
    camera.handleMessage(nullptr, ringMessage);
    values->setProperty("sensors", QVariant::fromValue(&camera));
    QCOMPARE(levels(), (QList<int>{Free, Free, Unknown, Unknown, Unknown, Unknown, Unknown, Unknown}));

    // Everything drawn from the distances is made again with each change, so all sectors of a message change at once
    const QSignalSpy distancesSpy(values.data(), SIGNAL(distancesChanged()));
    QVERIFY(distancesSpy.isValid());
    std::array<uint16_t, MAVLINK_MSG_OBSTACLE_DISTANCE_FIELD_DISTANCES_LEN> around;
    around.fill(500);
    mavlink_message_t aroundMessage{};
    (void) mavlink_msg_obstacle_distance_pack(1, MAV_COMP_ID_OBSTACLE_AVOIDANCE, &aroundMessage, 0,
                                              MAV_DISTANCE_SENSOR_UNKNOWN, around.data(), 5, 40, 1200, 0.F, 0.F,
                                              MAV_FRAME_BODY_FRD);
    camera.handleMessage(nullptr, aroundMessage);
    QCOMPARE(levels(), QList<int>(8, Caution));
    QCOMPARE(distancesSpy.count(), 1);
    camera.handleMessage(nullptr, ringMessage);
    QVariant seen;
    QVERIFY(QMetaObject::invokeMethod(values.data(), "seenPart", Q_RETURN_ARG(QVariant, seen),
                                      Q_ARG(QVariant, QVariant(1))));
    if (seen.canConvert<QJSValue>()) {
        seen = seen.value<QJSValue>().toVariant();
    }
    QCOMPARE(seen.toMap().value(QStringLiteral("from")).toDouble(), 22.5);
    QCOMPARE(seen.toMap().value(QStringLiteral("to")).toDouble(), 42.5);
    values->setProperty("sensors", QVariant::fromValue(&group));

    QTRY_VERIFY_WITH_TIMEOUT(values->property("stale").toBool(), TestTimeout::mediumMs());
    QCOMPARE(levels(), QList<int>(8, Unknown));
    QCOMPARE(values->property("nearestSector").toInt(), -1);
}

UT_REGISTER_TEST(ProximityRadarValuesTest, TestLabel::Integration, TestLabel::Vehicle)

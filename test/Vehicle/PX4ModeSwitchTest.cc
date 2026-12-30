#include "PX4ModeSwitchTest.h"

#include <QtCore/QRegularExpression>
#include <QtTest/QTest>

#include "FirmwarePlugin.h"
#include "MAVLinkLib.h"
#include "MockLink.h"
#include "PX4ModeSwitch.h"
#include "Vehicle.h"

int PX4ModeSwitchTest::_setModeCount() const
{
    return mockLink()->receivedMavlinkMessageCount(MAVLINK_MSG_ID_SET_MODE);
}

void PX4ModeSwitchTest::_startMissionDoesNotBlock()
{
    const QString missionMode = vehicle()->firmwarePlugin()->missionFlightMode();
    QVERIFY(vehicle()->flightMode() != missionMode);
    QVERIFY(!vehicle()->armed());
    mockLink()->clearReceivedMavCommandCounts();
    mockLink()->clearReceivedMavlinkMessageCounts();

    vehicle()->startMission();
    QVERIFY(vehicle()->flightMode() != missionMode);

    QTRY_COMPARE_WITH_TIMEOUT(vehicle()->flightMode(), missionMode, TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(vehicle()->armed(), TestTimeout::mediumMs());
    QCOMPARE(mockLink()->receivedMavCommandCount(MAV_CMD_COMPONENT_ARM_DISARM), 1);
}

void PX4ModeSwitchTest::_startMissionReportsRejectedMode()
{
    mockLink()->setIgnoreSetMode(true);
    mockLink()->clearReceivedMavCommandCounts();
    mockLink()->clearReceivedMavlinkMessageCounts();

    expectAppMessage(QRegularExpression(QStringLiteral("Unable to start mission: Vehicle not changing to")));
    vehicle()->startMission();
    QTRY_COMPARE_WITH_TIMEOUT(_setModeCount(), 3, TestTimeout::longMs());
    QTRY_VERIFY_WITH_TIMEOUT(!vehicle()->findChild<PX4ModeSwitch*>(), TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    QCOMPARE(mockLink()->receivedMavCommandCount(MAV_CMD_COMPONENT_ARM_DISARM), 0);
}

void PX4ModeSwitchTest::_newerRequestEndsRetries_data()
{
    QTest::addColumn<bool>("pause");

    QTest::newRow("pause") << true;
    QTest::newRow("flight mode the vehicle is already in") << false;
}

void PX4ModeSwitchTest::_newerRequestEndsRetries()
{
    QFETCH(bool, pause);

    mockLink()->setIgnoreSetMode(true);
    mockLink()->clearReceivedMavlinkMessageCounts();

    vehicle()->guidedModeRTL(false /* smartRTL */);
    QTRY_COMPARE_WITH_TIMEOUT(_setModeCount(), 1, TestTimeout::mediumMs());

    if (pause) {
        vehicle()->pauseVehicle();
    } else {
        vehicle()->setFlightMode(vehicle()->flightMode());
        QTRY_COMPARE_WITH_TIMEOUT(_setModeCount(), 2, TestTimeout::mediumMs());
    }
    const int expected = _setModeCount();
    QVERIFY(!QTest::qWaitFor([this, expected] { return _setModeCount() > expected; }, 2000));
}

UT_REGISTER_TEST(PX4ModeSwitchTest, TestLabel::Integration, TestLabel::Vehicle)

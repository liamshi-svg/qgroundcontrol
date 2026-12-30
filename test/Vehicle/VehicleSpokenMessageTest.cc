#include "VehicleSpokenMessageTest.h"

#include <QtTest/QSignalSpy>

#include "MockLink.h"
#include "QGCMAVLink.h"
#include "Vehicle.h"

void VehicleSpokenMessageTest::_repeatSpokenOnceWhileDisarmed()
{
    QVERIFY(vehicle());
    QVERIFY(!vehicle()->armed());

    const QString warning = QStringLiteral("Test warning one");
    QVERIFY(vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
    QVERIFY(!vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
    QVERIFY(vehicle()->_shouldSpeakMessage(QStringLiteral("Test warning two"), MAV_SEVERITY_WARNING));

    mockLink()->setArmed(true);
    QTRY_VERIFY_WITH_TIMEOUT(vehicle()->armed(), TestTimeout::mediumMs());
    QVERIFY(vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
    QVERIFY(!vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
    QVERIFY(vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_CRITICAL));
    QVERIFY(vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_CRITICAL));

    mockLink()->setArmed(false);
    QTRY_VERIFY_WITH_TIMEOUT(!vehicle()->armed(), TestTimeout::mediumMs());
    QVERIFY(vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
    QVERIFY(!vehicle()->_shouldSpeakMessage(warning, MAV_SEVERITY_WARNING));
}

void VehicleSpokenMessageTest::_repeatStillShownWhileDisarmed()
{
    QVERIFY(vehicle());
    QVERIFY(!vehicle()->armed());

    const QString warning = QStringLiteral("Test warning one");
    const int unreadBefore = vehicle()->unreadMessageCount();

    mockLink()->sendStatusTextMessage(MAV_SEVERITY_WARNING, warning);
    mockLink()->sendStatusTextMessage(MAV_SEVERITY_WARNING, warning);

    QTRY_COMPARE_WITH_TIMEOUT(vehicle()->unreadMessageCount(), unreadBefore + 2, TestTimeout::mediumMs());
    QVERIFY(vehicle()->_spokenMessages.contains(warning));
}

void VehicleSpokenMessageTest::_measuredValuesAreOneMessage()
{
    QVERIFY(vehicle());
    QVERIFY(!vehicle()->armed());

    const auto speaks = [this](const QString& text) {
        return vehicle()->_shouldSpeakMessage(text, MAV_SEVERITY_WARNING);
    };
    QVERIFY(speaks(QStringLiteral("ALT DRIFT 3s, moved 1.3m (IMU)")));
    QVERIFY(!speaks(QStringLiteral("ALT DRIFT 15s, moved 7.4m (IMU)")));
    QVERIFY(speaks(QStringLiteral("Motor 1 failure")));
    QVERIFY(speaks(QStringLiteral("Motor 2 failure")));
}

void VehicleSpokenMessageTest::_passingFlightModeIsSilent()
{
    QVERIFY(vehicle());
    vehicle()->_flightModeSpeechTimer.setInterval(200);
    QSignalSpy announced(&vehicle()->_flightModeSpeechTimer, &QTimer::timeout);

    const QString before = vehicle()->_lastAnnouncedFlightMode;
    vehicle()->_handleFlightModeChanged(vehicle()->flightMode());
    QVERIFY(announced.wait(TestTimeout::mediumMs()));
    QCOMPARE(vehicle()->_lastAnnouncedFlightMode, before);

    mockLink()->setArmed(true);
    QTRY_VERIFY_WITH_TIMEOUT(vehicle()->armed(), TestTimeout::mediumMs());
    QCOMPARE(vehicle()->_lastAnnouncedFlightMode, vehicle()->flightMode());

    vehicle()->_lastAnnouncedFlightMode = QStringLiteral("Other");
    vehicle()->_handleFlightModeChanged(vehicle()->flightMode());
    QCOMPARE(vehicle()->_lastAnnouncedFlightMode, QStringLiteral("Other"));
    QTRY_COMPARE_WITH_TIMEOUT(vehicle()->_lastAnnouncedFlightMode, vehicle()->flightMode(), TestTimeout::mediumMs());
}

UT_REGISTER_TEST(VehicleSpokenMessageTest, TestLabel::Integration, TestLabel::Vehicle)

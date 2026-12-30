#include "VehicleSpokenMessageTest.h"

#include "MockLink.h"
#include "QGCMAVLink.h"
#include "Vehicle.h"

void VehicleSpokenMessageTest::_repeatSpokenOnceWhileDisarmed()
{
    QVERIFY(vehicle());
    QVERIFY(!vehicle()->armed());

    const QString warning = QStringLiteral("Test warning one");
    QVERIFY(vehicle()->_shouldSpeakMessage(warning));
    QVERIFY(!vehicle()->_shouldSpeakMessage(warning));
    QVERIFY(vehicle()->_shouldSpeakMessage(QStringLiteral("Test warning two")));

    mockLink()->setArmed(true);
    QTRY_VERIFY_WITH_TIMEOUT(vehicle()->armed(), TestTimeout::mediumMs());
    QVERIFY(vehicle()->_shouldSpeakMessage(warning));
    QVERIFY(vehicle()->_shouldSpeakMessage(warning));

    mockLink()->setArmed(false);
    QTRY_VERIFY_WITH_TIMEOUT(!vehicle()->armed(), TestTimeout::mediumMs());
    QVERIFY(vehicle()->_shouldSpeakMessage(warning));
    QVERIFY(!vehicle()->_shouldSpeakMessage(warning));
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
    QVERIFY(vehicle()->_messagesSpokenWhileDisarmed.contains(warning));
}

UT_REGISTER_TEST(VehicleSpokenMessageTest, TestLabel::Integration, TestLabel::Vehicle)

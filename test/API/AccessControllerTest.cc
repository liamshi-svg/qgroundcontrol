#include "AccessControllerTest.h"

#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtTest/QSignalSpy>

#include "AccessController.h"

UT_REGISTER_TEST(AccessControllerTest, TestLabel::Unit)

using PinResult = AccessController::PinResult;

static const QString kTestPin = QStringLiteral("engineer-42");

static void removeAccessSettings()
{
    QSettings settings;
    settings.remove(QStringLiteral("AccessControl"));
}

static void signIn(AccessController& controller)
{
    if (controller.isDefaultPinActive()) {
        QCOMPARE(controller.changePin(QString::fromLatin1(AccessController::kDefaultPin), kTestPin),
                 PinResult::Accepted);
    }
    QCOMPARE(controller.login(kTestPin), PinResult::Accepted);
}

void AccessControllerTest::init()
{
    UnitTest::init();
    removeAccessSettings();
}

void AccessControllerTest::cleanup()
{
    removeAccessSettings();
    UnitTest::cleanup();
}

void AccessControllerTest::_testDefaultOperatorAccess()
{
    AccessController controller(nullptr);
    controller.logout();

    for (const char* allowed : {"vehicle.sensors", "vehicle.radio", "vehicle.joystick"}) {
        QVERIFY2(controller.canAccess(QString::fromLatin1(allowed)), allowed);
    }
    for (const char* denied :
         {"plan", "fly.indicatorSettings", "vehicle.summary", "vehicle.parameters", "vehicle.firmware", "vehicle.other",
          "settings.General", "settings.User Access", "analyze.MAVLinkConsolePage", "unknown", ""}) {
        QVERIFY2(!controller.canAccess(QString::fromLatin1(denied)), denied);
    }
    QVERIFY(controller.canAccessAny(QStringLiteral("vehicle.")));
    QVERIFY(!controller.canAccessAny(QStringLiteral("settings.")));
    QVERIFY(!controller.canAccessAny(QStringLiteral("analyze.")));

    signIn(controller);
    QVERIFY(controller.canAccess(QStringLiteral("settings.User Access")));
    QVERIFY(controller.canAccessAny(QStringLiteral("analyze.")));
}

void AccessControllerTest::_testOnlyAdministratorChangesAccess()
{
    AccessController controller(nullptr);
    controller.logout();
    const QRegularExpression refused(QStringLiteral("refused"));

    expectLogMessage("API.AccessController", QtWarningMsg, refused);
    QVERIFY(!controller.setOperatorAccess(QStringLiteral("plan"), true));
    verifyExpectedLogMessage();
    expectLogMessage("API.AccessController", QtWarningMsg, refused);
    QVERIFY(!controller.resetOperatorAccess());
    verifyExpectedLogMessage();
    QVERIFY(!controller.canAccess(QStringLiteral("plan")));

    // The page which edits the access list is never given to the operator, not even through the settings file
    signIn(controller);
    expectLogMessage("API.AccessController", QtWarningMsg, refused);
    QVERIFY(!controller.setOperatorAccess(QStringLiteral("settings.User Access"), true));
    verifyExpectedLogMessage();
    QSettings().setValue(QStringLiteral("AccessControl/operatorInterfaces"),
                         QStringList{QStringLiteral("settings.User Access")});
    AccessController edited(nullptr);
    edited.logout();
    QVERIFY(!edited.canAccess(QStringLiteral("settings.User Access")));
    QVERIFY(!edited.canAccessAny(QStringLiteral("settings.")));
}

void AccessControllerTest::_testAccessIsSavedAndReset()
{
    AccessController controller(nullptr);
    signIn(controller);
    QSignalSpy accessSpy(&controller, &AccessController::operatorAccessChanged);
    QVERIFY(controller.setOperatorAccess(QStringLiteral("plan"), true));
    QVERIFY(controller.setOperatorAccess(QStringLiteral("vehicle.radio"), false));
    QCOMPARE(accessSpy.count(), 2);

    AccessController restarted(nullptr);
    restarted.logout();
    QVERIFY(restarted.canAccess(QStringLiteral("plan")));
    QVERIFY(!restarted.canAccess(QStringLiteral("vehicle.radio")));

    // An empty list is a choice too and must not fall back to the defaults
    QVERIFY(controller.setOperatorAccess(QStringLiteral("plan"), false));
    QVERIFY(controller.setOperatorAccess(QStringLiteral("vehicle.sensors"), false));
    QVERIFY(controller.setOperatorAccess(QStringLiteral("vehicle.joystick"), false));
    AccessController empty(nullptr);
    empty.logout();
    QVERIFY(!empty.canAccessAny(QStringLiteral("vehicle.")));

    QVERIFY(controller.resetOperatorAccess());
    AccessController reset(nullptr);
    reset.logout();
    QVERIFY(reset.canAccess(QStringLiteral("vehicle.sensors")));
    QVERIFY(!reset.canAccess(QStringLiteral("plan")));
}

void AccessControllerTest::_testDefaultPinMustBeChanged()
{
    const QString defaultPin = QString::fromLatin1(AccessController::kDefaultPin);
    AccessController controller(nullptr);
    controller.logout();

    QCOMPARE(controller.login(defaultPin), PinResult::ChangeRequired);
    QVERIFY(!controller.isAdministrator());
    QCOMPARE(controller.changePin(defaultPin, defaultPin), PinResult::Rejected);
    QCOMPARE(controller.changePin(defaultPin, QStringLiteral("12345")), PinResult::Rejected);
    QCOMPARE(controller.changePin(QStringLiteral("000000"), kTestPin), PinResult::WrongPin);
    QVERIFY(controller.isDefaultPinActive());

    QCOMPARE(controller.changePin(defaultPin, kTestPin), PinResult::Accepted);
    QVERIFY(!controller.isDefaultPinActive());
    QCOMPARE(controller.login(defaultPin), PinResult::WrongPin);
    QVERIFY(!controller.isAdministrator());

    AccessController restarted(nullptr);
    restarted.logout();
    QCOMPARE(restarted.login(kTestPin), PinResult::Accepted);
    QVERIFY(restarted.isAdministrator());
}

void AccessControllerTest::_testPinIsNotStored()
{
    AccessController controller(nullptr);
    signIn(controller);

    const QSettings settings;
    const QString storedHash = settings.value(QStringLiteral("AccessControl/pinHash")).toString();
    QCOMPARE(storedHash.length(), 64);
    QCOMPARE(settings.value(QStringLiteral("AccessControl/pinSalt")).toString().length(), 32);
    const QStringList keys = settings.allKeys();
    for (const QString& key : keys) {
        QVERIFY2(!settings.value(key).toString().contains(kTestPin), qPrintable(key));
    }
}

void AccessControllerTest::_testRememberAdministrator()
{
    AccessController controller(nullptr);
    controller.logout();
    QVERIFY(!controller.rememberAdministrator());
    QVERIFY(!controller.setRememberAdministrator(true));

    signIn(controller);
    QVERIFY(controller.setRememberAdministrator(true));
    AccessController restored(nullptr);
    QVERIFY(restored.rememberAdministrator());
    QVERIFY(restored.isAdministrator());
    restored.logout();
    QVERIFY(!restored.isAdministrator());
    QVERIFY(!AccessController(nullptr).rememberAdministrator());

    QVERIFY(controller.setRememberAdministrator(true));
    QCOMPARE(controller.changePin(kTestPin, QStringLiteral("engineer-43")), PinResult::Accepted);
    QVERIFY(!AccessController(nullptr).rememberAdministrator());

    QVERIFY(controller.setRememberAdministrator(true));
    QSettings settings;
    AccessController::clearOtherSettings(settings);
    settings.sync();
    QVERIFY(!AccessController(nullptr).rememberAdministrator());
}

void AccessControllerTest::_testAirspaceOptions()
{
    const QString enabled = QStringLiteral("enabled");
    const QString redPercent = QStringLiteral("redPercent");
    const QString voice = QStringLiteral("voice");
    const QString settingsPage = AccessController::settingsPageInterface(QStringLiteral("Civil Airspace"));
    AccessController controller(nullptr);
    controller.logout();

    QVERIFY(controller.airspaceOptions().value(enabled).toBool());
    QCOMPARE(controller.airspaceOptions().value(redPercent).toInt(), 35);
    QVERIFY(controller.airspaceOptions().value(voice).toBool());
    // Acts on the flight, so it has to be asked for
    QVERIFY(!controller.airspaceOptions().value(QStringLiteral("stop")).toBool());
    QVERIFY(!controller.airspaceOptions().value(QStringLiteral("lookup")).toBool());
    QVERIFY(!controller.setAirspaceOption(enabled, false));
    QVERIFY(!controller.canAccess(settingsPage));

    signIn(controller);
    QVERIFY(controller.canAccess(settingsPage));
    QVERIFY(!controller.setAirspaceOption(QStringLiteral("unknown"), 1));
    QVERIFY(controller.setAirspaceOption(enabled, false));
    QVERIFY(controller.setAirspaceOption(redPercent, 150));
    QVERIFY(controller.setAirspaceOption(voice, false));

    const AccessController restarted(nullptr);
    QVERIFY(!restarted.airspaceOptions().value(enabled).toBool());
    QCOMPARE(restarted.airspaceOptions().value(redPercent).toInt(), 90);
    QVERIFY(!restarted.airspaceOptions().value(voice).toBool());
    QVERIFY(!restarted.operatorCanAccess(settingsPage));
}

void AccessControllerTest::_testLockoutSurvivesRestart()
{
    AccessController controller(nullptr);
    signIn(controller);
    controller.logout();

    for (int attempt = 1; attempt < AccessController::kAttemptsBeforeLockout; attempt++) {
        QCOMPARE(controller.login(QStringLiteral("wrong")), PinResult::WrongPin);
        QCOMPARE(controller.lockoutSecondsRemaining(), 0);
    }
    expectLogMessage("API.AccessController", QtWarningMsg, QRegularExpression(QStringLiteral("locked after failed")));
    QCOMPARE(controller.login(QStringLiteral("wrong")), PinResult::WrongPin);
    verifyExpectedLogMessage();
    QVERIFY(controller.lockoutSecondsRemaining() > 0);

    AccessController restarted(nullptr);
    restarted.logout();
    QCOMPARE(restarted.login(kTestPin), PinResult::LockedOut);
    QCOMPARE(restarted.changePin(kTestPin, QStringLiteral("another-pin")), PinResult::LockedOut);
    QVERIFY(!restarted.isAdministrator());

    QSettings().setValue(QStringLiteral("AccessControl/lockoutUntil"), QDateTime::currentMSecsSinceEpoch() - 1);
    AccessController expired(nullptr);
    expired.logout();
    QCOMPARE(expired.login(kTestPin), PinResult::Accepted);
}

void AccessControllerTest::_testClearSettingsKeepsAccess()
{
    AccessController controller(nullptr);
    signIn(controller);
    QVERIFY(controller.setOperatorAccess(QStringLiteral("plan"), true));

    // A separate file, so the settings of the other tests are left alone
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath(QStringLiteral("clear.ini")), QSettings::IniFormat);
    const QString hashKey = QStringLiteral("AccessControl/pinHash");
    const QVariant storedHash = QSettings().value(hashKey);
    settings.setValue(hashKey, storedHash);
    settings.setValue(QStringLiteral("Other/value"), 1);
    AccessController::clearOtherSettings(settings);
    QCOMPARE(settings.allKeys(), QStringList{hashKey});
    QCOMPARE(settings.value(hashKey), storedHash);
}

void AccessControllerTest::_testInterfaceIds()
{
    QCOMPARE(AccessController::analyzePageInterface(
                 QUrl(QStringLiteral("qrc:/qml/QGroundControl/AnalyzeView/Vibration/VibrationPage.qml"))),
             QStringLiteral("analyze.VibrationPage"));
    QCOMPARE(AccessController::settingsPageInterface(QStringLiteral("Comm Links")),
             QStringLiteral("settings.Comm Links"));

    // A component of a custom build has no id of its own, so it is not given the access of a known page
    const QObject unknownComponent;
    QCOMPARE(AccessController::vehicleComponentInterface(&unknownComponent), QStringLiteral("vehicle.other"));
    QCOMPARE(AccessController::vehicleComponentInterface(nullptr), QStringLiteral("vehicle.other"));
}

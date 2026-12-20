#include "AccessControlUITest.h"

#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

#include "AccessController.h"
#include "AutoPilotPlugin.h"
#include "MockLink.h"
#include "Vehicle.h"
#include "VehicleComponent.h"

UT_REGISTER_TEST(AccessControlUITest, TestLabel::Integration)

using PinResult = AccessController::PinResult;

static const QString kEngineerPin = QStringLiteral("engineer-42");

// Unit tests start as administrator, so the tests after this class need it back
void AccessControlUITest::cleanup()
{
    _signInDirectly();
    (void) AccessController::instance()->resetOperatorAccess();
    VehicleConfigUITestBase::cleanup();
}

void AccessControlUITest::_signInDirectly()
{
    AccessController* const controller = AccessController::instance();
    if (controller->isDefaultPinActive()) {
        (void) controller->changePin(QString::fromLatin1(AccessController::kDefaultPin), kEngineerPin);
    }
    if (!controller->isAdministrator()) {
        (void) controller->login(kEngineerPin);
    }
}

void AccessControlUITest::_invokeRoute(const char* route, const QVariant& argument)
{
    const bool invoked = argument.isValid() ? QMetaObject::invokeMethod(_window, route, Q_ARG(QVariant, argument))
                                            : QMetaObject::invokeMethod(_window, route);
    QVERIFY2(invoked, route);
}

bool AccessControlUITest::_shown(const QString& objectName)
{
    return findVisibleItem(_rootItem, objectName, 0) != nullptr;
}

void AccessControlUITest::_enterText(const QString& objectName, const QString& text)
{
    QVERIFY2(clickButton(objectName), qPrintable(objectName));
    QQuickItem* const field = findVisibleItem(_rootItem, objectName);
    QVERIFY2(field, qPrintable(objectName));
    QTRY_VERIFY(field->hasActiveFocus());
    for (const QChar& character : text) {
        QTest::keyClick(_window, character.toLatin1());
    }
    QCOMPARE(field->property("text").toString(), text);
}

void AccessControlUITest::_openMenu()
{
    QVERIFY(clickButton(QStringLiteral("toolbar_qgcLogo")));
    QVERIFY(findVisibleItem(_rootItem, QStringLiteral("toolbar_viewFly"), TestTimeout::shortMs()));
}

void AccessControlUITest::_testOperatorMenuAndRoutes()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [&](QPointer<MockLink>, Vehicle*) {
                        AccessController::instance()->logout();

                        _openMenu();
                        if (QTest::currentTestFailed()) {
                            return;
                        }
                        QVERIFY(_shown(QStringLiteral("toolbar_viewConfigure")));
                        QVERIFY(_shown(QStringLiteral("toolbar_signIn")));
                        for (const char* hidden :
                             {"toolbar_viewPlan", "toolbar_viewAnalyze", "toolbar_viewSettings", "toolbar_signOut"}) {
                            QVERIFY2(!_shown(QString::fromLatin1(hidden)), hidden);
                        }
                        _invokeRoute("closeIndicatorDrawer");

                        // The routes refuse on their own, whatever calls them
                        _invokeRoute("showPlanView");
                        _invokeRoute("showAnalyzeTool");
                        _invokeRoute("showVehicleConfigParametersPage");
                        _invokeRoute("showKnownVehicleComponentConfigPage",
                                     static_cast<int>(AutoPilotPlugin::KnownPowerVehicleComponent));
                        _invokeRoute("showSettingsTool", QString());
                        _invokeRoute("showSettingsTool", QStringLiteral("Comm Links"));
                        _invokeRoute("showSettingsTool", QStringLiteral("User Access"));
                        if (QTest::currentTestFailed()) {
                            return;
                        }
                        QVERIFY(_shown(QStringLiteral("mainView_fly")));
                        QVERIFY(!_shown(QStringLiteral("mainView_plan")));
                        QVERIFY(!_shown(QStringLiteral("mainView_toolDrawer")));

                        // Signing out leaves a view the general user may not open
                        _signInDirectly();
                        _invokeRoute("showPlanView");
                        _invokeRoute("showSettingsTool", QStringLiteral("Comm Links"));
                        QVERIFY(_shown(QStringLiteral("mainView_plan")));
                        QVERIFY(_shown(QStringLiteral("mainView_toolDrawer")));
                        AccessController::instance()->logout();
                        QVERIFY(_shown(QStringLiteral("mainView_fly")));
                        QVERIFY(!_shown(QStringLiteral("mainView_plan")));
                        QVERIFY(!_shown(QStringLiteral("mainView_toolDrawer")));
                    });
}

void AccessControlUITest::_testOperatorVehicleConfig()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [&](QPointer<MockLink>, Vehicle* vehicle) {
            AccessController::instance()->logout();
            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            QQuickItem* const panelLoader = findItem(_rootItem, QStringLiteral("vehicleConfig_panelLoader"));
            QVERIFY(panelLoader);
            const auto openedInterface = [panelLoader]() {
                return AccessController::vehicleComponentInterface(
                    panelLoader->property("vehicleComponent").value<VehicleComponent*>());
            };
            QTRY_VERIFY(AccessController::instance()->canAccess(openedInterface()));
            const QString openedAtStart = openedInterface();

            for (const char* hidden :
                 {"vehicleConfig_summary", "vehicleConfig_parametersButton", "vehicleConfig_firmwareButton"}) {
                QVERIFY2(!_shown(QString::fromLatin1(hidden)), hidden);
            }

            QQuickItem* const configView = findItem(_rootItem, QStringLiteral("vehicleConfig_root"));
            QVERIFY(configView);
            int allowedCount = 0;
            const QVariantList components = vehicle->autopilotPlugin()->vehicleComponents();
            for (const QVariant& entry : components) {
                auto* const component = entry.value<VehicleComponent*>();
                QVERIFY(component);
                const bool allowed =
                    AccessController::instance()->canAccess(AccessController::vehicleComponentInterface(component));
                const QString button =
                    QStringLiteral("vehicleConfig_comp_") + component->name().remove(QLatin1Char(' '));
                if (allowed) {
                    allowedCount++;
                    continue;
                }
                QVERIFY2(!_shown(button), qPrintable(button));
                QVERIFY(QMetaObject::invokeMethod(configView, "showVehicleComponentPanel",
                                                  Q_ARG(QVariant, QVariant::fromValue(component))));
                QCOMPARE(openedInterface(), openedAtStart);
            }
            QCOMPARE(allowedCount, 3);
            QVERIFY(_shown(QStringLiteral("vehicleConfig_comp_Sensors")));

            QVERIFY(QMetaObject::invokeMethod(configView, "showParametersPanel"));
            QCOMPARE(openedInterface(), openedAtStart);
        });
}

void AccessControlUITest::_testSignInDialog()
{
    AccessController* const controller = AccessController::instance();
    _signInDirectly();
    controller->logout();

    startUI();
    if (QTest::currentTestFailed()) {
        return;
    }

    // The application asks for the role when it starts
    QVERIFY(clickButton(QStringLiteral("accessLogin_generalUserButton")));
    QTRY_VERIFY(!_shown(QStringLiteral("popupDialog_title")));
    QVERIFY(!controller->isAdministrator());

    QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_signIn")));
    _enterText(QStringLiteral("accessLogin_pinField"), QStringLiteral("not-the-pin"));
    if (QTest::currentTestFailed()) {
        return;
    }
    QVERIFY(acceptDialog());
    QVERIFY(findVisibleItem(_rootItem, QStringLiteral("accessLogin_errorLabel")));
    QVERIFY(!controller->isAdministrator());

    _enterText(QStringLiteral("accessLogin_pinField"), kEngineerPin);
    if (QTest::currentTestFailed()) {
        return;
    }
    QVERIFY(acceptDialog());
    QTRY_VERIFY(controller->isAdministrator());
    QTRY_VERIFY(!_shown(QStringLiteral("popupDialog_title")));

    QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_signOut")));
    QTRY_VERIFY(!controller->isAdministrator());
}

void AccessControlUITest::_testAdministratorChoosesAccess()
{
    AccessController* const controller = AccessController::instance();
    _signInDirectly();

    startUI();
    if (QTest::currentTestFailed()) {
        return;
    }

    _invokeRoute("showSettingsTool", QStringLiteral("User Access"));
    QVERIFY(findVisibleItem(_rootItem, QStringLiteral("settingsPage_UserAccess")));

    const QString planSlider = QStringLiteral("userAccess_plan");
    QVERIFY(clickButton(planSlider));
    QVERIFY(controller->operatorCanAccess(QStringLiteral("plan")));
    QVERIFY(clickButton(QStringLiteral("userAccess_resetButton")));
    QVERIFY(!controller->operatorCanAccess(QStringLiteral("plan")));
    QVERIFY(verifyChecked(planSlider, false, QStringLiteral("after Restore Defaults")));
    QVERIFY(clickButton(planSlider));

    // Pages from the analyze and settings lists are offered too, except the one which edits this list
    QVERIFY(findItem(_rootItem, QStringLiteral("userAccess_settings.Comm Links")));
    QVERIFY(findItem(_rootItem, QStringLiteral("userAccess_analyze.VibrationPage")));
    QVERIFY(!findItem(_rootItem, QStringLiteral("userAccess_settings.User Access")));

    QVERIFY(controller->setOperatorAccess(QStringLiteral("settings.Comm Links"), true));
    controller->logout();
    QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_viewPlan")));
    QVERIFY(findVisibleItem(_rootItem, QStringLiteral("mainView_plan")));

    // Settings opens on the only page the general user was given
    QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_viewSettings")));
    QVERIFY(findVisibleItem(_rootItem, QStringLiteral("settingsPage_CommLinks")));
    QVERIFY(!_shown(QStringLiteral("settingsButton_General")));
    QVERIFY(!_shown(QStringLiteral("settingsButton_User Access")));
}

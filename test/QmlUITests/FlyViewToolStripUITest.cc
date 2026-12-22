#include "FlyViewToolStripUITest.h"

#include <QtCore/QScopeGuard>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

#include "Fact.h"
#include "FlyViewSettings.h"
#include "MockLink.h"
#include "SettingsManager.h"
#include "Vehicle.h"

UT_REGISTER_TEST(FlyViewToolStripUITest, TestLabel::Integration)

void FlyViewToolStripUITest::_testGripperSettingOnlyHidesGripper()
{
    Fact* const showGripper = SettingsManager::instance()->flyViewSettings()->showGripperButton();
    QVERIFY(showGripper->rawDefaultValue().toBool());
    const auto restoreShowGripper =
        qScopeGuard([showGripper, saved = showGripper->rawValue()] { showGripper->setRawValue(saved); });
    showGripper->setRawValue(true);

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this, showGripper](QPointer<MockLink>, Vehicle* vehicle) {
                        QVERIFY(vehicle->hasGripper());
                        QQuickItem* const gripperButton = findVisibleItem(
                            _rootItem, QStringLiteral("flyToolStrip_gripperButton"), TestTimeout::mediumMs());
                        QVERIFY2(gripperButton, "Gripper button not visible");
                        QQuickItem* const takeoffButton = findVisibleItem(
                            _rootItem, QStringLiteral("flyToolStrip_takeoffButton"), TestTimeout::mediumMs());
                        QVERIFY2(takeoffButton, "Takeoff button not visible");
                        QCOMPARE(takeoffButton->parentItem(), gripperButton->parentItem());

                        const auto otherButtons = [gripperButton] {
                            QVariantList states;
                            for (const QQuickItem* const button : gripperButton->parentItem()->childItems()) {
                                if (button != gripperButton) {
                                    states.append(QVariantList{button->isVisible(), button->isEnabled(),
                                                               QRectF(button->position(), button->size())});
                                }
                            }
                            return states;
                        };
                        // The vehicle becomes ready for takeoff shortly after the connection
                        QTRY_VERIFY_WITH_TIMEOUT(takeoffButton->isEnabled(), TestTimeout::longMs());
                        const QVariantList before = otherButtons();

                        showGripper->setRawValue(false);
                        QTRY_VERIFY(!gripperButton->isVisible());
                        QTRY_COMPARE(otherButtons(), before);

                        showGripper->setRawValue(true);
                        QTRY_VERIFY(gripperButton->isVisible());
                        QTRY_COMPARE(otherButtons(), before);
                    });
}

void FlyViewToolStripUITest::_testDeviceBatteryStaysAtRightEnd()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle*) {
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("toolbar_flightModeIndicator"), TestTimeout::mediumMs()));
            QQuickItem* const panel = findItem(_rootItem, QStringLiteral("toolbar_deviceBatteryPanel"));
            QVERIFY(panel);
            QQuickItem* const indicators = findItem(_rootItem, QStringLiteral("flyViewToolBarIndicators"));
            QVERIFY(indicators);

            // This machine may have no battery: the place of the panel must not depend on that
            panel->setWidth(100);
            const auto left = [](const QQuickItem* item) { return item->mapToScene(QPointF()).x(); };
            QTRY_COMPARE(left(panel) + panel->width(), qreal(_window->width()));
            QTRY_VERIFY(left(indicators) + indicators->width() <= left(panel) + 0.5);
        });
}

#include "FlyViewProximityRadarUITest.h"

#include <QtCore/QScopeGuard>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

#include "Fact.h"
#include "FlyViewSettings.h"
#include "MockLink.h"
#include "SettingsManager.h"
#include "Vehicle.h"

UT_REGISTER_TEST(FlyViewProximityRadarUITest, TestLabel::Integration)

void FlyViewProximityRadarUITest::_testRadarVisibleWithProximity()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(MockConfiguration::OptionEnableProximity); },
                    [this](QPointer<MockLink> /*mockLink*/, Vehicle* /*vehicle*/) {
                        // The radar becomes visible once DISTANCE_SENSOR telemetry arrives (1Hz task loop)
                        QQuickItem* const radar = findVisibleItem(_rootItem, QStringLiteral("obstacleRadar"), 15000);
                        QVERIFY2(radar, "Obstacle radar never became visible");

                        // In the middle of the screen, however little room the instruments beside it take
                        Fact* const instruments = SettingsManager::instance()->flyViewSettings()->instrumentQmlFile2();
                        const auto restoreInstruments = qScopeGuard(
                            [instruments, saved = instruments->rawValue()] { instruments->setRawValue(saved); });
                        instruments->setRawValue(
                            QStringLiteral("qrc:/qml/QGroundControl/FlightMap/Widgets/NoInstrumentPanel.qml"));
                        const auto offCenter = [this, radar] {
                            return qAbs(radar->mapToScene(QPointF(radar->width() / 2, 0)).x() -
                                        (_window->width() / 2.0));
                        };
                        QTRY_COMPARE_LT_WITH_TIMEOUT(offCenter(), 2.0, TestTimeout::mediumMs());

                        Fact* const size = SettingsManager::instance()->flyViewSettings()->obstacleRadarSize();
                        const auto restoreSize =
                            qScopeGuard([size, saved = size->rawValue()] { size->setRawValue(saved); });
                        size->setRawValue(size->rawDefaultValue());
                        QTRY_COMPARE_GT_WITH_TIMEOUT(radar->width(), 0.0, TestTimeout::mediumMs());
                        const qreal usual = radar->width();
                        size->setRawValue(0);
                        QTRY_COMPARE_LT_WITH_TIMEOUT(radar->width(), usual * 0.9, TestTimeout::mediumMs());
                        size->setRawValue(2);
                        QTRY_COMPARE_GT_WITH_TIMEOUT(radar->width(), usual * 1.2, TestTimeout::mediumMs());

                        // The distance is only told of something close, inside the disc
                        FlyViewSettings* const settings = SettingsManager::instance()->flyViewSettings();
                        Fact* const danger = settings->obstacleDangerDistance();
                        Fact* const caution = settings->obstacleCautionDistance();
                        const auto restoreDistances = qScopeGuard(
                            [danger, caution, savedDanger = danger->rawValue(), savedCaution = caution->rawValue()] {
                                danger->setRawValue(savedDanger);
                                caution->setRawValue(savedCaution);
                            });
                        QQuickItem* const distance = findItem(_rootItem, QStringLiteral("obstacleRadarDistance"));
                        QVERIFY(distance);
                        danger->setRawValue(0.5);
                        caution->setRawValue(0.5);
                        QTRY_VERIFY(!distance->isVisible());
                        caution->setRawValue(200.0);
                        QTRY_VERIFY(distance->isVisible());
                        const QRectF disc(0.0, 0.0, radar->width(), radar->height());
                        QTRY_VERIFY(disc.contains(radar->mapRectFromItem(distance, distance->boundingRect())));

                        Fact* const showRadar = SettingsManager::instance()->flyViewSettings()->showObstacleRadar();
                        const auto restoreSetting =
                            qScopeGuard([showRadar, saved = showRadar->rawValue()] { showRadar->setRawValue(saved); });
                        showRadar->setRawValue(false);
                        QTRY_VERIFY(!radar->isVisible());
                    });
}

void FlyViewProximityRadarUITest::_testRadarHiddenWithoutProximity()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink> /*mockLink*/, Vehicle* vehicle) {
                        QVERIFY(vehicle);
                        // Without OptionEnableProximity no distance sensor telemetry arrives, so the
                        // radar item must stay invisible. HOME_POSITION ends MockLink's 1Hz batch,
                        // after any DISTANCE_SENSOR.
                        QTRY_VERIFY_WITH_TIMEOUT(vehicle->homePosition().isValid(), TestTimeout::mediumMs());
                        QVERIFY2(!findVisibleItem(_rootItem, QStringLiteral("obstacleRadar"), 0),
                                 "Obstacle radar visible without proximity telemetry");
                    });
}

void FlyViewProximityRadarUITest::_testTellsAvoidanceEvents()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink> mockLink, Vehicle* vehicle) {
                        QVERIFY(vehicle);
                        QQuickItem* const banner = findItem(_rootItem, QStringLiteral("obstacleEventBanner"));
                        QVERIFY(banner);
                        QVERIFY(!banner->isVisible());
                        const auto tells = [banner](const QString& part) {
                            return banner->isVisible() && banner->property("text").toString().contains(part);
                        };
                        mockLink->sendStatusTextMessage(MAV_SEVERITY_INFO,
                                                        QStringLiteral("WAYPOINT 12 PASSED CLOSE TO OBSTACLE"));
                        QTRY_VERIFY_WITH_TIMEOUT(tells(QStringLiteral("12")), TestTimeout::mediumMs());
                        mockLink->sendStatusTextMessage(MAV_SEVERITY_INFO, QStringLiteral("OBSTACLE SENSOR LOST"));
                        QTRY_VERIFY_WITH_TIMEOUT(tells(QStringLiteral("lost")), TestTimeout::mediumMs());
                        mockLink->sendStatusTextMessage(MAV_SEVERITY_INFO, QStringLiteral("OBSTACLE SENSOR OK"));
                        QTRY_VERIFY_WITH_TIMEOUT(tells(QStringLiteral("again")), TestTimeout::mediumMs());

                        const QList<std::pair<QString, QString>> others{
                            {QStringLiteral("OBSTACLE TOO CLOSE, STOPPED"), QStringLiteral("too close")},
                            {QStringLiteral("NO WAY TO WAYPOINT, STOPPED"), QStringLiteral("to the waypoint")},
                            {QStringLiteral("NO WAY HOME, TAKE OVER"), QStringLiteral("take over")},
                            {QStringLiteral("NOSE NOT TURNED, GOING ON"), QStringLiteral("Nose")},
                            {QStringLiteral("AVOIDANCE FAULT, STOPPED"), QStringLiteral("failed")},
                            {QStringLiteral("ROUTE PLANNER OFF"), QStringLiteral("planner off")},
                            {QStringLiteral("CLIMBING OVER OBSTACLE"), QStringLiteral("Climbing")},
                            {QStringLiteral("WAYPOINT 7 PASSED ABOVE"), QStringLiteral("above waypoint 7")},
                            {QStringLiteral("NO PLACE TO LAND, STOPPED"), QStringLiteral("to land")},
                            {QStringLiteral("AVOIDANCE BLOCKED, STOPPED"), QStringLiteral("carried out")},
                        };
                        for (const auto& [text, part] : others) {
                            mockLink->sendStatusTextMessage(MAV_SEVERITY_INFO, text);
                            QTRY_VERIFY_WITH_TIMEOUT(tells(part), TestTimeout::mediumMs());
                        }
                    });
}

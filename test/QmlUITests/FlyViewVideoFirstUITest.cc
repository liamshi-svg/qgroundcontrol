#include "FlyViewVideoFirstUITest.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QVariantAnimation>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

#include "AccessController.h"
#include "AppSettings.h"
#include "Fact.h"
#include "FlyViewSettings.h"
#include "MAVLinkLib.h"
#include "MockLink.h"
#include "SettingsManager.h"
#include "TerrainFactGroup.h"
#include "Vehicle.h"
#include "VideoSettings.h"

UT_REGISTER_TEST(FlyViewVideoFirstUITest, TestLabel::Integration)

void FlyViewVideoFirstUITest::init()
{
    QmlUITestBase::init();
    _flyViewStyle = FlyViewSettings::VideoFirst;

    // A configured video stream is what makes the Fly View offer PiP
    Fact* const videoSource = SettingsManager::instance()->videoSettings()->videoSource();
    _savedVideoSource = videoSource->rawValue();
    videoSource->setRawValue(QString::fromLatin1(VideoSettings::videoSourceUDPH264));
}

void FlyViewVideoFirstUITest::cleanup()
{
    SettingsManager::instance()->videoSettings()->videoSource()->setRawValue(_savedVideoSource);
    QmlUITestBase::cleanup();
}

void FlyViewVideoFirstUITest::_showVideoAsMain()
{
    const QString pipName = QStringLiteral("flyViewPipView");
    QQuickItem* const pipView = findVisibleItem(_rootItem, pipName, TestTimeout::mediumMs());
    QVERIFY2(pipView, "PiP view not visible");
    QQuickItem* const mouseArea = findItem(_rootItem, QStringLiteral("videoViewMouseArea"));
    QVERIFY(mouseArea);
    if (!mouseArea->property("enabled").toBool()) {
        QVERIFY(_clickItemAt(pipView, 0.5, 0.5, pipName));
    }
    QTRY_VERIFY(mouseArea->property("enabled").toBool());
}

void FlyViewVideoFirstUITest::_testNothingOverlaps_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("sticks");

    QTest::addRow("5.5 inch") << QSize(863, 485) << false;
    QTest::addRow("5.5 inch, sticks") << QSize(863, 485) << true;
    QTest::addRow("7 inch") << QSize(1098, 618) << false;
    QTest::addRow("7 inch, sticks") << QSize(1098, 618) << true;
    QTest::addRow("8.7 inch") << QSize(1340, 800) << false;
    QTest::addRow("8.7 inch, sticks") << QSize(1340, 800) << true;
}

void FlyViewVideoFirstUITest::_testNothingOverlaps()
{
    QFETCH(QSize, size);
    QFETCH(bool, sticks);

    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const auto restoreSticks =
        qScopeGuard([virtualJoystick, saved = virtualJoystick->rawValue()] { virtualJoystick->setRawValue(saved); });
    virtualJoystick->setRawValue(sticks);
    AccessController* const access = AccessController::instance();
    const QString lookup = QStringLiteral("lookup");
    const auto restoreLookup = qScopeGuard([access, lookup] { (void) access->setAirspaceOption(lookup, 0); });
    QVERIFY(access->setAirspaceOption(lookup, 1));

    runWithMockLink(
        [] {
            return MockLink::startPX4MockLink(MockConfiguration::OptionEnableCamera |
                                              MockConfiguration::OptionEnableGimbal);
        },
        [this, size, sticks](QPointer<MockLink>, Vehicle*) {
            _window->resize(size);
            QTRY_COMPARE(_window->size(), size);
            _showVideoAsMain();
            if (QTest::currentTestFailed()) {
                return;
            }

            QStringList names{
                QStringLiteral("flyViewFlightCluster"),
                QStringLiteral("flyViewPrimaryAction"),
                QStringLiteral("flyViewCameraColumn"),
                QStringLiteral("flyViewPipView"),
                QStringLiteral("toolbar_statusPill"),
                // Shown without asking for them in the settings
                QStringLiteral("gimbalPitchUpButton"),
                QStringLiteral("gimbalPitchDownButton"),
                QStringLiteral("airspaceLookupPanel"),
            };
            if (sticks) {
                names << QStringLiteral("virtualJoystickLeftStick") << QStringLiteral("virtualJoystickRightStick");
            }
            for (const QString& name : std::as_const(names)) {
                QVERIFY2(findVisibleItem(_rootItem, name, TestTimeout::mediumMs()), qPrintable(name));
            }

            const auto problem = [this, &names]() -> QString {
                const QRectF window(QPointF(), QSizeF(_window->size()));
                QList<QRectF> rects;
                for (const QString& name : names) {
                    const QQuickItem* const item = findVisibleItem(_rootItem, name);
                    if (!item) {
                        return name + QStringLiteral(" is hidden");
                    }
                    const QRectF rect = item->mapRectToScene(QRectF(QPointF(), item->size()));
                    if (!window.adjusted(-1, -1, 1, 1).contains(rect)) {
                        return name + QStringLiteral(" leaves the window");
                    }
                    for (qsizetype i = 0; i < rects.size(); i++) {
                        if (rects.at(i).adjusted(1, 1, -1, -1).intersects(rect)) {
                            return names.at(i) + QStringLiteral(" overlaps ") + name;
                        }
                    }
                    rects << rect;
                }
                return {};
            };
            QTRY_COMPARE_WITH_TIMEOUT(problem(), QString(), TestTimeout::mediumMs());
        });
}

void FlyViewVideoFirstUITest::_testTakeoffAsksFirst()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink>, Vehicle* vehicle) {
                        const QString takeoffName = QStringLiteral("flyViewPrimaryAction");
                        QQuickItem* const takeoff = findVisibleItem(_rootItem, takeoffName, TestTimeout::mediumMs());
                        QVERIFY(takeoff);
                        // The vehicle becomes ready for takeoff shortly after the connection
                        QTRY_VERIFY_WITH_TIMEOUT(takeoff->isEnabled(), TestTimeout::longMs());

                        const QString panelName = QStringLiteral("flyViewConfirmPanel");
                        const QString cancelName = QStringLiteral("guidedActionCancelButton");
                        QVERIFY(clickButton(takeoffName));
                        QQuickItem* const panel = findVisibleItem(_rootItem, panelName, TestTimeout::mediumMs());
                        QVERIFY(panel);
                        const QQuickItem* const confirm =
                            findVisibleItem(_rootItem, QStringLiteral("guidedActionConfirmButton"));
                        QVERIFY(confirm);
                        const auto sceneRect = [](const QQuickItem* item) {
                            return item->mapRectToScene(QRectF(QPointF(), item->size()));
                        };
                        QTRY_VERIFY(sceneRect(panel).contains(sceneRect(confirm)));

                        // A tap is not enough
                        QVERIFY(clickButton(QStringLiteral("guidedActionConfirmButton")));
                        QVERIFY(panel->isVisible());
                        QVERIFY(!vehicle->armed());

                        QVERIFY(clickButton(cancelName));
                        QTRY_VERIFY(!panel->isVisible());
                        QVERIFY(!vehicle->armed());
                    });
}

void FlyViewVideoFirstUITest::_testSticksStayBesideAltitudeSlider()
{
    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const auto restoreSticks =
        qScopeGuard([virtualJoystick, saved = virtualJoystick->rawValue()] { virtualJoystick->setRawValue(saved); });
    virtualJoystick->setRawValue(true);

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink>, Vehicle*) {
                        const QString takeoffName = QStringLiteral("flyViewPrimaryAction");
                        const QQuickItem* const takeoff =
                            findVisibleItem(_rootItem, takeoffName, TestTimeout::mediumMs());
                        QVERIFY(takeoff);
                        QTRY_VERIFY_WITH_TIMEOUT(takeoff->isEnabled(), TestTimeout::longMs());
                        QQuickItem* const stick =
                            findVisibleItem(_rootItem, QStringLiteral("virtualJoystickRightStick"));
                        QVERIFY(stick);
                        const auto sceneRect = [](const QQuickItem* item) {
                            return item->mapRectToScene(QRectF(QPointF(), item->size()));
                        };
                        const QRectF before = sceneRect(stick);
                        stick->setProperty("stickPositionX", stick->width() * 0.75);
                        QCOMPARE(stick->property("xAxis").toReal(), 0.5);

                        QVERIFY(clickButton(takeoffName));
                        const QQuickItem* const slider = findVisibleItem(
                            _rootItem, QStringLiteral("guidedValueSlider"), TestTimeout::mediumMs());
                        QVERIFY(slider);
                        QVERIFY(findVisibleItem(_rootItem, QStringLiteral("flyViewConfirmPanel")));
                        QCOMPARE(sceneRect(stick), before);
                        QVERIFY(!sceneRect(slider).intersects(before));
                        // A held stick keeps its value
                        QCOMPARE(stick->property("xAxis").toReal(), 0.5);
                    });
}

void FlyViewVideoFirstUITest::_testClickOnVideoHidesControls()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(MockConfiguration::OptionEnableCamera); },
                    [this](QPointer<MockLink>, Vehicle*) {
                        _showVideoAsMain();
                        if (QTest::currentTestFailed()) {
                            return;
                        }
                        QQuickItem* const camera =
                            findVisibleItem(_rootItem, QStringLiteral("flyViewCameraColumn"), TestTimeout::mediumMs());
                        QVERIFY(camera);
                        QQuickItem* const cluster = findVisibleItem(_rootItem, QStringLiteral("flyViewFlightCluster"));
                        QVERIFY(cluster);
                        QQuickItem* const action = findVisibleItem(_rootItem, QStringLiteral("flyViewPrimaryAction"));
                        QVERIFY(action);
                        QQuickItem* const pipView = findVisibleItem(_rootItem, QStringLiteral("flyViewPipView"));
                        QVERIFY(pipView);

                        const QString videoName = QStringLiteral("videoViewMouseArea");
                        QVERIFY(clickButton(videoName));
                        QTRY_VERIFY(!camera->isVisible());
                        QTRY_VERIFY(!pipView->isVisible());
                        QVERIFY(cluster->isVisible());
                        QVERIFY(action->isVisible());

                        QVERIFY(clickButton(videoName));
                        QTRY_VERIFY(camera->isVisible());
                        QTRY_VERIFY(pipView->isVisible());
                    });
}

void FlyViewVideoFirstUITest::_testMenuHasFlightActionsAndViews()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle*) {
            QVERIFY(clickButton(QStringLiteral("toolbar_qgcLogo")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("toolbar_viewPlan"), TestTimeout::mediumMs()));
            QVERIFY(clickButton(QStringLiteral("toolbar_viewPlan")));
            QTRY_VERIFY(!findVisibleItem(_rootItem, QStringLiteral("flyViewFlightCluster")));
        });
}

void FlyViewVideoFirstUITest::_testMenuDoesNotRepeatStartMission()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLinkWithMission(); },
        [this](QPointer<MockLink>, Vehicle*) {
            const QQuickItem* const startButton =
                findVisibleItem(_rootItem, QStringLiteral("flyViewSecondaryAction"), TestTimeout::longMs());
            QVERIFY(startButton);
            const auto* const guided = startButton->parentItem()->property("guidedController").value<QObject*>();
            QVERIFY(guided);
            QVERIFY(guided->property("showStartMission").toBool());

            QVERIFY(clickButton(QStringLiteral("toolbar_qgcLogo")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("toolbar_viewPlan"), TestTimeout::mediumMs()));
            const QString startName =
                QStringLiteral("flyViewAction_%1").arg(guided->property("actionStartMission").toInt());
            QVERIFY(!findVisibleItem(_rootItem, startName, 0));
        });
}

void FlyViewVideoFirstUITest::_reportCurrentMissionItem(Vehicle* vehicle, uint16_t sequence)
{
    mavlink_message_t message{};
    (void) mavlink_msg_mission_current_pack(static_cast<uint8_t>(vehicle->id()), MAV_COMP_ID_AUTOPILOT1, &message,
                                            sequence, 3, MISSION_STATE_UNKNOWN, 0, 0, 0, 0);
    emit vehicle->mavlinkMessageReceived(message);
}

void FlyViewVideoFirstUITest::_testMissionLeftAtReturnCanStartOver()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLinkWithMission(); },
        [this](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            const QString startName = QStringLiteral("flyViewSecondaryAction");
            const QString warningName = QStringLiteral("flyViewConfirmWarning");
            const QQuickItem* const startButton = findVisibleItem(_rootItem, startName, TestTimeout::longMs());
            QVERIFY(startButton);
            QTRY_VERIFY_WITH_TIMEOUT(startButton->isEnabled(), TestTimeout::longMs());

            _reportCurrentMissionItem(vehicle, 0);
            QVERIFY(clickButton(startName));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("guidedActionConfirmButton"), TestTimeout::mediumMs()));
            QVERIFY(!findVisibleItem(_rootItem, warningName, 0));

            // The last item of the mission is Return
            _reportCurrentMissionItem(vehicle, 2);
            const QQuickItem* const warning = findVisibleItem(_rootItem, warningName, TestTimeout::mediumMs());
            QVERIFY(warning);
            QVERIFY2(warning->property("text").toString().contains(QStringLiteral("Return")),
                     qPrintable(warning->property("text").toString()));

            QVERIFY(clickButton(QStringLiteral("guidedActionOption")));
            QTRY_VERIFY(!warning->isVisible());

            const QQuickItem* const confirm =
                findVisibleItem(_rootItem, QStringLiteral("guidedActionConfirmButton"), TestTimeout::mediumMs());
            QVERIFY(confirm);
            const QPoint center = confirm->mapToScene(QPointF(confirm->width() / 2, confirm->height() / 2)).toPoint();
            QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, center);
            QTRY_VERIFY_WITH_TIMEOUT(!confirm->isVisible(), TestTimeout::mediumMs());
            QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, center);

            // It waits for the vehicle to be at the first item
            QTRY_COMPARE_WITH_TIMEOUT(mockLink->receivedMavlinkMessageCount(MAVLINK_MSG_ID_MISSION_SET_CURRENT), 1,
                                      TestTimeout::mediumMs());
            QVERIFY(vehicle->flightMode() != vehicle->missionFlightMode());
            QVERIFY(!vehicle->armed());
            _reportCurrentMissionItem(vehicle, 0);
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->missionFlightMode(), TestTimeout::mediumMs());
        });
}

void FlyViewVideoFirstUITest::_testMissionModeAsksAboutOldProgress()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLinkWithMission(); },
        [this](QPointer<MockLink>, Vehicle* vehicle) {
            const QQuickItem* const startButton =
                findVisibleItem(_rootItem, QStringLiteral("flyViewSecondaryAction"), TestTimeout::longMs());
            QVERIFY(startButton);
            auto* const guided = startButton->parentItem()->property("guidedController").value<QObject*>();
            QVERIFY(guided);
            const auto asks = [guided, vehicle] {
                QVariant result;
                (void) QMetaObject::invokeMethod(guided, "confirmMissionMode", Q_RETURN_ARG(QVariant, result),
                                                 Q_ARG(QVariant, vehicle->missionFlightMode()));
                return result.toBool();
            };

            // Nothing moves on the ground
            _reportCurrentMissionItem(vehicle, 1);
            QVERIFY(!asks());

            // The airborne transition creates QGCPressure, which warns on hosts without a pressure backend
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Failed to connect to pressure backend")));
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Error Initializing Pressure Sensor")));
            vehicle->sendMavCommand(vehicle->defaultComponentId(), MAV_CMD_NAV_TAKEOFF, false /* showError */, 0.0f,
                                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f /* altitude */);
            QVERIFY_TRUE_WAIT(vehicle->underway(), TestTimeout::longMs());

            QVERIFY(asks());
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("flyViewConfirmWarning"), TestTimeout::mediumMs()));
            _reportCurrentMissionItem(vehicle, 0);
            QVERIFY(!asks());

            // Going on after a pause is what the pilot expects
            _reportCurrentMissionItem(vehicle, 1);
            vehicle->setFlightMode(vehicle->missionFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->missionFlightMode(), TestTimeout::mediumMs());
            vehicle->setFlightMode(vehicle->pauseFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->pauseFlightMode(), TestTimeout::mediumMs());
            QVERIFY(!asks());
            _reportCurrentMissionItem(vehicle, 2);
            QVERIFY(asks());
        });
}

void FlyViewVideoFirstUITest::_loadZonesAround(const QTemporaryDir& folder, const QGeoCoordinate& position)
{
    const auto write = [&folder](const QString& name, const QString& content) {
        QFile file(QDir(folder.path()).filePath(name));
        return file.open(QIODevice::WriteOnly) && (file.write(content.toUtf8()) > 0);
    };
    const auto zone = [](const QString& id, double south, double west, double north, double east) {
        return QStringLiteral(R"({"type":"FeatureCollection","features":[{"type":"Feature","id":"%1","properties":)"
                              R"({"name":"%1","description":"Below 120 m only"},"geometry":{"type":"Polygon",)"
                              R"("coordinates":[[[%3,%2],[%5,%2],[%5,%4],[%3,%4],[%3,%2]]]}}]})")
            .arg(id)
            .arg(south, 0, 'f', 7)
            .arg(west, 0, 'f', 7)
            .arg(north, 0, 'f', 7)
            .arg(east, 0, 'f', 7);
    };
    QVERIFY(write(QStringLiteral("yellow.geojson"),
                  zone(QStringLiteral("Yellow test zone"), position.latitude() - 0.01, position.longitude() - 0.01,
                       position.latitude() + 0.01, position.longitude() + 0.01)));
    QVERIFY(write(QStringLiteral("red.geojson"),
                  zone(QStringLiteral("Red test zone"), position.latitude() + 0.0003, position.longitude() - 0.001,
                       position.latitude() + 0.002, position.longitude() + 0.001)));
    QVERIFY(write(QStringLiteral("source-manifest.json"),
                  QStringLiteral(R"({"retrieved_at":"2026-12-30","red":{"loaded_count":1},)"
                                 R"("yellow":{"loaded_count":1}})")));
    auto* const monitor = _window->property("civilAirspaceMonitor").value<QObject*>();
    QVERIFY(monitor);
    QVERIFY(monitor->setProperty("extraDirectory", folder.path()));
}

void FlyViewVideoFirstUITest::_testAirspaceBannerAndStop()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    AccessController* const access = AccessController::instance();
    const QString stop = QStringLiteral("stop");
    const auto restoreStop = qScopeGuard([access, stop] { (void) access->setAirspaceOption(stop, 0); });

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->coordinate().isValid(), TestTimeout::mediumMs());
            const QGeoCoordinate home = vehicle->coordinate();
            _loadZonesAround(folder, home);
            if (QTest::currentTestFailed()) {
                return;
            }
            auto* const monitor = _window->property("civilAirspaceMonitor").value<QObject*>();

            QQuickItem* const banner = findItem(_rootItem, QStringLiteral("flyViewAirspaceBanner"));
            QVERIFY(banner);
            const auto tells = [banner](const QString& part) {
                return banner->isVisible() && banner->property("text").toString().contains(part);
            };
            QTRY_VERIFY_WITH_TIMEOUT(tells(QStringLiteral("Below 120 m only")), TestTimeout::longMs());

            // The airborne transition creates QGCPressure, which warns on hosts without a pressure backend
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Failed to connect to pressure backend")));
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Error Initializing Pressure Sensor")));
            vehicle->sendMavCommand(vehicle->defaultComponentId(), MAV_CMD_NAV_TAKEOFF, false /* showError */, 0.0f,
                                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f /* altitude */);
            QVERIFY_TRUE_WAIT(vehicle->underway(), TestTimeout::longMs());

            const auto flyNorth = [monitor, vehicle, home] {
                (void) QMetaObject::invokeMethod(monitor, "resetVehicle", Q_ARG(bool, true));
                emit vehicle->globalPositionSampleReceived(home, 10., 0.);
            };
            flyNorth();
            QVERIFY(tells(QStringLiteral("No-fly zone in about")));

            QVERIFY(access->setAirspaceOption(stop, 1));
            vehicle->setFlightMode(vehicle->rtlFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->rtlFlightMode(), TestTimeout::mediumMs());
            flyNorth();
            QVERIFY(!tells(QStringLiteral("Stopped")));

            vehicle->setFlightMode(vehicle->missionFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->missionFlightMode(), TestTimeout::mediumMs());
            QCOMPARE(mockLink->receivedMavCommandCount(MAV_CMD_DO_REPOSITION), 0);
            flyNorth();
            QVERIFY(tells(QStringLiteral("Stopped")));
            QTRY_COMPARE_WITH_TIMEOUT(mockLink->receivedMavCommandCount(MAV_CMD_DO_REPOSITION), 1,
                                      TestTimeout::mediumMs());

            // Without data nothing would warn, so it has to be told
            QVERIFY(access->setAirspaceOption(QStringLiteral("enabled"), 0));
            const auto restoreEnabled =
                qScopeGuard([access] { (void) access->setAirspaceOption(QStringLiteral("enabled"), 1); });
            QTRY_VERIFY_WITH_TIMEOUT(tells(QStringLiteral("turned off")), TestTimeout::longMs());
        });
}

void FlyViewVideoFirstUITest::_testAirspaceLookup_data()
{
    QTest::addColumn<int>("style");

    QTest::addRow("video first") << static_cast<int>(FlyViewSettings::VideoFirst);
    QTest::addRow("classic") << static_cast<int>(FlyViewSettings::Classic);
}

void FlyViewVideoFirstUITest::_testAirspaceLookup()
{
    QFETCH(int, style);
    _flyViewStyle = static_cast<decltype(_flyViewStyle)>(style);

    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    AccessController* const access = AccessController::instance();
    const QString option = QStringLiteral("lookup");
    const auto restoreOption = qScopeGuard([access, option] { (void) access->setAirspaceOption(option, 0); });

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [&](QPointer<MockLink>, Vehicle* vehicle) {
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->coordinate().isValid(), TestTimeout::mediumMs());
            const QGeoCoordinate home = vehicle->coordinate();
            _loadZonesAround(folder, home);
            if (QTest::currentTestFailed()) {
                return;
            }
            const auto* const monitor = _window->property("civilAirspaceMonitor").value<QObject*>();
            QTRY_COMPARE_WITH_TIMEOUT(monitor->property("datasetDate").toString(), QStringLiteral("2026-12-30"),
                                      TestTimeout::longMs());

            const QString panelName = QStringLiteral("airspaceLookupPanel");
            const QString mapName = QStringLiteral("flyViewGeoMapAdapter");
            QVERIFY(!findVisibleItem(_rootItem, panelName));
            QVERIFY(access->setAirspaceOption(option, 1));
            QVERIFY(findVisibleItem(_rootItem, panelName, TestTimeout::mediumMs()));

            QQuickItem* const map = findItem(_rootItem, mapName);
            QQuickItem* const latitude = findItem(_rootItem, QStringLiteral("airspaceLookupLatitude"));
            QQuickItem* const longitude = findItem(_rootItem, QStringLiteral("airspaceLookupLongitude"));
            QQuickItem* const pin = findItem(_rootItem, QStringLiteral("airspaceLookupPin"));
            const QObject* const dialog = _window->findChild<QObject*>(QStringLiteral("airspaceLookupDialog"));
            QVERIFY(map && latitude && longitude && pin && dialog);
            const QString go = QStringLiteral("airspaceLookupGo");
            const auto isOpen = [dialog] { return dialog->property("opened").toBool(); };
            const auto center = [map] { return map->property("center").value<QGeoCoordinate>(); };
            const auto check = [&](const QGeoCoordinate& position) {
                latitude->setProperty("text", QString::number(position.latitude(), 'f', 7));
                longitude->setProperty("text", QString::number(position.longitude(), 'f', 7));
                return clickButton(go);
            };

            const QGeoCoordinate inRed(home.latitude() + 0.001, home.longitude());
            QVERIFY(check(inRed));
            QTRY_VERIFY(isOpen());
            QVERIFY(dialog->property("title").toString().contains(QStringLiteral("Red")));
            QVERIFY(dialog->property("text").toString().contains(QStringLiteral("Red test zone")));
            QVERIFY(pin->isVisible());
            QTRY_COMPARE_LT(center().distanceTo(inRed), 5.);
            QVERIFY(!map->property("pipMode").toBool());

            // Far away and in no zone. The vehicle does not pull the map back.
            const QGeoCoordinate outside(home.latitude() + 1., home.longitude());
            QVERIFY(check(outside));
            QTRY_VERIFY(!isOpen());
            QTRY_COMPARE_LT(center().distanceTo(outside), 5.);
            const QVariant geoMap = map->property("geoMap");
            QVERIFY(!geoMap.value<QObject*>()->property("followOffscreenVehicle").toBool());
            if (style == static_cast<int>(FlyViewSettings::VideoFirst)) {
                const QQuickItem* const cluster = findVisibleItem(_rootItem, QStringLiteral("flyViewFlightCluster"));
                QVERIFY(cluster);
                const qreal covered = map->height() - cluster->mapToItem(map, QPointF()).y();
                QTRY_COMPARE_GE(geoMap.value<QObject*>()->property("hintBottomMargin").toReal(), covered - 1.);
            }

            // As copied from a map app
            latitude->setProperty("text", QStringLiteral("(%1, %2)").arg(home.latitude()).arg(home.longitude()));
            longitude->setProperty("text", QString());
            QVERIFY(clickButton(go));
            QTRY_VERIFY(isOpen());
            QVERIFY(dialog->property("title").toString().contains(QStringLiteral("Yellow")));

            latitude->setProperty("text", QStringLiteral("121.5"));
            longitude->setProperty("text", QStringLiteral("25"));
            QVERIFY(clickButton(go));
            QTRY_VERIFY(!isOpen());
            QVERIFY(!pin->isVisible());

            // A tap looks up the position instead of offering the guided actions
            QVERIFY(clickItemFraction(mapName, 0.35, 0.6));
            QTRY_VERIFY(pin->isVisible());
            QVERIFY(latitude->property("text").toString() != QStringLiteral("121.5"));
            QVERIFY(!findVisibleItem(_rootItem, QStringLiteral("flyViewMapClickActions")));

            vehicle->setArmed(true, false /* showError */);
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->armed(), TestTimeout::mediumMs());
            QTRY_VERIFY(!map->property("lookupPicking").toBool());
            QVERIFY(!pin->isVisible());
            QVERIFY(clickButton(QStringLiteral("airspaceLookupOpen")));
            QVERIFY(findVisibleItem(_rootItem, panelName, TestTimeout::mediumMs()));
        });
}

void FlyViewVideoFirstUITest::_testCruiseSpeedBar_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("sticks");

    QTest::addRow("5.5 inch, sticks") << QSize(863, 485) << true;
    QTest::addRow("8.7 inch") << QSize(1340, 800) << false;
    QTest::addRow("8.7 inch, sticks") << QSize(1340, 800) << true;
}

void FlyViewVideoFirstUITest::_testCruiseSpeedBar()
{
    QFETCH(QSize, size);
    QFETCH(bool, sticks);

    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const auto restoreSticks =
        qScopeGuard([virtualJoystick, saved = virtualJoystick->rawValue()] { virtualJoystick->setRawValue(saved); });
    virtualJoystick->setRawValue(sticks);

    runWithMockLink(
        [] { return MockLink::startPX4MockLinkWithMission(MockConfiguration::OptionEnableGimbal); },
        [this, size, sticks](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            _window->resize(size);
            QTRY_COMPARE(_window->size(), size);
            QQuickItem* const bar = findItem(_rootItem, QStringLiteral("flyViewCruiseSpeedBar"));
            QVERIFY(bar);
            QVERIFY(!bar->isVisible());
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->haveMRSpeedLimits(), TestTimeout::longMs());

            // The airborne transition creates QGCPressure, which warns on hosts without a pressure backend
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Failed to connect to pressure backend")));
            ignoreLogMessage("Utilities.QGCSensors", QtWarningMsg,
                             QRegularExpression(QStringLiteral("Error Initializing Pressure Sensor")));
            vehicle->sendMavCommand(vehicle->defaultComponentId(), MAV_CMD_NAV_TAKEOFF, false /* showError */, 0.0f,
                                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f /* altitude */);
            QVERIFY_TRUE_WAIT(vehicle->airborne(), TestTimeout::longMs());
            vehicle->setFlightMode(vehicle->missionFlightMode());
            // Over the map as well as over the video
            QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), TestTimeout::mediumMs());
            _showVideoAsMain();
            if (QTest::currentTestFailed()) {
                return;
            }
            QVERIFY(bar->isVisible());

            const auto limit = [bar] { return bar->property("limit").toDouble(); };
            const double vehicleLimit = vehicle->maximumHorizontalSpeedMultirotorMetersSecond();
            QCOMPARE(limit(), vehicleLimit);
            QVERIFY(vehicleLimit > 3.);

            const auto rectOf = [](const QQuickItem* item) {
                return item->mapRectToScene(QRectF(QPointF(), item->size()));
            };
            QStringList others{QStringLiteral("flyViewFlightCluster"), QStringLiteral("flyViewPrimaryAction"),
                               QStringLiteral("flyViewPipView"), QStringLiteral("gimbalPitchUpButton"),
                               QStringLiteral("gimbalPitchDownButton")};
            if (sticks) {
                others << QStringLiteral("virtualJoystickLeftStick") << QStringLiteral("virtualJoystickRightStick");
            }
            for (const QString& name : std::as_const(others)) {
                const QQuickItem* const other = findVisibleItem(_rootItem, name, TestTimeout::mediumMs());
                QVERIFY2(other, qPrintable(name));
                QTRY_VERIFY2(!rectOf(other).adjusted(1, 1, -1, -1).intersects(rectOf(bar)), qPrintable(name));
            }
            // At the edge of the screen, where a small one has the room for it
            if (size.height() >= 800) {
                QTRY_VERIFY(bar->x() < 1.);
            }
            const QQuickItem* const handle = findVisibleItem(_rootItem, QStringLiteral("cruiseSpeedHandle"));
            QVERIFY(handle);
            QTRY_VERIFY2(
                handle->parentItem()->height() > handle->height() * 2,
                qPrintable(
                    QStringLiteral("track %1, handle %2").arg(handle->parentItem()->height()).arg(handle->height())));

            const auto sentSpeed = [mockLink] {
                mavlink_message_t message{};
                if (!mockLink->lastReceivedMavlinkMessage(MAVLINK_MSG_ID_COMMAND_LONG, message) ||
                    mavlink_msg_command_long_get_command(&message) != MAV_CMD_DO_CHANGE_SPEED) {
                    return qQNaN();
                }
                return static_cast<double>(mavlink_msg_command_long_get_param2(&message));
            };

            // A mere touch changes nothing, dragging to the end asks for the highest speed
            const QPoint grip = rectOf(handle).center().toPoint();
            QTest::mouseClick(_window, Qt::LeftButton, Qt::NoModifier, grip);
            QVERIFY(qIsNaN(bar->property("target").toDouble()));
            QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, grip);
            QTest::mouseMove(_window, grip - QPoint(0, 30));
            QTest::mouseMove(_window, QPoint(grip.x(), 1));
            QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, QPoint(grip.x(), 1));
            QCOMPARE(bar->property("target").toDouble(), vehicleLimit);
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), vehicleLimit, TestTimeout::mediumMs());

            // Avoidance allows less, and takes the mission over in its own mode
            const auto sendFromAvoidance = [mockLink, vehicle] {
                mavlink_message_t message{};
                (void) mavlink_msg_heartbeat_pack(static_cast<uint8_t>(vehicle->id()), MAV_COMP_ID_OBSTACLE_AVOIDANCE,
                                                  &message, MAV_TYPE_ONBOARD_CONTROLLER, MAV_AUTOPILOT_INVALID, 0, 0,
                                                  MAV_STATE_ACTIVE);
                mockLink->respondWithMavlinkMessage(message);
                (void) mavlink_msg_velocity_limits_pack(static_cast<uint8_t>(vehicle->id()),
                                                        MAV_COMP_ID_OBSTACLE_AVOIDANCE, &message, 3.f, qQNaN(),
                                                        qQNaN());
                mockLink->respondWithMavlinkMessage(message);
            };
            sendFromAvoidance();
            QTRY_COMPARE_WITH_TIMEOUT(limit(), 3., TestTimeout::mediumMs());
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("cruiseSpeedAvoidance"), TestTimeout::shortMs()));
            QCOMPARE(bar->property("target").toDouble(), 3.);
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), 3., TestTimeout::mediumMs());
            sendFromAvoidance();
            vehicle->setFlightMode(vehicle->offboardFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->offboardFlightMode(), TestTimeout::mediumMs());
            QVERIFY(bar->isVisible());

            // Without avoidance the higher limit is back, but not the higher speed
            vehicle->setFlightMode(vehicle->missionFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(limit(), vehicleLimit, TestTimeout::longMs());
            QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), TestTimeout::mediumMs());
            QCOMPARE(bar->property("target").toDouble(), 3.);

            QVERIFY(clickButton(QStringLiteral("cruiseSpeedRestore")));
            QVERIFY(qIsNaN(bar->property("target").toDouble()));
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), vehicle->missionSpeedMultirotorMetersSecond(),
                                      TestTimeout::mediumMs());

            // The way back starts at the usual speed and has its own
            const auto setTarget = [bar](double speed) {
                return QMetaObject::invokeMethod(bar, "setTarget", Q_ARG(QVariant, speed));
            };
            QVERIFY(setTarget(2.5));
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), 2.5, TestTimeout::mediumMs());
            vehicle->setFlightMode(vehicle->rtlFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->rtlFlightMode(), TestTimeout::mediumMs());
            QTRY_VERIFY(qIsNaN(bar->property("target").toDouble()));
            QVERIFY(bar->isVisible());
            // Not "default speed", which PX4 does not take up at once
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), vehicle->missionSpeedMultirotorMetersSecond(),
                                      TestTimeout::mediumMs());
            sendFromAvoidance();
            QTRY_COMPARE_WITH_TIMEOUT(limit(), 3., TestTimeout::mediumMs());
            vehicle->setFlightMode(vehicle->offboardFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(vehicle->flightMode(), vehicle->offboardFlightMode(), TestTimeout::mediumMs());
            QVERIFY(qIsNaN(bar->property("target").toDouble()));
            QVERIFY(setTarget(2.));
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), 2., TestTimeout::mediumMs());
            vehicle->setFlightMode(vehicle->missionFlightMode());
            QTRY_COMPARE_WITH_TIMEOUT(bar->property("target").toDouble(), 2.5, TestTimeout::mediumMs());
            QTRY_COMPARE_WITH_TIMEOUT(sentSpeed(), 2.5, TestTimeout::mediumMs());
        });
}

void FlyViewVideoFirstUITest::_testGripperIsBehindMore()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle* vehicle) {
            QVERIFY(vehicle->hasGripper());
            const QString releaseName = QStringLiteral("gripperAction_0");
            const QString moreName = QStringLiteral("flyViewCameraMoreButton");

            const QString logoName = QStringLiteral("toolbar_qgcLogo");
            QVERIFY(clickButton(logoName));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("toolbar_viewPlan"), TestTimeout::mediumMs()));
            QVERIFY(!findVisibleItem(_rootItem, releaseName, 0));
            QVERIFY(clickButton(QStringLiteral("toolbar_viewFly")));

            QTRY_VERIFY(!findVisibleItem(_rootItem, QStringLiteral("toolbar_viewPlan"), 0));
            QVERIFY(findVisibleItem(_rootItem, moreName, TestTimeout::mediumMs()));
            QVERIFY(clickButton(moreName));
            QVERIFY(findVisibleItem(_rootItem, releaseName, TestTimeout::mediumMs()));
            const QQuickItem* const panel = findVisibleItem(_rootItem, QStringLiteral("flyViewGripperPanel"));
            QVERIFY(panel);
            QVERIFY(QRectF(QPointF(), QSizeF(_window->size()))
                        .contains(panel->mapRectToScene(QRectF(QPointF(), panel->size()))));
            QVERIFY(clickButton(moreName));
            QTRY_VERIFY(!panel->isVisible());
        });
}

void FlyViewVideoFirstUITest::_testNearestObstacleInCompass_data()
{
    QTest::addColumn<QSize>("size");

    QTest::addRow("5.5 inch") << QSize(863, 485);
    QTest::addRow("8.7 inch") << QSize(1340, 800);
}

void FlyViewVideoFirstUITest::_testNearestObstacleInCompass()
{
    QFETCH(QSize, size);

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(MockConfiguration::OptionEnableProximity); },
        [this, size](QPointer<MockLink>, Vehicle*) {
            _window->resize(size);
            QTRY_COMPARE(_window->size(), size);

            const QQuickItem* const nearest =
                findVisibleItem(_rootItem, QStringLiteral("flightClusterNearestObstacle"), TestTimeout::longMs());
            QVERIFY(nearest);
            const QQuickItem* const heading = findVisibleItem(_rootItem, QStringLiteral("flightClusterHeading"));
            const QQuickItem* const cluster = findVisibleItem(_rootItem, QStringLiteral("flyViewFlightCluster"));
            QVERIFY(heading);
            QVERIFY(cluster);
            const auto rect = [](const QQuickItem* item) {
                return item->mapRectToScene(QRectF(QPointF(), item->size()));
            };
            QTRY_VERIFY(rect(cluster).contains(rect(nearest)));
            QVERIFY(!rect(heading).adjusted(1, 1, -1, -1).intersects(rect(nearest)));
        });
}

void FlyViewVideoFirstUITest::_testMapButtonsMakeWayForTerrainProgress()
{
    const QString mapIsMainKey = QStringLiteral("QGCQml/MainFlyWindowIsMap");
    const QVariant savedMapIsMain = QSettings().value(mapIsMainKey);
    const auto restoreMain = qScopeGuard([&mapIsMainKey, &savedMapIsMain] {
        QSettings settings;
        if (savedMapIsMain.isValid()) {
            settings.setValue(mapIsMainKey, savedMapIsMain);
        } else {
            settings.remove(mapIsMainKey);
        }
    });
    QSettings().setValue(mapIsMainKey, true);

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink>, Vehicle* vehicle) {
                        const QQuickItem* const button =
                            findVisibleItem(_rootItem, QStringLiteral("geoMapCompassButton"), TestTimeout::mediumMs());
                        QVERIFY(button);
                        auto* const terrain = qobject_cast<TerrainFactGroup*>(vehicle->terrainFactGroup());
                        QVERIFY(terrain);
                        terrain->blocksPending()->setRawValue(5);
                        const QQuickItem* const progress =
                            findVisibleItem(_rootItem, QStringLiteral("terrainProgress"), TestTimeout::mediumMs());
                        QVERIFY(progress);
                        const auto sceneRect = [](const QQuickItem* item) {
                            return item->mapRectToScene(QRectF(QPointF(), item->size()));
                        };
                        QTRY_VERIFY(!sceneRect(progress).intersects(sceneRect(button)));
                    });
}

void FlyViewVideoFirstUITest::_testPipResizeHandleFacesTheFreeSide_data()
{
    QTest::addColumn<bool>("sticks");

    QTest::addRow("at the bottom") << false;
    QTest::addRow("at the top, above the sticks") << true;
}

void FlyViewVideoFirstUITest::_testPipResizeHandleFacesTheFreeSide()
{
    QFETCH(bool, sticks);

    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const auto restoreSticks =
        qScopeGuard([virtualJoystick, saved = virtualJoystick->rawValue()] { virtualJoystick->setRawValue(saved); });
    virtualJoystick->setRawValue(sticks);

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this, sticks](QPointer<MockLink>, Vehicle*) {
                        QQuickItem* const pip =
                            findVisibleItem(_rootItem, QStringLiteral("flyViewPipView"), TestTimeout::mediumMs());
                        QVERIFY2(pip, "PiP view not visible");
                        // Hidden until the mouse is over it on a desktop
                        QQuickItem* const handle = findItem(_rootItem, QStringLiteral("pipResizeHandle"));
                        QVERIFY(handle);
                        QTRY_COMPARE(pip->property("atTop").toBool(), sticks);
                        QTRY_COMPARE(handle->y(), sticks ? pip->height() - handle->height() : 0.0);
                        QCOMPARE(handle->x() + handle->width(), pip->width());

                        const qreal width = pip->width();
                        const qreal height = pip->height();
                        const QPoint start =
                            handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
                        const QPoint outwards(60, sticks ? 35 : -35);
                        QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, start);
                        QTest::mouseMove(_window, start + (outwards / 2));
                        QTest::mouseMove(_window, start + outwards);
                        QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, start + outwards);
                        QTRY_COMPARE_GT(pip->width(), width + 30);
                        QVERIFY(pip->height() > height);
                        QTRY_COMPARE(handle->y(), sticks ? pip->height() - handle->height() : 0.0);
                    });
}

void FlyViewVideoFirstUITest::_testSticksAreSentDuringModeChange()
{
    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const auto restoreSticks =
        qScopeGuard([virtualJoystick, saved = virtualJoystick->rawValue()] { virtualJoystick->setRawValue(saved); });
    virtualJoystick->setRawValue(true);

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink> mockLink, Vehicle* vehicle) {
                        const auto sticksSent = [mockLink] {
                            return mockLink->receivedMavlinkMessageCount(MAVLINK_MSG_ID_MANUAL_CONTROL);
                        };
                        QTRY_COMPARE_GT_WITH_TIMEOUT(sticksSent(), 0, TestTimeout::longMs());

                        // The vehicle never confirms the mode, so the change takes as long as it can
                        mockLink->setIgnoreSetMode(true);
                        QElapsedTimer elapsed;
                        int sentBefore = 0;
                        // The button to hold triggers its action at the end of an animation, during which QML timers
                        // cannot run
                        QVariantAnimation hold;
                        (void) connect(&hold, &QAbstractAnimation::finished, vehicle, [&] {
                            sentBefore = sticksSent();
                            elapsed.start();
                            vehicle->guidedModeRTL(false /* smartRTL */);
                        });
                        hold.setDuration(50);
                        hold.setStartValue(0.0);
                        hold.setEndValue(1.0);
                        hold.start();
                        QTRY_VERIFY(elapsed.isValid());
                        QTRY_COMPARE_GT(sticksSent(), sentBefore + 10);
                        // PX4 takes the sticks for lost after half a second. This allows for a slow test host.
                        QCOMPARE_LT(elapsed.elapsed(), 1000);
                    });
}

void FlyViewVideoFirstUITest::_testLayoutCanBeSwitched()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink>, Vehicle*) {
                        Fact* const style = SettingsManager::instance()->flyViewSettings()->flyViewStyle();
                        const QString cluster = QStringLiteral("flyViewFlightCluster");
                        const QString takeoff = QStringLiteral("flyToolStrip_takeoffButton");
                        const QString values = QStringLiteral("flyViewBottomRightRowLayout");
                        QVERIFY(findVisibleItem(_rootItem, cluster, TestTimeout::mediumMs()));
                        QVERIFY(!findVisibleItem(_rootItem, takeoff));
                        QVERIFY(!findVisibleItem(_rootItem, values));

                        style->setRawValue(FlyViewSettings::Classic);
                        QVERIFY(findVisibleItem(_rootItem, takeoff, TestTimeout::mediumMs()));
                        QVERIFY(findVisibleItem(_rootItem, values));
                        QVERIFY(!findVisibleItem(_rootItem, cluster));

                        style->setRawValue(FlyViewSettings::VideoFirst);
                        QVERIFY(findVisibleItem(_rootItem, cluster, TestTimeout::mediumMs()));
                        QTRY_VERIFY(!findVisibleItem(_rootItem, takeoff));
                    });
}

#include "FlyViewOccluderUITest.h"

#include <memory>
#include <utility>

#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QtMath>
#include <QtGui/QPointingDevice>
#include <QtPositioning/QGeoCoordinate>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include "AppSettings.h"
#include "Fact.h"
#include "FlyViewSettings.h"
#include "GeoMapCamera.h"
#include "GeoScene.h"
#include "MapPositionTracker.h"
#include "MockLink.h"
#include "MultiVehicleManager.h"
#include "QmlObjectListModel.h"
#include "SettingsManager.h"
#include "Vehicle.h"
#include "VideoSettings.h"

UT_REGISTER_TEST(FlyViewOccluderUITest, TestLabel::Integration)

namespace {
// Generous ceilings: first appearance of loader/engine-gated items vs. QTRY settle polling
constexpr int kItemAppearTimeoutMs = 10000;
constexpr int kSettleTimeoutMs = 5000;

QPointingDevice* touchDevice()
{
    static const std::unique_ptr<QPointingDevice> device(QTest::createTouchDevice());
    return device.get();
}
}  // namespace

// Map following treats the Fly View widgets as occluders: a vehicle hidden under
// the bottom right instrument row recenters the map, a vehicle in the clear does not
void FlyViewOccluderUITest::_testVehicleUnderWidgetRecenters()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle*) {
            QQuickItem* const mapItem =
                findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
            QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
            QQuickItem* const geoMap = mapItem->parentItem();
            auto* const cam = geoMap->findChild<GeoMapCamera*>(QStringLiteral("geoMapCamera"));
            QVERIFY2(cam, "GeoMapCamera not found");
            auto* const scene = geoMap->findChild<GeoScene*>(QStringLiteral("geoMapScene"));
            QVERIFY2(scene, "GeoScene not found");
            auto* const positionTracker = geoMap->findChild<MapPositionTracker*>();
            QVERIFY2(positionTracker, "MapPositionTracker not found");
            const auto placeVehicleAt = [geoMap, cam, scene](const QPointF& screenPoint) {
                const auto vehicleCoordinate = geoMap->property("_trackedVehicleCoordinate").value<QGeoCoordinate>();
                cam->setCenter(scene->centerForCoordinateAtScreenPoint(vehicleCoordinate, screenPoint));
            };

            QQuickItem* const bottomRightRow =
                findVisibleItem(_rootItem, QStringLiteral("flyViewBottomRightRowLayout"), kItemAppearTimeoutMs);
            QVERIFY2(bottomRightRow, "Bottom right instrument row not visible");
            QTRY_VERIFY_WITH_TIMEOUT(bottomRightRow->width() > 0 && bottomRightRow->height() > 0, kSettleTimeoutMs);

            // The one-shot centering on the first vehicle position would also move the map
            QTRY_VERIFY_WITH_TIMEOUT(positionTracker->firstVehiclePositionReceived(), kItemAppearTimeoutMs);

            QSignalSpy recenterSpy(positionTracker, &MapPositionTracker::recenterVehicleTo);
            placeVehicleAt(QPointF(mapItem->width() / 2, mapItem->height() / 2));
            QVERIFY_NO_SIGNAL_WAIT(recenterSpy, TestTimeout::shortMs());

            placeVehicleAt(mapItem->mapFromItem(bottomRightRow,
                                                QPointF(bottomRightRow->width() / 2, bottomRightRow->height() / 2)));
            QTRY_VERIFY_WITH_TIMEOUT(recenterSpy.count() > 0, kSettleTimeoutMs);
        });
}

// Dragging a virtual joystick pad moves the stick and leaves the map below it alone
void FlyViewOccluderUITest::_testVirtualJoystickDragMovesStickNotMap_data()
{
    QTest::addColumn<QString>("stickName");
    QTest::addColumn<bool>("touch");

    QTest::addRow("left, touch") << QStringLiteral("virtualJoystickLeftStick") << true;
    QTest::addRow("right, touch") << QStringLiteral("virtualJoystickRightStick") << true;
    QTest::addRow("left, mouse") << QStringLiteral("virtualJoystickLeftStick") << false;
    QTest::addRow("right, mouse") << QStringLiteral("virtualJoystickRightStick") << false;
}

void FlyViewOccluderUITest::_testVirtualJoystickDragMovesStickNotMap()
{
    QFETCH(QString, stickName);
    QFETCH(bool, touch);

    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const QVariant savedVirtualJoystick = virtualJoystick->rawValue();
    const auto restoreSetting = qScopeGuard([&] { virtualJoystick->setRawValue(savedVirtualJoystick); });
    virtualJoystick->setRawValue(true);

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [&](QPointer<MockLink>, Vehicle*) {
            QQuickItem* const mapItem =
                findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
            QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
            auto* const cam = mapItem->parentItem()->findChild<GeoMapCamera*>(QStringLiteral("geoMapCamera"));
            QVERIFY2(cam, "GeoMapCamera not found");
            auto* const positionTracker = mapItem->parentItem()->findChild<MapPositionTracker*>();
            QVERIFY2(positionTracker, "MapPositionTracker not found");
            // The one-shot centering on the first vehicle position would also move the map
            QTRY_VERIFY_WITH_TIMEOUT(positionTracker->firstVehiclePositionReceived(), kItemAppearTimeoutMs);

            QQuickItem* const stick = findVisibleItem(_rootItem, stickName, kItemAppearTimeoutMs);
            QVERIFY2(stick, qPrintable(stickName));
            QTRY_VERIFY_WITH_TIMEOUT(stick->width() > 0, kSettleTimeoutMs);

            const QPoint start = stick->mapToScene(QPointF(stick->width() / 2, stick->height() / 2)).toPoint();
            const int reach = qCeil(stick->width());
            const QGeoCoordinate mapCenter = cam->center();
            QSignalSpy mapClickedSpy(mapItem->parentItem(), SIGNAL(mapClicked(QVariant)));
            QVERIFY(mapClickedSpy.isValid());

            if (touch) {
                QTest::touchEvent(_window, touchDevice()).press(0, start);
            } else {
                QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, start);
            }
            constexpr int kSteps = 10;
            for (int step = 1; step <= kSteps; ++step) {
                const QPoint point = start - QPoint(0, reach * step / kSteps);
                if (touch) {
                    QTest::touchEvent(_window, touchDevice()).move(0, point);
                } else {
                    QTest::mouseMove(_window, point);
                }
            }
            QTRY_COMPARE_WITH_TIMEOUT(stick->property("yAxis").toReal(), 1.0, kSettleTimeoutMs);
            QCOMPARE(cam->center(), mapCenter);

            const QPoint end = start - QPoint(0, reach);
            if (touch) {
                QTest::touchEvent(_window, touchDevice()).release(0, end);
            } else {
                QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, end);
            }
            QTRY_VERIFY_WITH_TIMEOUT(!stick->property("touchActive").toBool(), kSettleTimeoutMs);

            if (touch) {
                QTest::touchEvent(_window, touchDevice()).press(0, start);
                QTest::touchEvent(_window, touchDevice()).release(0, start);
            } else {
                QTest::mouseClick(_window, Qt::LeftButton, Qt::NoModifier, start);
            }
            QVERIFY_NO_SIGNAL_WAIT(mapClickedSpy, TestTimeout::shortMs());

            if (touch) {
                // One thumb on each pad, as in flight
                QQuickItem* const otherStick =
                    findVisibleItem(_rootItem, stickName == QStringLiteral("virtualJoystickLeftStick")
                                                   ? QStringLiteral("virtualJoystickRightStick")
                                                   : QStringLiteral("virtualJoystickLeftStick"));
                QVERIFY2(otherStick, "Other stick not visible");
                const QPoint otherStart =
                    otherStick->mapToScene(QPointF(otherStick->width() / 2, otherStick->height() / 2)).toPoint();
                QTest::touchEvent(_window, touchDevice()).press(0, start).press(1, otherStart);
                for (int step = 1; step <= kSteps; ++step) {
                    const QPoint offset(0, reach * step / kSteps);
                    QTest::touchEvent(_window, touchDevice()).move(0, start - offset).move(1, otherStart - offset);
                }
                QTRY_COMPARE_WITH_TIMEOUT(stick->property("yAxis").toReal(), 1.0, kSettleTimeoutMs);
                QTRY_COMPARE_WITH_TIMEOUT(otherStick->property("yAxis").toReal(), 1.0, kSettleTimeoutMs);
                QCOMPARE(cam->center(), mapCenter);
                QTest::touchEvent(_window, touchDevice()).release(0, end).release(1, otherStart - QPoint(0, reach));
                QTRY_VERIFY_WITH_TIMEOUT(!otherStick->property("touchActive").toBool(), kSettleTimeoutMs);
            }
        });
}

// A tap anywhere on the toolbar is for the toolbar: the map below it neither opens its click menu nor moves
void FlyViewOccluderUITest::_testToolBarKeepsTapsOffMap()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle*) {
            QQuickItem* const mapItem =
                findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
            QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
            QQuickItem* const toolBar =
                findVisibleItem(_rootItem, QStringLiteral("flyViewToolBar"), kItemAppearTimeoutMs);
            QVERIFY2(toolBar, "Toolbar not visible");
            QSignalSpy mapClickedSpy(mapItem->parentItem(), SIGNAL(mapClicked(QVariant)));
            QVERIFY(mapClickedSpy.isValid());

            // Fingers are seldom still
            const QList<QPoint> moves{QPoint(0, 0), QPoint(3, 2), QPoint(0, 5)};
            QStringList reached;
            constexpr int kPlaces = 25;
            for (int place = 1; place < kPlaces; ++place) {
                for (const QPoint& move : moves) {
                    const QPoint start =
                        toolBar->mapToScene(QPointF(toolBar->width() * place / kPlaces, toolBar->height() / 2))
                            .toPoint();
                    QTest::touchEvent(_window, touchDevice()).press(0, start);
                    if (!move.isNull()) {
                        QTest::touchEvent(_window, touchDevice()).move(0, start + move);
                    }
                    QTest::touchEvent(_window, touchDevice()).release(0, start + move);
                    QCoreApplication::processEvents();
                    if (mapClickedSpy.count() > 0) {
                        reached.append(QStringLiteral("%1/%2 moved %3").arg(place).arg(kPlaces).arg(move.y()));
                        mapClickedSpy.clear();
                    }
                    // Closes what the tap opened
                    QTest::keyClick(_window, Qt::Key_Escape);
                }
            }
            QVERIFY2(reached.isEmpty(), qPrintable(reached.join(QStringLiteral(", "))));
        });
}

void FlyViewOccluderUITest::_testFlightModeMenuKeepsTapsOffMap()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle*) {
            QQuickItem* const mapItem =
                findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
            QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
            QQuickItem* const indicator =
                findVisibleItem(_rootItem, QStringLiteral("toolbar_flightModeIndicator"), kItemAppearTimeoutMs);
            QVERIFY2(indicator, "Flight mode indicator not visible");
            const QString mapActions = QStringLiteral("flyViewMapClickActions");

            const auto press = [this](const QPoint& at) { QTest::touchEvent(_window, touchDevice()).press(0, at); };
            const auto move = [this](const QPoint& at) { QTest::touchEvent(_window, touchDevice()).move(0, at); };
            const auto release = [this](const QPoint& at) { QTest::touchEvent(_window, touchDevice()).release(0, at); };
            const auto sceneCenter = [](const QQuickItem* item) {
                return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
            };

            const QStringList gestures{QStringLiteral("hold"),         QStringLiteral("hold and move"),
                                       QStringLiteral("hold and tap"), QStringLiteral("tap"),
                                       QStringLiteral("double tap"),   QStringLiteral("gap"),
                                       QStringLiteral("outside"),      QStringLiteral("double tap outside")};
            QStringList reached;
            for (const QString& gesture : gestures) {
                const QPoint opener = sceneCenter(indicator);
                press(opener);
                release(opener);
                QQuickItem* const button =
                    findVisibleItem(_rootItem, QStringLiteral("flightModeButton_1"), kItemAppearTimeoutMs);
                QVERIFY2(button, qPrintable(gesture));
                QTRY_VERIFY_WITH_TIMEOUT(button->width() > 0 && sceneCenter(button).y() > opener.y(), kSettleTimeoutMs);
                const QPointer<QQuickItem> guardedButton(button);
                const QPoint center = sceneCenter(button);
                const QPoint gap = button->mapToScene(QPointF(button->width() / 2, button->height() + 1)).toPoint();
                const QPoint outside(_window->width() * 2 / 3, _window->height() / 2);

                if (gesture.startsWith(QStringLiteral("hold"))) {
                    press(center);
                    // Choosing a mode closes the menu below the finger
                    QTRY_VERIFY_WITH_TIMEOUT(!guardedButton || !guardedButton->isVisible(), kSettleTimeoutMs);
                    if (gesture != QStringLiteral("hold")) {
                        move(center + QPoint(2, 1));
                    }
                    release(center + QPoint(2, 1));
                    if (gesture == QStringLiteral("hold and tap")) {
                        press(center);
                        release(center);
                    }
                } else {
                    const QPoint at = gesture == QStringLiteral("gap")              ? gap
                                      : gesture.contains(QStringLiteral("outside")) ? outside
                                                                                    : center;
                    const int taps = gesture.startsWith(QStringLiteral("double")) ? 2 : 1;
                    for (int tap = 0; tap < taps; ++tap) {
                        press(at);
                        release(at);
                    }
                }
                if (findVisibleItem(_rootItem, mapActions, TestTimeout::shortMs())) {
                    reached.append(gesture);
                }
                QTest::keyClick(_window, Qt::Key_Escape);
                QTRY_VERIFY_WITH_TIMEOUT(!guardedButton || !guardedButton->isVisible(), kSettleTimeoutMs);
            }
            QVERIFY2(reached.isEmpty(), qPrintable(reached.join(QStringLiteral(", "))));

            // The map takes taps again soon after the menu closed
            const QPoint onMap(_window->width() * 2 / 3, _window->height() / 2);
            const auto tapOpensActions = [&] {
                press(onMap);
                release(onMap);
                return findVisibleItem(_rootItem, mapActions, 0) != nullptr;
            };
            QVERIFY(waitForCondition(tapOpensActions, kSettleTimeoutMs, QStringLiteral("map actions")));
        });
}

void FlyViewOccluderUITest::_testInstrumentPanelChoices()
{
    Fact* const choice = SettingsManager::instance()->flyViewSettings()->instrumentQmlFile2();
    const auto restoreSetting = qScopeGuard([choice, saved = choice->rawValue()] { choice->setRawValue(saved); });

    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this, choice](QPointer<MockLink>, Vehicle*) {
                        choice->setRawValue(choice->rawDefaultValue());
                        QQuickItem* const panel =
                            findVisibleItem(_rootItem, QStringLiteral("flyViewInstrumentPanel"), kItemAppearTimeoutMs);
                        QVERIFY2(panel, "Instrument panel not visible");
                        QTRY_COMPARE_GT_WITH_TIMEOUT(panel->width(), 0.0, kSettleTimeoutMs);
                        const qreal usualWidth = panel->width();

                        const QString widgets = QStringLiteral("qrc:/qml/QGroundControl/FlightMap/Widgets/");
                        choice->setRawValue(widgets + QStringLiteral("SmallCompassAttitude.qml"));
                        QTRY_COMPARE_LT_WITH_TIMEOUT(panel->width(), usualWidth * 0.8, kSettleTimeoutMs);
                        QCOMPARE_GT(panel->width(), 0.0);
                        choice->setRawValue(widgets + QStringLiteral("NoInstrumentPanel.qml"));
                        QTRY_COMPARE_WITH_TIMEOUT(panel->width(), 0.0, kSettleTimeoutMs);
                    });
}

// A collapsed PiP only covers the map with its restore button, so only that is an occluder
void FlyViewOccluderUITest::_testCollapsedPipOccludesRestoreButtonOnly()
{
    // A configured video stream is what makes the Fly View offer PiP
    Fact* const videoSource = SettingsManager::instance()->videoSettings()->videoSource();
    const QVariant savedVideoSource = videoSource->rawValue();
    const auto videoGuard =
        qScopeGuard([videoSource, savedVideoSource] { videoSource->setRawValue(savedVideoSource); });
    videoSource->setRawValue(QString::fromLatin1(VideoSettings::videoSourceUDPH264));

    startUI();
    if (QTest::currentTestFailed())
        return;

    const QPointer<QQuickItem> pipView =
        findVisibleItem(_rootItem, QStringLiteral("flyViewPipView"), kItemAppearTimeoutMs);
    QVERIFY2(pipView, "PiP view not visible");
    const QQuickItem* const fullView = pipView->parentItem();
    QCOMPARE_LT(qAbs((pipView->width() * fullView->height()) - (pipView->height() * fullView->width())), 1.0);
    QQuickItem* const widgetLayer = findVisibleItem(_rootItem, QStringLiteral("flyViewWidgetLayer"));
    QVERIFY2(widgetLayer, "Fly View widget layer not visible");
    QObject* const occluders = widgetLayer->property("occluders").value<QObject*>();
    QVERIFY2(occluders, "Widget layer occluders not found");

    // The collapsed state is persisted: restore it even if an assertion bails out early
    const auto expandGuard = qScopeGuard([pipView] {
        if (pipView) {
            QMetaObject::invokeMethod(pipView, "_setPipIsExpanded", Q_ARG(QVariant, true));
        }
    });
    const auto pipOccluderSize = [occluders] { return occluders->property("pipView").toRectF().size(); };
    const auto pipOccupiedSize = [pipView] { return pipView->property("occupiedRect").toRectF().size(); };

    QCOMPARE(pipOccupiedSize(), pipView->size());
    QCOMPARE(pipOccluderSize(), pipView->size());

    // The hide button only shows on hover
    QVERIFY(QMetaObject::invokeMethod(pipView, "_setPipIsExpanded", Q_ARG(QVariant, false)));
    QCOMPARE_LT(pipOccupiedSize().height(), pipView->height() / 2);
    QCOMPARE(pipOccluderSize(), pipOccupiedSize());

    QVERIFY(QMetaObject::invokeMethod(pipView, "_setPipIsExpanded", Q_ARG(QVariant, true)));
    QCOMPARE(pipOccluderSize(), pipView->size());

    stopUI();
}

FlyViewOccluderUITest::MapReaction FlyViewOccluderUITest::_mapReactionAt(GeoMapCamera* camera, const QPoint& start)
{
    const QGeoCoordinate center = camera->center();
    const double distance = camera->distance();

    // Long enough to end outside a button, so nothing is clicked
    constexpr int kDragLength = 120;
    constexpr int kSteps = 5;
    const QPoint delta(0, (start.y() > (_window->height() / 2)) ? -kDragLength : kDragLength);
    bool panned = false;
    for (const bool touch : {false, true}) {
        if (touch) {
            QTest::touchEvent(_window, touchDevice()).press(0, start);
        } else {
            QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, start);
        }
        for (int step = 1; step <= kSteps; ++step) {
            const QPoint point = start + (delta * step / kSteps);
            if (touch) {
                // Touch moves within one frame are delivered as one, unlike those of a finger
                QSignalSpy frameSpy(_window, &QQuickWindow::frameSwapped);
                QTest::touchEvent(_window, touchDevice()).move(0, point);
                _window->update();
                if (!frameSpy.wait(kSettleTimeoutMs)) {
                    QTest::qFail("No frame was rendered during the touch drag", __FILE__, __LINE__);
                }
            } else {
                QTest::mouseMove(_window, point);
            }
        }
        if (touch) {
            QTest::touchEvent(_window, touchDevice()).release(0, start + delta);
        } else {
            QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, start + delta);
        }
        const bool moved = camera->center().distanceTo(center) > 0.01;
        camera->setCenter(center);
        // Free map and markers pan with both, so one of them alone is a failure either way
        if (touch && (moved != panned)) {
            QTest::qFail("The map reacts differently to touch and mouse drags", __FILE__, __LINE__);
        }
        panned = panned || moved;
    }

    QTest::wheelEvent(_window, start, QPoint(0, 120));
    const bool zoomed = !qFuzzyCompare(camera->distance(), distance);

    camera->setDistance(distance);
    camera->setCenter(center);
    return {panned, zoomed};
}

void FlyViewOccluderUITest::_verifyWidgetKeepsGestures(GeoMapCamera* camera, const QString& objectName,
                                                       const QPointF& fraction)
{
    QQuickItem* const item = findVisibleItem(_rootItem, objectName, kItemAppearTimeoutMs);
    QVERIFY2(item, qPrintable(objectName));
    QTRY_VERIFY_WITH_TIMEOUT(item->width() > 0 && item->height() > 0, kSettleTimeoutMs);
    const QPointF position(item->width() * fraction.x(), item->height() * fraction.y());
    const MapReaction reaction = _mapReactionAt(camera, item->mapToScene(position).toPoint());
    QVERIFY2(!reaction.panned, qPrintable(QStringLiteral("A drag on %1 panned the map").arg(objectName)));
    QVERIFY2(!reaction.zoomed, qPrintable(QStringLiteral("A scroll on %1 zoomed the map").arg(objectName)));
}

// Drags and scrolls that start on a button or panel are not for the map, the ones on the free map are
void FlyViewOccluderUITest::_testFlyViewWidgetsKeepGesturesOffMap()
{
    runWithMockLink([] { return MockLink::startPX4MockLink(); },
                    [this](QPointer<MockLink>, Vehicle*) {
                        QQuickItem* const mapItem =
                            findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
                        QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
                        auto* const camera =
                            mapItem->parentItem()->findChild<GeoMapCamera*>(QStringLiteral("geoMapCamera"));
                        QVERIFY2(camera, "GeoMapCamera not found");
                        auto* const positionTracker = mapItem->parentItem()->findChild<MapPositionTracker*>();
                        QVERIFY2(positionTracker, "MapPositionTracker not found");
                        // The one-shot centering on the first vehicle position would also move the map
                        QTRY_VERIFY_WITH_TIMEOUT(positionTracker->firstVehiclePositionReceived(), kItemAppearTimeoutMs);

                        const std::pair<const char*, QPointF> widgets[] = {
                            {"toolbar_qgcLogo", {0.5, 0.5}},
                            {"toolbar_mainStatusIndicator", {0.5, 0.5}},
                            {"toolbar_flightModeIndicator", {0.5, 0.5}},
                            {"flyToolStrip_takeoffButton", {0.5, 0.5}},
                            {"geoMapModeButton", {0.5, 0.5}},
                            {"geoMapCompassButton", {0.5, 0.5}},
                            // Telemetry values, then the compass
                            {"flyViewBottomRightRowLayout", {0.1, 0.95}},
                            {"flyViewBottomRightRowLayout", {0.8, 0.7}},
                        };
                        for (const auto& [objectName, fraction] : widgets) {
                            _verifyWidgetKeepsGestures(camera, QString::fromLatin1(objectName), fraction);
                            if (QTest::currentTestFailed()) {
                                return;
                            }
                        }

                        const MapReaction freeMap =
                            _mapReactionAt(camera, QPoint(_window->width() * 2 / 5, _window->height() * 2 / 5));
                        QVERIFY2(freeMap.panned, "A drag on the free map did not pan it");
                        QVERIFY2(freeMap.zoomed, "A scroll on the free map did not zoom it");
                    });
}

void FlyViewOccluderUITest::_testPlanViewPanelsKeepGesturesOffMap()
{
    setUseGeoMapPlanEngine(true);
    startUI();
    if (QTest::currentTestFailed()) {
        return;
    }
    QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_viewPlan")));
    QQuickItem* const map = findVisibleItem(_rootItem, QStringLiteral("planView_map"), kItemAppearTimeoutMs);
    QVERIFY2(map, "Plan map not visible");
    auto* const camera = map->findChild<GeoMapCamera*>(QStringLiteral("geoMapCamera"));
    QVERIFY2(camera, "GeoMapCamera not found");
    const QGeoCoordinate center(47.397742, 8.545594);
    map->setProperty("center", QVariant::fromValue(center));
    map->setProperty("zoomLevel", 15.0);
    QTRY_VERIFY_WITH_TIMEOUT(camera->center().distanceTo(center) < 1.0, kSettleTimeoutMs);

    const std::pair<const char*, QPointF> widgets[] = {
        {"geoMapModeButton", {0.5, 0.5}},
        {"planView_rightPanelToggle", {0.5, 0.5}},
        {"planView_rightPanel", {0.2, 0.1}},
        {"planView_rightPanel", {0.2, 0.6}},
    };
    for (const auto& [objectName, fraction] : widgets) {
        _verifyWidgetKeepsGestures(camera, QString::fromLatin1(objectName), fraction);
        if (QTest::currentTestFailed()) {
            return;
        }
    }

    const MapReaction freeMap = _mapReactionAt(camera, QPoint(_window->width() * 2 / 5, _window->height() * 2 / 5));
    QVERIFY2(freeMap.panned, "A drag on the free map did not pan it");
    QVERIFY2(freeMap.zoomed, "A scroll on the free map did not zoom it");
}

// A marker that cannot be dragged belongs to the map: a drag which starts on it pans the map, more than once
void FlyViewOccluderUITest::_testMapMarkerHandsDragToMap()
{
    runWithMockLink(
        [] { return MockLink::startPX4MockLink(); },
        [this](QPointer<MockLink>, Vehicle* vehicle) {
            QQuickItem* const mapItem =
                findVisibleItem(_rootItem, QStringLiteral("geoMapViewport"), kItemAppearTimeoutMs);
            QVERIFY2(mapItem, "GeoMap 3D viewport not visible");
            QQuickItem* const geoMap = mapItem->parentItem();
            auto* const camera = geoMap->findChild<GeoMapCamera*>(QStringLiteral("geoMapCamera"));
            QVERIFY2(camera, "GeoMapCamera not found");
            auto* const positionTracker = geoMap->findChild<MapPositionTracker*>();
            QVERIFY2(positionTracker, "MapPositionTracker not found");
            QTRY_VERIFY_WITH_TIMEOUT(positionTracker->firstVehiclePositionReceived(), kItemAppearTimeoutMs);
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->homePosition().isValid(), kItemAppearTimeoutMs);

            // Clear of the vehicle in the middle of the map
            QVariant roiCoordinate;
            const QPointF roiPosition(mapItem->width() * 0.35, mapItem->height() * 0.4);
            QVERIFY(QMetaObject::invokeMethod(geoMap, "surfaceCoordinateAt", Q_RETURN_ARG(QVariant, roiCoordinate),
                                              Q_ARG(QVariant, roiPosition)));
            vehicle->guidedModeROI(roiCoordinate.value<QGeoCoordinate>(), 0.0);

            QQuickItem* const marker =
                findVisibleItem(_rootItem, QStringLiteral("flyViewROIMarker"), kItemAppearTimeoutMs);
            QVERIFY2(marker, "ROI marker not visible");
            for (int drag = 0; drag < 2; ++drag) {
                const QPoint start = marker->mapToScene(QPointF(marker->width() / 2, marker->height() / 2)).toPoint();
                QVERIFY2(_mapReactionAt(camera, start).panned, "A drag on the ROI marker did not pan the map");
            }
        });
}

// The right stick stays clear of the camera panel, and does not move while it is held
void FlyViewOccluderUITest::_testRightVirtualJoystickAvoidsTopRightPanel()
{
    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const QVariant savedVirtualJoystick = virtualJoystick->rawValue();
    const auto restoreSetting = qScopeGuard([&] { virtualJoystick->setRawValue(savedVirtualJoystick); });
    virtualJoystick->setRawValue(true);

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(MockConfiguration::OptionEnableCamera); },
        [this](QPointer<MockLink>, Vehicle*) {
            QQuickItem* const panel =
                findVisibleItem(_rootItem, QStringLiteral("flyViewTopRightColumnLayout"), kItemAppearTimeoutMs);
            QVERIFY2(panel, "Top right column not visible");
            QQuickItem* const leftStick =
                findVisibleItem(_rootItem, QStringLiteral("virtualJoystickLeftStick"), kItemAppearTimeoutMs);
            QVERIFY2(leftStick, "Left stick not visible");
            QQuickItem* const stick =
                findVisibleItem(_rootItem, QStringLiteral("virtualJoystickRightStick"), kItemAppearTimeoutMs);
            QVERIFY2(stick, "Right stick not visible");
            const auto sceneRect = [](QQuickItem* item) {
                return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            };
            const auto panelRect = [panel] { return panel->mapRectToScene(panel->childrenRect()); };
            // Short enough that the camera panel, which appears once the camera has been found, reaches the sticks
            _window->resize(_window->width(), 460);
            QTRY_VERIFY_WITH_TIMEOUT(panelRect().bottom() > sceneRect(stick).top(), kItemAppearTimeoutMs);

            QTRY_VERIFY2_WITH_TIMEOUT(!sceneRect(stick).intersects(panelRect()), "The right stick covers the panel",
                                      kSettleTimeoutMs);
            QVERIFY2(!sceneRect(stick).intersects(sceneRect(leftStick)), "The sticks overlap");

            const QPoint center = sceneRect(stick).center().toPoint();
            QTest::mousePress(_window, Qt::LeftButton, Qt::NoModifier, center);
            QVERIFY(stick->property("touchActive").toBool());
            const qreal heldX = sceneRect(stick).x();
            panel->setVisible(false);
            QTest::mouseMove(_window, center + QPoint(5, 0));
            QCOMPARE(sceneRect(stick).x(), heldX);
            QTest::mouseRelease(_window, Qt::LeftButton, Qt::NoModifier, center + QPoint(5, 0));
            QTRY_VERIFY_WITH_TIMEOUT(sceneRect(stick).x() > heldX, kSettleTimeoutMs);
        });
}

// With several vehicles, the panel shows at least one of them in full, next to the camera controls and above the sticks
void FlyViewOccluderUITest::_testMultiVehiclePanelShowsVehiclesAndCamera()
{
    Fact* const virtualJoystick = SettingsManager::instance()->appSettings()->virtualJoystick();
    const QVariant savedVirtualJoystick = virtualJoystick->rawValue();
    const auto restoreSetting = qScopeGuard([&] { virtualJoystick->setRawValue(savedVirtualJoystick); });
    virtualJoystick->setRawValue(true);
    // Large, as on a tablet
    Fact* const uiScale = SettingsManager::instance()->appSettings()->uiScalePercent();
    const QVariant savedUiScale = uiScale->rawValue();
    const auto restoreUiScale = qScopeGuard([&] { uiScale->setRawValue(savedUiScale); });
    uiScale->setRawValue(150);

    runWithMockLink(
        [] { return MockLink::startPX4MockLink(MockConfiguration::OptionEnableCamera); },
        [this](QPointer<MockLink>, Vehicle*) {
            // The size of an 11 inch tablet
            _window->resize(1340, 800);
            ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                             QRegularExpression(QStringLiteral("Connected to Vehicle")));
            const QPointer<MockLink> secondLink = MockLink::startPX4MockLink(MockConfiguration::OptionEnableCamera);
            QVERIFY(secondLink);
            const auto disconnectSecondLink = qScopeGuard([&] {
                secondLink->disconnect();
                QTRY_COMPARE_WITH_TIMEOUT(MultiVehicleManager::instance()->vehicles()->count(), 1,
                                          kItemAppearTimeoutMs);
            });

            const auto sceneRect = [](QQuickItem* item) {
                return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            };
            QQuickItem* const list =
                findVisibleItem(_rootItem, QStringLiteral("multiVehicleList"), kItemAppearTimeoutMs);
            QVERIFY2(list, "Vehicle list not visible");
            QTRY_VERIFY_WITH_TIMEOUT(list->property("cardHeight").toReal() > 0, kSettleTimeoutMs);
            QTRY_VERIFY2_WITH_TIMEOUT(list->height() >= list->property("cardHeight").toReal(),
                                      qPrintable(QStringLiteral("The list is %1 high, a vehicle %2")
                                                     .arg(list->height())
                                                     .arg(list->property("cardHeight").toReal())),
                                      kSettleTimeoutMs);

            QQuickItem* const panel =
                findVisibleItem(_rootItem, QStringLiteral("flyViewTopRightPanel"), kItemAppearTimeoutMs);
            QVERIFY2(panel, "Multi vehicle panel not visible");
            QQuickItem* const camera =
                findVisibleItem(_rootItem, QStringLiteral("flyViewTopRightColumnLayout"), kItemAppearTimeoutMs);
            QVERIFY2(camera, "Camera controls not visible");
            QTRY_VERIFY2_WITH_TIMEOUT(camera->width() > 0, "Camera controls not visible", kItemAppearTimeoutMs);
            QTRY_VERIFY2_WITH_TIMEOUT(!sceneRect(panel).intersects(sceneRect(camera)),
                                      "The panel covers the camera controls", kSettleTimeoutMs);
            QQuickItem* const stick =
                findVisibleItem(_rootItem, QStringLiteral("virtualJoystickRightStick"), kItemAppearTimeoutMs);
            QVERIFY2(stick, "Right stick not visible");
            QTRY_VERIFY2_WITH_TIMEOUT(!sceneRect(stick).intersects(sceneRect(panel)), "The panel covers the stick",
                                      kSettleTimeoutMs);
        });
}

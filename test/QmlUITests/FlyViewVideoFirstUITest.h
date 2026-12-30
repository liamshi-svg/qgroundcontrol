#pragma once

#include <QtCore/QTemporaryDir>
#include <QtCore/QVariant>
#include <QtPositioning/QGeoCoordinate>

#include "QmlUITestBase.h"

/// UI tests for the video first layout of the Fly View.
class FlyViewVideoFirstUITest : public QmlUITestBase
{
    Q_OBJECT

private slots:
    void init() override;
    void cleanup() override;
    void _testNothingOverlaps_data();
    void _testNothingOverlaps();
    void _testTakeoffAsksFirst();
    void _testSticksStayBesideAltitudeSlider();
    void _testClickOnVideoHidesControls();
    void _testMenuHasFlightActionsAndViews();
    void _testMenuDoesNotRepeatStartMission();
    void _testMissionLeftAtReturnCanStartOver();
    void _testMissionModeAsksAboutOldProgress();
    void _testAirspaceBannerAndStop();
    void _testAirspaceLookup_data();
    void _testAirspaceLookup();
    void _testCruiseSpeedBar_data();
    void _testCruiseSpeedBar();
    void _testGripperIsBehindMore();
    void _testNearestObstacleInCompass_data();
    void _testNearestObstacleInCompass();
    void _testMapButtonsMakeWayForTerrainProgress();
    void _testPipResizeHandleFacesTheFreeSide_data();
    void _testPipResizeHandleFacesTheFreeSide();
    void _testSticksAreSentDuringModeChange();
    void _testLayoutCanBeSwitched();

private:
    void _showVideoAsMain();
    /// Loads a yellow zone around a position and a red one that begins about 33 m north of it
    void _loadZonesAround(const QTemporaryDir& folder, const QGeoCoordinate& position);
    static void _reportCurrentMissionItem(Vehicle* vehicle, uint16_t sequence);

    QVariant _savedVideoSource;
};

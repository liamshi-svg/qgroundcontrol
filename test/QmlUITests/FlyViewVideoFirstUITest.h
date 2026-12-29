#pragma once

#include <QtCore/QVariant>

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
    void _testClickOnVideoHidesControls();
    void _testMenuHasFlightActionsAndViews();
    void _testMenuDoesNotRepeatStartMission();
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

    QVariant _savedVideoSource;
};

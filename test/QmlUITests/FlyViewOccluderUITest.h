#pragma once

#include <QtCore/QPoint>

#include "QmlUITestBase.h"

class GeoMapCamera;

/// UI test for Fly View map following around the widgets covering the map (occluders).
class FlyViewOccluderUITest : public QmlUITestBase
{
    Q_OBJECT

private slots:
    void _testVehicleUnderWidgetRecenters();
    void _testVirtualJoystickDragMovesStickNotMap_data();
    void _testVirtualJoystickDragMovesStickNotMap();
    void _testCollapsedPipOccludesRestoreButtonOnly();
    void _testFlyViewWidgetsKeepGesturesOffMap();
    void _testToolBarKeepsTapsOffMap();
    void _testFlightModeMenuKeepsTapsOffMap();
    void _testInstrumentPanelChoices();
    void _testPlanViewPanelsKeepGesturesOffMap();
    void _testMapMarkerHandsDragToMap();
    void _testRightVirtualJoystickAvoidsTopRightPanel();
    void _testMultiVehiclePanelShowsVehiclesAndCamera();

private:
    /// Drags and scrolls at \a start in the window, and reports whether the map moved. Restores the map.
    struct MapReaction
    {
        bool panned;
        bool zoomed;
    };

    MapReaction _mapReactionAt(GeoMapCamera* camera, const QPoint& start);
    void _verifyWidgetKeepsGestures(GeoMapCamera* camera, const QString& objectName, const QPointF& fraction);
};

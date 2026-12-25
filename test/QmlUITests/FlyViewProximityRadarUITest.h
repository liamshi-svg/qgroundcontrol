#pragma once

#include "QmlUITestBase.h"

/// UI smoke test for the FlyView obstacle radar. Connects a MockLink vehicle with the
/// simulated proximity sensor ring enabled and verifies the radar becomes visible,
/// plus the negative case without proximity telemetry.
class FlyViewProximityRadarUITest : public QmlUITestBase
{
    Q_OBJECT

private slots:
    void _testRadarVisibleWithProximity();
    void _testRadarHiddenWithoutProximity();
    void _testTellsAvoidanceEvents();
};

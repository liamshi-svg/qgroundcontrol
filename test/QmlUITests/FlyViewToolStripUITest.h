#pragma once

#include "QmlUITestBase.h"

/// UI tests for the Fly View tool strip and toolbar.
class FlyViewToolStripUITest : public QmlUITestBase
{
    Q_OBJECT

private slots:
    void _testGripperSettingOnlyHidesGripper();
    void _testDeviceBatteryStaysAtRightEnd();
};

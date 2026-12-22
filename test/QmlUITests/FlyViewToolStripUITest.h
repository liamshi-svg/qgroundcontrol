#pragma once

#include "QmlUITestBase.h"

/// UI tests for the Fly View tool strip.
class FlyViewToolStripUITest : public QmlUITestBase
{
    Q_OBJECT

private slots:
    void _testGripperSettingOnlyHidesGripper();
};

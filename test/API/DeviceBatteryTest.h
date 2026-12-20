#pragma once

#include "UnitTest.h"

class DeviceBatteryTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _testNoBatteryMeansUnavailable();
    void _testSingleBattery();
    void _testPeripheralsAndMainsAreSkipped();
    void _testSeveralBatteriesAreAveraged();
    void _testUnreadableCapacityIsSkipped();
    void _testPluggedInWithoutChargingStillCounts();
    void _testSystemReadDoesNotCrash();
};

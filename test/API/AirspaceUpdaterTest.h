#pragma once

#include "UnitTest.h"

class AirspaceUpdaterTest : public UnitTest
{
    Q_OBJECT

private slots:
    void init() override;
    void cleanup() override;

    void _testBundledDataLoads();
    void _testDownloadsNewData();
    void _testUpToDateDownloadsNothing();
    void _testFailureKeepsData_data();
    void _testFailureKeepsData();
    void _testPausedInFlight();
};

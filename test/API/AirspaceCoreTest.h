#pragma once

#include "UnitTest.h"

class AirspaceCoreTest : public UnitTest
{
    Q_OBJECT

private slots:
    void init() override;
    void cleanup() override;

    void _testNoDataMeansUnavailable();
    void _testSharedFolderAndExtraDirectory();
    void _testNewestDataIsUsed();
    void _testReloadPicksUpNewData();
    void _testMapShapesByKey();
    void _testLookup();
    void _testZoneAnnouncements();
    void _testZoneAnnouncementsAtBoundary();
    void _testApproach();
    void _testStopBeforeRedZone();
    void _testYellowReasons();
    void _testBuildCollection();
    void _testFingerprintRoundTrip();
    void _testStatisticsAnswer();
    void _testFreshness();
    void _testCopyAcceptsBothFileNames_data();
    void _testCopyAcceptsBothFileNames();
    void _testMissingFileIsReported();
    void _testBadDataIsRejectedAndEarlierDataStays();
};

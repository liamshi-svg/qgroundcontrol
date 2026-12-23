#pragma once

#include "UnitTest.h"

class VideoAlertJudgeTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _testCodeAndDelay_data();
    void _testCodeAndDelay();
    void _testWatchdogHasWaitedAlready();
    void _testHaltedStreamAlertsAtOnce();
    void _testQuickReturnIsNoAlert();
    void _testReconnectingKeepsTheTime();
    void _testRecoveryTakesSteadyPicture();
    void _testCauseChange();
    void _testUnrecognizedPacketsWithGaps();
    void _testUnrecognizedPacketsThatEnd();
    void _testExclusions_data();
    void _testExclusions();
    void _testBackgroundDropsDecoderAlertsOnly();
    void _testRepeatedInterruptionsAreOneEvent();
    void _testSourceChangeEndsEvent();
    void _testContextHoldsNoAddress();
};

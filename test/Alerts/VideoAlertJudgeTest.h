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
    void _testBriefReturnIsNoRecovery_data();
    void _testBriefReturnIsNoRecovery();
    void _testInterruptionsDoNotAddUp();
    void _testClockSetDuringTheSilence();
    void _testLateReportKeepsTheBeginning();
    void _testDecoderGetsTimeWhenShownAgain();
    void _testDecoderFailingAnewAlertsAtOnce();
    void _testDataAndPicturesDoNotAddUp();
    void _testCauseChange();
    void _testUnrecognizedPacketsWithGaps();
    void _testUnrecognizedPacketsThatEnd();
    void _testUnrecognizedPacketsAfterVideo();
    void _testExclusions_data();
    void _testExclusions();
    void _testBackgroundDropsDecoderAlertsOnly();
    void _testRepeatedInterruptionsAreOneEvent();
    void _testSourceChangeEndsEvent();
    void _testNewSourceKeepsOldEventClosed();
    void _testContextHoldsNoAddress();
};

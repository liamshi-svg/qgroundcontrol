#pragma once

#include "GstVideoReceiverTestBase.h"

/// How GstVideoReceiver gives up on, or reconnects to, a stream that fails or stops.
class GstVideoReceiverReconnectTest : public GstVideoReceiverTestBase
{
    Q_OBJECT

private slots:
    void _testPermanentFailureStops();
    void _testLateStreamError_data();
    void _testLateStreamError();
    void _testReconnectBacksOffAfterFailedStart();
    void _testTakenPortIsAnAlertOnceGivenUp_data();
    void _testTakenPortIsAnAlertOnceGivenUp();
    void _testUnresponsiveRtspServer_data();
    void _testUnresponsiveRtspServer();
    void _testRtspUnauthorizedStops();
    void _testRtspWithoutVideoStreamReconnects();
    void _testFailureMessageNamesCause_data();
    void _testFailureMessageNamesCause();
    void _testListenerFailsForMoreThanItsPort();
    void _testUnreachableServerIsTold_data();
    void _testUnreachableServerIsTold();
    void _testSilentServerIsTold();
    void _testListeningTellsSilenceFromUnrecognizedPackets();
    void _testUnrecognizedPacketsAfterVideoAreTold();
    void _testStoppedDataIsToldUntilItReturns();
    void _testStoppedInputIsAnAlertUntilItReturns();
    void _testEndedStreamIsTold();
    void _testFailureIsToldAheadOfItsEffects_data();
    void _testFailureIsToldAheadOfItsEffects();
    void _testStoppingAStreamThatGaveUpClearsItsFailure();
    void _testStuckWorkerIsReported();
    void _testStuckWorkerKeepsMovingPicture();
    void _testBusyWorkerIsNotReported();
};

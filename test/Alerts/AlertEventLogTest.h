#pragma once

#include "UnitTest.h"

class AlertEventLogTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _testBuildDateIsKnown();
    void _testIds();
    void _testOpenEventJson();
    void _testRecoveredEventJson();
    void _testDetailChangeKeepsEvent();
    void _testCauseChangeStartsNewEvent();
    void _testReopen_data();
    void _testReopen();
    void _testRepeatedInterruptionsAreOneEvent();
    void _testEndReasonDecidesReopening_data();
    void _testEndReasonDecidesReopening();
    void _testSubjectsAndCategoriesAreSeparate();
    void _testInstantEventsNeverMerge();
    void _testClockJump_data();
    void _testClockJump();
    void _testUntrustedSystemTimeIsNull();
    void _testEndAll();
    void _testMalformedCode_data();
    void _testMalformedCode();
};

#pragma once

#include "UnitTest.h"

class AccessControllerTest : public UnitTest
{
    Q_OBJECT

private slots:
    void init() override;
    void cleanup() override;

    void _testDefaultOperatorAccess();
    void _testOnlyAdministratorChangesAccess();
    void _testAccessIsSavedAndReset();
    void _testDefaultPinMustBeChanged();
    void _testPinIsNotStored();
    void _testRememberAdministrator();
    void _testAirspaceOptions();
    void _testLockoutSurvivesRestart();
    void _testClearSettingsKeepsAccess();
    void _testInterfaceIds();
};

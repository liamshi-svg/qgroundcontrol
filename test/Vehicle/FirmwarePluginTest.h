#pragma once

#include "UnitTest.h"

class FirmwarePluginTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _stableFirmwareNotifiedOncePerVersion_data();
    void _stableFirmwareNotifiedOncePerVersion();
    void _latestStableVersion_data();
    void _latestStableVersion();
    void _arduSubHasNoRtlFlightMode();
    void _apmSplineWaypointOnlyForMultiRotor_data();
    void _apmSplineWaypointOnlyForMultiRotor();
};

#pragma once

#include "BaseClasses/VehicleTest.h"

/// Verifies a repeated warning is spoken once while disarmed, less often in flight unless critical, and always
/// shown, and that only lasting flight modes are spoken.
class VehicleSpokenMessageTest : public VehicleTest
{
    Q_OBJECT

public:
    explicit VehicleSpokenMessageTest(QObject* parent = nullptr)
        : VehicleTest(parent)
    {}

private slots:
    void _repeatSpokenOnceWhileDisarmed();
    void _repeatStillShownWhileDisarmed();
    void _measuredValuesAreOneMessage();
    void _passingFlightModeIsSilent();
};

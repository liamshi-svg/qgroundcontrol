#pragma once

#include "BaseClasses/VehicleTest.h"

/// Verifies a repeated warning is spoken once while disarmed, every time while armed, and always shown.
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
};

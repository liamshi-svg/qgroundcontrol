#pragma once

#include "BaseClasses/VehicleTest.h"

/// Verifies that PX4's guided actions change the flight mode without blocking, and that they give way to what the pilot
/// asks for next.
class PX4ModeSwitchTest : public VehicleTest
{
    Q_OBJECT

public:
    explicit PX4ModeSwitchTest(QObject* parent = nullptr)
        : VehicleTest(parent)
    {}

private slots:
    void _startMissionDoesNotBlock();
    void _startMissionReportsRejectedMode();
    void _newerRequestEndsRetries_data();
    void _newerRequestEndsRetries();

private:
    int _setModeCount() const;
};

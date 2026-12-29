#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>

class Vehicle;

/// Switches a vehicle to a flight mode, with retries, and then arms it if asked to. It waits for the vehicle without
/// blocking the main thread: the virtual joystick's messages must not pause, or PX4 takes the sticks for lost.
///
/// A vehicle has at most one switch in progress. Anything the pilot asks for in the meantime ends it, so that a retry
/// never overrides a newer request.
class PX4ModeSwitch : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        bool arm = false;         ///< Arm once the vehicle is in the flight mode
        QString modeFailedText;   ///< Shown if the vehicle does not change to the flight mode, unless empty
        QString armFailedText;    ///< Shown if the vehicle does not arm, unless empty
    };

    static void start(Vehicle* vehicle, const QString& flightMode);
    static void start(Vehicle* vehicle, const QString& flightMode, const Options& options);

    /// Ends the vehicle's switch in progress, if any, without a message
    static void cancel(Vehicle* vehicle);

private:
    PX4ModeSwitch(Vehicle* vehicle, const QString& flightMode, const Options& options);

    void _requestMode();
    void _flightModeChanged();
    void _flightModeRequested();
    void _modeReached();
    void _timedOut();
    void _finish(const QString& message = {});

    static constexpr int MAX_REQUESTS = 3;
    static constexpr int MODE_TIMEOUT_MSECS = 1300;
    static constexpr int ARM_TIMEOUT_MSECS = 1500;

    Vehicle* const _vehicle;
    const QString _flightMode;
    const QString _previousFlightMode;
    const Options _options;
    QTimer _timer;
    int _requestCount = 0;
    bool _requesting = false;
    bool _arming = false;
    bool _finished = false;
};

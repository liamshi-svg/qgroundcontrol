#include "PX4ModeSwitch.h"

#include <QtCore/QList>
#include <QtCore/QScopedValueRollback>

#include "AppMessages.h"
#include "Vehicle.h"

void PX4ModeSwitch::start(Vehicle* vehicle, const QString& flightMode)
{
    start(vehicle, flightMode, Options{});
}

void PX4ModeSwitch::start(Vehicle* vehicle, const QString& flightMode, const Options& options)
{
    cancel(vehicle);
    auto* const modeSwitch = new PX4ModeSwitch(vehicle, flightMode, options);
    if (vehicle->flightMode() == flightMode) {
        modeSwitch->_modeReached();
    } else {
        modeSwitch->_requestMode();
    }
}

void PX4ModeSwitch::cancel(Vehicle* vehicle)
{
    const QList<PX4ModeSwitch*> modeSwitches =
        vehicle->findChildren<PX4ModeSwitch*>(QString(), Qt::FindDirectChildrenOnly);
    for (PX4ModeSwitch* const modeSwitch : modeSwitches) {
        modeSwitch->_finish();
    }
}

PX4ModeSwitch::PX4ModeSwitch(Vehicle* vehicle, const QString& flightMode, const Options& options)
    : QObject(vehicle)
    , _vehicle(vehicle)
    , _flightMode(flightMode)
    , _previousFlightMode(vehicle->flightMode())
    , _options(options)
{
    _timer.setSingleShot(true);
    (void) connect(&_timer, &QTimer::timeout, this, &PX4ModeSwitch::_timedOut);
    (void) connect(_vehicle, &Vehicle::flightModeChanged, this, &PX4ModeSwitch::_flightModeChanged);
    (void) connect(_vehicle, &Vehicle::flightModeRequested, this, &PX4ModeSwitch::_flightModeRequested);
    (void) connect(_vehicle, &Vehicle::armedChanged, this, [this](bool armed) {
        if (_arming && armed) {
            _finish();
        }
    });
}

void PX4ModeSwitch::_requestMode()
{
    _requestCount++;
    _timer.start(MODE_TIMEOUT_MSECS);
    const QScopedValueRollback<bool> requesting(_requesting, true);
    _vehicle->setFlightMode(_flightMode);
}

void PX4ModeSwitch::_flightModeChanged()
{
    if (_finished || _arming) {
        return;
    }

    const QString flightMode = _vehicle->flightMode();
    if (flightMode == _flightMode) {
        _modeReached();
    } else if (flightMode != _previousFlightMode) {
        // The pilot or a failsafe chose another mode, which a retry would override
        _finish(_options.modeFailedText);
    }
}

void PX4ModeSwitch::_flightModeRequested()
{
    if (!_requesting) {
        _finish();
    }
}

void PX4ModeSwitch::_modeReached()
{
    if (!_options.arm || _vehicle->armed()) {
        _finish();
        return;
    }

    _arming = true;
    _timer.start(ARM_TIMEOUT_MSECS);
    // Arming is not retried: a delayed retry could arm the vehicle against the pilot's intent
    _vehicle->setArmed(true, false /* showError */);
}

void PX4ModeSwitch::_timedOut()
{
    if (_arming) {
        _finish(_options.armFailedText);
    } else if (_requestCount < MAX_REQUESTS) {
        _requestMode();
    } else {
        _finish(_options.modeFailedText);
    }
}

void PX4ModeSwitch::_finish(const QString& message)
{
    if (_finished) {
        return;
    }
    _finished = true;
    _timer.stop();
    deleteLater();
    if (!message.isEmpty()) {
        QGC::showAppMessage(message);
    }
}

#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtQmlIntegration/QtQmlIntegration>

/// Charge level of the battery of the computer or tablet that runs the app (not of the vehicle).
class DeviceBattery : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    Q_PROPERTY(bool charging READ charging NOTIFY changed)

public:
    struct State
    {
        bool available = false;
        int percent = 0;
        bool charging = false;  // the power cable is connected

        bool operator==(const State& other) const = default;
    };

    explicit DeviceBattery(QObject* parent = nullptr);

    bool available() const { return _state.available; }

    int percent() const { return _state.percent; }

    bool charging() const { return _state.charging; }

    Q_INVOKABLE void refresh();

    /// Reads a Linux power_supply folder (normally /sys/class/power_supply). Peripherals such as a wireless
    /// mouse, which also appear there, are skipped. Several batteries are averaged.
    static State readPowerSupply(const QString& root);

    /// Reads the battery of this machine; unavailable when there is none or the platform cannot tell.
    static State readSystem();

signals:
    void changed();

private:
    State _state;
    QTimer _timer;
};

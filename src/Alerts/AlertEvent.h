#pragma once

#include <optional>

#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QString>

/// One alert from the moment its condition began until it ended. Updates to the same alert keep its id.
struct AlertEvent
{
    enum class State
    {
        Open,
        Closed,
    };

    enum class Severity
    {
        Info,
        Warning,
        Critical,
    };

    enum class EndReason
    {
        Recovered,
        Superseded,  ///< Another cause took over
        Excluded,    ///< The condition no longer counts as a fault, such as video the user stopped
        VehicleRemoved,
        AppClosed,
        Instant,  ///< Something that has no duration to wait for, such as a denied arming request
    };

    static constexpr int SCHEMA = 1;

    /// The event in its stored form. Unknown times and values that don't exist while the event is open are null.
    [[nodiscard]] QJsonObject toJson() const;

    QString id;
    QString code;
    State state = State::Open;
    std::optional<EndReason> endReason;
    Severity severity = Severity::Warning;
    QDateTime startUtc;  ///< Invalid when the system clock could not be trusted, like the other UTC times
    QDateTime raisedUtc;
    QDateTime endUtc;
    qint64 startMonoMs = 0;  ///< Since program start
    std::optional<qint64> durationMs;
    bool clockJumped = false;
    int count = 1;
    QJsonObject ctx;
};

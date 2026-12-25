#pragma once

#include <chrono>
#include <functional>
#include <utility>

#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>

#include "AlertEvent.h"
#include "MonotonicClock.h"

/// The alert events of this program run. It decides what is one event: which alerts share an id, reopen an earlier
/// event or end another one. When a condition becomes an alert is up to the caller.
///
/// Create it at program start, which is what start_mono_ms counts from. Not thread-safe.
class AlertEventLog
{
public:
    struct Clock
    {
        std::function<qint64()> monotonicMs = MonotonicClock::nowMs;
        std::function<QDateTime()> utc = [] { return QDateTime::currentDateTimeUtc(); };
        /// Earlier system times are wrong, and are recorded as unknown
        QDateTime earliestUtc = buildDate();
    };

    /// One instant on both clocks
    struct Moment
    {
        qint64 monoMs = 0;  ///< Since program start
        QDateTime utc;      ///< Invalid when the system clock can't be trusted
    };

    struct Alert
    {
        QString subject;  ///< Which stream or vehicle it is about. Only tells alerts apart; never written to the event
        QString code;     ///< Such as "VID-121": category, cause (tens digit) and detail (last digit)
        AlertEvent::Severity severity = AlertEvent::Severity::Warning;
        QJsonObject ctx{};
        Moment began;  ///< When the condition began, which is before it became an alert
    };

    static constexpr std::chrono::milliseconds REOPEN_WINDOW{10000};
    static constexpr std::chrono::milliseconds CLOCK_JUMP_TOLERANCE{2000};

    AlertEventLog();
    explicit AlertEventLog(Clock clock);

    /// Date of the source this program was built from
    [[nodiscard]] static QDateTime buildDate();

    [[nodiscard]] Moment now() const;

    /// A time of the monotonic clock, as Moment::monoMs counts it
    [[nodiscard]] qint64 sinceStart(qint64 monotonicMs) const { return monotonicMs - _baseMs; }

    /// Records that @a alert is being shown, and returns its event id; empty when its code is malformed.
    QString raise(const Alert& alert);

    /// Records something that is over as soon as it is reported. It always gets an event of its own.
    QString recordInstant(const Alert& alert);

    /// Ends the open event of @a subject in @a category (such as "VID"); false when there is none.
    bool end(const QString& subject, const QString& category, AlertEvent::EndReason reason, const Moment& ended);

    void endAll(AlertEvent::EndReason reason);

    /// The open event of @a subject in @a category, or null. Valid until the next change to the log.
    [[nodiscard]] const AlertEvent* openEvent(const QString& subject, const QString& category) const;

    /// Every event so far, in the order of their ids
    [[nodiscard]] const QList<AlertEvent>& events() const { return _events; }

private:
    using Key = std::pair<QString, QString>;  // Subject and category

    AlertEvent& _append(const Alert& alert, const Moment& raised);
    static void _close(AlertEvent& event, AlertEvent::EndReason reason, const Moment& ended);
    static void _noteClockJump(AlertEvent& event, const Moment& moment);
    static bool _canReopen(const AlertEvent& event, const Moment& began);
    static bool _isValidCode(const QString& code);

    Clock _clock;
    qint64 _baseMs = 0;
    QString _session;
    QList<AlertEvent> _events;
    QHash<Key, qsizetype> _latest;  // Index of the newest event that can be open or reopened
};

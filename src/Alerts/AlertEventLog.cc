#include "AlertEventLog.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include <QtCore/QRandomGenerator>
#include <QtCore/QRegularExpression>

#include "QGCLoggingCategory.h"
#include "qgc_version.h"

QGC_LOGGING_CATEGORY(AlertEventLogLog, "Alerts.AlertEventLog")

namespace {

constexpr int ALERT_CATEGORY_LENGTH = 3;  // "VID"
constexpr int ALERT_CAUSE_LENGTH = 6;     // "VID-12"

QString newAlertSession()
{
    // Crockford Base32: no I, L, O or U, so an id can be read out loud
    static constexpr QLatin1StringView ALPHABET("0123456789ABCDEFGHJKMNPQRSTVWXYZ");
    static constexpr int SESSION_LENGTH = 6;

    QString session;
    for (int i = 0; i < SESSION_LENGTH; i++) {
        session += ALPHABET.at(QRandomGenerator::global()->bounded(static_cast<int>(ALPHABET.size())));
    }
    return session;
}

}  // namespace

AlertEventLog::AlertEventLog()
    : AlertEventLog(Clock{})
{}

AlertEventLog::AlertEventLog(Clock clock)
    : _clock(std::move(clock))
    , _baseMs(_clock.monotonicMs())
    , _session(newAlertSession())
{}

QDateTime AlertEventLog::buildDate()
{
    return QDateTime::fromString(QStringLiteral(QGC_APP_DATE), Qt::ISODate);
}

AlertEventLog::Moment AlertEventLog::now() const
{
    Moment moment{.monoMs = _clock.monotonicMs() - _baseMs, .utc = _clock.utc()};
    if (_clock.earliestUtc.isValid() && (moment.utc < _clock.earliestUtc)) {
        moment.utc = QDateTime();
    }
    return moment;
}

QString AlertEventLog::raise(const Alert& alert)
{
    if (!_isValidCode(alert.code)) {
        qCCritical(AlertEventLogLog) << "Malformed alert code:" << alert.code;
        return {};
    }

    const Moment raised = now();
    const Key key(alert.subject, alert.code.left(ALERT_CATEGORY_LENGTH));
    const auto latest = _latest.constFind(key);
    if (latest != _latest.cend()) {
        AlertEvent& event = _events[*latest];
        const bool isOpen = event.state == AlertEvent::State::Open;
        const bool sameCause = event.code.left(ALERT_CAUSE_LENGTH) == alert.code.left(ALERT_CAUSE_LENGTH);
        const bool reopens = !isOpen && sameCause && _canReopen(event, alert.began);
        if (reopens) {
            event.state = AlertEvent::State::Open;
            event.endReason.reset();
            event.endUtc = QDateTime();
            event.durationMs.reset();
            event.count++;
        }
        if (reopens || (isOpen && sameCause)) {
            event.code = alert.code;
            event.severity = alert.severity;
            event.ctx = alert.ctx;
            _noteClockJump(event, raised);
            return event.id;
        }
        if (isOpen) {
            _close(event, AlertEvent::EndReason::Superseded, raised);
        }
    }

    const QString id = _append(alert, raised).id;
    _latest.insert(key, _events.size() - 1);
    return id;
}

QString AlertEventLog::recordInstant(const Alert& alert)
{
    if (!_isValidCode(alert.code)) {
        qCCritical(AlertEventLogLog) << "Malformed alert code:" << alert.code;
        return {};
    }

    const Moment raised = now();
    AlertEvent& event = _append(alert, raised);
    _close(event, AlertEvent::EndReason::Instant, raised);
    return event.id;
}

bool AlertEventLog::end(const QString& subject, const QString& category, AlertEvent::EndReason reason,
                        const Moment& ended)
{
    const auto latest = _latest.constFind(Key(subject, category));
    if ((latest == _latest.cend()) || (_events.at(*latest).state != AlertEvent::State::Open)) {
        return false;
    }
    _close(_events[*latest], reason, ended);
    return true;
}

void AlertEventLog::endAll(AlertEvent::EndReason reason)
{
    const Moment ended = now();
    for (AlertEvent& event : _events) {
        if (event.state == AlertEvent::State::Open) {
            _close(event, reason, ended);
        }
    }
}

const AlertEvent* AlertEventLog::openEvent(const QString& subject, const QString& category) const
{
    const auto latest = _latest.constFind(Key(subject, category));
    if ((latest == _latest.cend()) || (_events.at(*latest).state != AlertEvent::State::Open)) {
        return nullptr;
    }
    return &_events.at(*latest);
}

AlertEvent& AlertEventLog::_append(const Alert& alert, const Moment& raised)
{
    AlertEvent event;
    event.id = QStringLiteral("E-%1-%2").arg(_session).arg(_events.size() + 1, 4, 10, QLatin1Char('0'));
    event.code = alert.code;
    event.severity = alert.severity;
    event.startUtc = alert.began.utc;
    event.raisedUtc = raised.utc;
    event.startMonoMs = alert.began.monoMs;
    event.ctx = alert.ctx;
    _noteClockJump(event, raised);
    _events.append(event);
    return _events.last();
}

void AlertEventLog::_close(AlertEvent& event, AlertEvent::EndReason reason, const Moment& ended)
{
    event.state = AlertEvent::State::Closed;
    event.endReason = reason;
    event.endUtc = ended.utc;
    event.durationMs = std::max<qint64>(ended.monoMs - event.startMonoMs, 0);
    _noteClockJump(event, ended);
}

void AlertEventLog::_noteClockJump(AlertEvent& event, const Moment& moment)
{
    if (!event.startUtc.isValid() || !moment.utc.isValid()) {
        return;
    }
    const qint64 utcMs = event.startUtc.msecsTo(moment.utc);
    const qint64 monoMs = moment.monoMs - event.startMonoMs;
    if (std::abs(utcMs - monoMs) > CLOCK_JUMP_TOLERANCE.count()) {
        event.clockJumped = true;
    }
}

bool AlertEventLog::_canReopen(const AlertEvent& event, const Moment& began)
{
    // Only a recovery can turn out to have been temporary. Whatever else ended the event was a real end.
    if ((event.endReason != AlertEvent::EndReason::Recovered) || !event.durationMs) {
        return false;
    }
    const qint64 endMonoMs = event.startMonoMs + *event.durationMs;
    const qint64 gapMs = began.monoMs - endMonoMs;
    return (gapMs >= 0) && (gapMs <= REOPEN_WINDOW.count());
}

bool AlertEventLog::_isValidCode(const QString& code)
{
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(QStringLiteral("[A-Z]{3}-[0-9]{3}")));
    return pattern.match(code).hasMatch();
}

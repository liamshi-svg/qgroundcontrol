#include "AlertEvent.h"

namespace {

QString alertStateKey(AlertEvent::State state)
{
    return (state == AlertEvent::State::Open) ? QStringLiteral("open") : QStringLiteral("closed");
}

QString alertSeverityKey(AlertEvent::Severity severity)
{
    switch (severity) {
        case AlertEvent::Severity::Info:
            return QStringLiteral("info");
        case AlertEvent::Severity::Warning:
            return QStringLiteral("warning");
        case AlertEvent::Severity::Critical:
            return QStringLiteral("critical");
    }
    return {};
}

QString alertEndReasonKey(AlertEvent::EndReason reason)
{
    switch (reason) {
        case AlertEvent::EndReason::Recovered:
            return QStringLiteral("recovered");
        case AlertEvent::EndReason::Superseded:
            return QStringLiteral("superseded");
        case AlertEvent::EndReason::Excluded:
            return QStringLiteral("excluded");
        case AlertEvent::EndReason::VehicleRemoved:
            return QStringLiteral("vehicle_removed");
        case AlertEvent::EndReason::AppClosed:
            return QStringLiteral("app_closed");
        case AlertEvent::EndReason::Instant:
            return QStringLiteral("instant");
    }
    return {};
}

QJsonValue alertUtcValue(const QDateTime& utc)
{
    return utc.isValid() ? QJsonValue(utc.toUTC().toString(Qt::ISODateWithMs)) : QJsonValue(QJsonValue::Null);
}

}  // namespace

QJsonObject AlertEvent::toJson() const
{
    return {
        {QStringLiteral("schema"), SCHEMA},
        {QStringLiteral("id"), id},
        {QStringLiteral("code"), code},
        {QStringLiteral("state"), alertStateKey(state)},
        {QStringLiteral("end_reason"),
         endReason ? QJsonValue(alertEndReasonKey(*endReason)) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("severity"), alertSeverityKey(severity)},
        {QStringLiteral("start_utc"), alertUtcValue(startUtc)},
        {QStringLiteral("raised_utc"), alertUtcValue(raisedUtc)},
        {QStringLiteral("end_utc"), alertUtcValue(endUtc)},
        {QStringLiteral("start_mono_ms"), startMonoMs},
        {QStringLiteral("duration_ms"), durationMs ? QJsonValue(*durationMs) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("clock_jumped"), clockJumped},
        {QStringLiteral("count"), count},
        {QStringLiteral("ctx"), ctx},
    };
}

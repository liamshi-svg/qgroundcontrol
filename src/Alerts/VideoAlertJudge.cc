#include "VideoAlertJudge.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace {

using VideoAlertCause = VideoStreamFailure::Cause;

const QString VIDEO_ALERT_CATEGORY = QStringLiteral("VID");
constexpr int VIDEO_ALERT_CAUSE_LENGTH = 6;  // "VID-12"
constexpr qint64 VIDEO_ALERT_HISTORY_MS = 120000;

QString videoAlertCode(VideoAlertCause cause)
{
    switch (cause) {
        case VideoAlertCause::None:
            break;
        case VideoAlertCause::ConnectFailed:
            return QStringLiteral("VID-110");
        case VideoAlertCause::HostUnreachable:
            return QStringLiteral("VID-111");
        case VideoAlertCause::Unauthorized:
            return QStringLiteral("VID-112");
        case VideoAlertCause::NotFound:
            return QStringLiteral("VID-113");
        case VideoAlertCause::PortUnavailable:
            return QStringLiteral("VID-114");
        case VideoAlertCause::NoData:
            return QStringLiteral("VID-121");
        case VideoAlertCause::DataStopped:
        case VideoAlertCause::StreamEnded:
            return QStringLiteral("VID-122");
        case VideoAlertCause::UnrecognizedData:
            return QStringLiteral("VID-133");
        case VideoAlertCause::NoDecoder:
            return QStringLiteral("VID-131");
        case VideoAlertCause::DecoderStalled:
            return QStringLiteral("VID-132");
        case VideoAlertCause::DecodeFailed:
            return QStringLiteral("VID-130");
    }
    return {};
}

bool isSameVideoAlertCause(const QString& code, const QString& other)
{
    return code.left(VIDEO_ALERT_CAUSE_LENGTH) == other.left(VIDEO_ALERT_CAUSE_LENGTH);
}

/// How long the condition has to last. Where the receiver's watchdog told, that time has passed already.
std::chrono::milliseconds videoAlertDelay(const VideoStreamFailure& failure, VideoAlertCause cause)
{
    switch (cause) {
        case VideoAlertCause::None:
        case VideoAlertCause::Unauthorized:
        case VideoAlertCause::NoDecoder:
        case VideoAlertCause::DecoderStalled:
            break;
        case VideoAlertCause::ConnectFailed:
        case VideoAlertCause::HostUnreachable:
        case VideoAlertCause::NotFound:
        case VideoAlertCause::PortUnavailable:
            return VideoAlertJudge::CONNECT_DELAY;
        case VideoAlertCause::NoData:
            return (failure.silentSinceMs > 0) ? std::chrono::milliseconds{0} : VideoAlertJudge::LISTEN_DELAY;
        case VideoAlertCause::UnrecognizedData:
            return (failure.silentSinceMs > 0) ? std::chrono::milliseconds{0} : VideoAlertJudge::LISTEN_DELAY;
        case VideoAlertCause::DataStopped:
            return (failure.silentSinceMs > 0) ? std::chrono::milliseconds{0} : VideoAlertJudge::INTERRUPTION_DELAY;
        case VideoAlertCause::StreamEnded:
            return VideoAlertJudge::INTERRUPTION_DELAY;
        case VideoAlertCause::DecodeFailed:
            return VideoAlertJudge::DECODE_DELAY;
    }
    return std::chrono::milliseconds{0};
}

QString videoAlertTransport(std::optional<VideoStreamUri::Transport> transport)
{
    if (transport) {
        switch (*transport) {
            case VideoStreamUri::Transport::Rtsp:
                return QStringLiteral("rtsp");
            case VideoStreamUri::Transport::RtpUdpH264:
            case VideoStreamUri::Transport::RtpUdpH265:
                return QStringLiteral("rtp_udp");
            case VideoStreamUri::Transport::MpegTsUdp:
                return QStringLiteral("mpegts_udp");
            case VideoStreamUri::Transport::MpegTsTcp:
                return QStringLiteral("mpegts_tcp");
        }
    }
    return QStringLiteral("other");
}

}  // namespace

VideoAlertJudge::VideoAlertJudge(AlertEventLog& log, const QString& subject)
    : _log(log)
    , _subject(subject)
{}

const AlertEvent* VideoAlertJudge::alert() const
{
    return _log.openEvent(_streamKey(), VIDEO_ALERT_CATEGORY);
}

bool VideoAlertJudge::covers(VideoStreamFailure::Cause cause) const
{
    const AlertEvent* const shown = alert();
    const QString code = videoAlertCode(cause);
    return shown &&
           ((shown->code == code) || (code.endsWith(QLatin1Char('0')) && isSameVideoAlertCause(shown->code, code)));
}

void VideoAlertJudge::update(const Observation& observation)
{
    const Moment now = _log.now();
    _remember(now);
    if (!observation.wanted || (observation.source != _source)) {
        _reset(now);
        _source = observation.source;
    }
    if (!observation.wanted) {
        return;
    }

    const bool wasHidden = std::exchange(_hidden, !observation.displayed);
    if ((wasHidden != _hidden) || !_isFine(observation)) {
        _notFineMs = now.monoMs;
    }
    if (wasHidden && observation.displayed && observation.failure.decoding()) {
        _staleFailure = observation.failure;
    } else if (_staleFailure != observation.failure) {
        _staleFailure.reset();
    }

    if ((std::exchange(_state, observation.state) != observation.state) &&
        (observation.state == VideoReceiver::State::Connecting)) {
        _connectingSince = now;
    }

    Cause cause = _steadyCause(observation.failure, now);
    if (!observation.displayed) {
        if (VideoStreamFailure{.cause = cause}.decoding()) {
            cause = Cause::None;
        }
        const QString code = _condition ? _condition->code : QString();
        if (isSameVideoAlertCause(code, QStringLiteral("VID-130")) && (code != QLatin1StringView("VID-133"))) {
            _end(AlertEvent::EndReason::Excluded, now);
            _condition.reset();
        }
    }

    if (cause != Cause::None) {
        _follow(observation, cause, now);
        _raiseWhenDue(observation, cause, now);
    }
    if (_isFine(observation)) {
        _recover(observation);
    }
    // After an alert was raised, which tells of the time before
    _hadPicture = _hadPicture || observation.decoding;
}

QString VideoAlertJudge::_streamKey() const
{
    return _subject + QLatin1Char('\n') + _source;
}

void VideoAlertJudge::_end(AlertEvent::EndReason reason, const Moment& ended)
{
    (void) _log.end(_streamKey(), VIDEO_ALERT_CATEGORY, reason, ended);
}

void VideoAlertJudge::_reset(const Moment& now)
{
    _end(AlertEvent::EndReason::Excluded, now);
    _condition.reset();
    _notFineMs = now.monoMs;
    _connectingSince.reset();
    _unrecognizedAtMs.reset();
    _staleFailure.reset();
    _state = VideoReceiver::State::Stopped;
    _hidden = false;
    _hadPicture = false;
}

void VideoAlertJudge::_follow(const Observation& observation, Cause cause, const Moment& now)
{
    const QString code = videoAlertCode(cause);
    if (!_condition) {
        _condition = Condition{.code = code, .began = _beginningOf(observation, cause, now)};
        return;
    }
    if (isSameVideoAlertCause(_condition->code, code)) {
        // "VID-1x0" knows less than the detail it would replace
        if (!code.endsWith(QLatin1Char('0'))) {
            _condition->code = code;
        }
        return;
    }
    const auto isListening = [](const QString& listeningCode) {
        return (listeningCode == QLatin1StringView("VID-121")) || (listeningCode == QLatin1StringView("VID-133"));
    };
    if (!_condition->raised && isListening(_condition->code) && isListening(code)) {
        // One wait for video, of which it isn't told yet whether packets come
        _condition->code = code;
        return;
    }
    if (_condition->raised) {
        _end(AlertEvent::EndReason::Superseded, now);
    }
    _condition = Condition{.code = code, .began = _beginningOf(observation, cause, now)};
}

void VideoAlertJudge::_raiseWhenDue(const Observation& observation, Cause cause, const Moment& now)
{
    const qint64 lastedMs = now.monoMs - _condition->began.monoMs;
    // Shown again, the decoder gets its time before what it did earlier counts
    const std::chrono::milliseconds delay = _staleFailure ? DECODE_DELAY : videoAlertDelay(observation.failure, cause);
    if (!_condition->raised && !observation.gaveUp && (lastedMs < delay.count())) {
        return;
    }
    _condition->raised = true;
    const AlertEvent* const shown = alert();
    if (shown && (shown->code == _condition->code)) {
        return;
    }
    (void) _log.raise({.subject = _streamKey(),
                       .code = _condition->code,
                       .severity = AlertEvent::Severity::Warning,
                       .ctx = _context(observation),
                       .began = _condition->began});
}

bool VideoAlertJudge::_isFine(const Observation& observation)
{
    const bool failing = observation.failure.cause != Cause::None;
    const bool arriving =
        (observation.state == VideoReceiver::State::Streaming) && (!failing || observation.failure.decoding());
    // A failure is told ahead of the end of decoding
    const bool showing = observation.decoding && !failing;
    return observation.displayed ? showing : arriving;
}

void VideoAlertJudge::_recover(const Observation& observation)
{
    if (_condition && _condition->raised) {
        const std::optional<VideoFrameRun>& frames =
            observation.displayed ? observation.arrival.pictures : observation.arrival.data;
        if (!frames) {
            return;
        }
        // Up to the last frame: the time after it may be the next interruption
        const qint64 beganMs = std::max(_log.sinceStart(frames->beganMs), _notFineMs);
        if ((_log.sinceStart(frames->lastMs) - beganMs) < RECOVERY_TIME.count()) {
            return;
        }
        _end(AlertEvent::EndReason::Recovered, _momentAt(beganMs));
    }
    // What isn't an alert yet is over at once: interruptions don't add up
    _condition.reset();
    _connectingSince.reset();
    _unrecognizedAtMs.reset();
}

VideoAlertJudge::Cause VideoAlertJudge::_steadyCause(const VideoStreamFailure& failure, const Moment& now)
{
    if (failure.cause == Cause::UnrecognizedData) {
        _unrecognizedAtMs = now.monoMs;
    } else if ((failure.cause == Cause::NoData) && _unrecognizedAtMs &&
               ((now.monoMs - *_unrecognizedAtMs) <= PACKET_GAP.count())) {
        return Cause::UnrecognizedData;
    }
    return failure.cause;
}

VideoAlertJudge::Moment VideoAlertJudge::_beginningOf(const Observation& observation, Cause cause,
                                                      const Moment& now) const
{
    const bool stopped = (cause == Cause::DataStopped) || (cause == Cause::DecoderStalled);
    if (stopped && !_staleFailure && (observation.failure.silentSinceMs > 0)) {
        return _momentAt(std::max<qint64>(_log.sinceStart(observation.failure.silentSinceMs), 0));
    }
    const bool waited = (cause == Cause::NoData) || (cause == Cause::UnrecognizedData);
    return (waited && !_condition && _connectingSince) ? *_connectingSince : now;
}

void VideoAlertJudge::_remember(const Moment& now)
{
    while (!_history.isEmpty() && ((now.monoMs - _history.constFirst().monoMs) > VIDEO_ALERT_HISTORY_MS)) {
        _history.removeFirst();
    }
    _history.append(now);
}

VideoAlertJudge::Moment VideoAlertJudge::_momentAt(qint64 monoMs) const
{
    Moment moment{.monoMs = monoMs, .utc = {}};
    const auto later = std::upper_bound(_history.cbegin(), _history.cend(), monoMs,
                                        [](qint64 time, const Moment& remembered) { return time < remembered.monoMs; });
    if (later == _history.cbegin()) {
        return moment;
    }
    // Counting the system time back from now would hide that the clock was set in between
    const Moment& known = *std::prev(later);
    const qint64 sinceMs = moment.monoMs - known.monoMs;
    if (known.utc.isValid() && (sinceMs <= AlertEventLog::CLOCK_JUMP_TOLERANCE.count())) {
        moment.utc = known.utc.addMSecs(sinceMs);
    }
    return moment;
}

QJsonObject VideoAlertJudge::_context(const Observation& observation) const
{
    const int status = observation.failure.rtspStatus;
    return {
        {QStringLiteral("role"), _subject},
        {QStringLiteral("transport"), videoAlertTransport(observation.transport)},
        {QStringLiteral("backend"), QStringLiteral("gstreamer")},
        {QStringLiteral("had_picture"), _hadPicture},
        {QStringLiteral("rtsp_status"),
         ((status >= 100) && (status <= 599)) ? QJsonValue(status) : QJsonValue(QJsonValue::Null)},
    };
}

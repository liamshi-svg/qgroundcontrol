#pragma once

#include <chrono>
#include <optional>

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include "AlertEventLog.h"
#include "VideoReceiver.h"
#include "VideoStreamFailure.h"
#include "VideoStreamUri.h"

/// Decides when a video stream that shows no picture becomes an alert, and when that alert is over. The events go to
/// an AlertEventLog.
///
/// Give update() what the stream does at each change, and about once a second in between: time passes only there.
class VideoAlertJudge
{
public:
    struct Observation
    {
        /// Tells one stream from the next. Never written to an event.
        QString source;
        /// Video is meant to play: a stream is set, and the user or a setting didn't stop it. Also true for a stream
        /// that gave up, which its state alone doesn't tell from a stopped one.
        bool wanted = false;
        /// The picture is on display. While it isn't, nothing is decoded, and that is no fault.
        bool displayed = false;
        bool decoding = false;
        VideoReceiver::State state = VideoReceiver::State::Stopped;
        VideoStreamFailure failure{};
        std::optional<VideoStreamUri::Transport> transport{};
    };

    static constexpr std::chrono::milliseconds CONNECT_DELAY{10000};
    static constexpr std::chrono::milliseconds LISTEN_DELAY{10000};
    static constexpr std::chrono::milliseconds INTERRUPTION_DELAY{3000};
    static constexpr std::chrono::milliseconds DECODE_DELAY{6000};
    static constexpr std::chrono::milliseconds RECOVERY_TIME{2000};
    /// Packets that yield no video may come with gaps, which don't make them silence.
    static constexpr std::chrono::milliseconds PACKET_GAP{3000};

    /// @a subject names the stream's place, such as "primary", and is its events' "role". @a log must outlive this.
    VideoAlertJudge(AlertEventLog& log, const QString& subject);

    void update(const Observation& observation);

    /// The alert to show, or null. Valid until the next change to the log.
    [[nodiscard]] const AlertEvent* alert() const;

private:
    using Cause = VideoStreamFailure::Cause;
    using Moment = AlertEventLog::Moment;

    struct Condition
    {
        QString code;
        Moment began;
        bool raised = false;
    };

    void _reset(AlertEvent::EndReason reason, const Moment& now);
    void _follow(const Observation& observation, Cause cause, const Moment& now);
    void _raiseWhenDue(const Observation& observation, Cause cause, const Moment& now);
    /// True once the stream has been fine for RECOVERY_TIME.
    bool _recovered(const Observation& observation, const Moment& now);
    /// The failure's cause, with the gaps between unrecognized packets left out.
    Cause _steadyCause(const VideoStreamFailure& failure, const Moment& now);
    Moment _beginningOf(const Observation& observation, Cause cause, const Moment& now) const;
    QJsonObject _context(const Observation& observation) const;

    AlertEventLog& _log;
    const QString _subject;
    QString _source;
    std::optional<Condition> _condition;
    std::optional<Moment> _fineSince;
    std::optional<Moment> _connectingSince;
    std::optional<qint64> _unrecognizedAtMs;
    VideoReceiver::State _state = VideoReceiver::State::Stopped;
    bool _hadPicture = false;
};

#pragma once

#include <chrono>
#include <optional>

#include <QtCore/QJsonObject>
#include <QtCore/QList>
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
        /// How long ago the last frame came: the last picture while displayed, else the last data. No value before the
        /// first one. An alert is over only once this tells that frames keep coming.
        std::optional<qint64> silentMs{};
        VideoReceiver::State state = VideoReceiver::State::Stopped;
        VideoStreamFailure failure{};
        std::optional<VideoStreamUri::Transport> transport{};
    };

    static constexpr std::chrono::milliseconds CONNECT_DELAY{10000};
    static constexpr std::chrono::milliseconds LISTEN_DELAY{10000};
    static constexpr std::chrono::milliseconds INTERRUPTION_DELAY{3000};
    static constexpr std::chrono::milliseconds DECODE_DELAY{6000};
    static constexpr std::chrono::milliseconds RECOVERY_TIME{2000};
    /// Frames further apart than this don't make a steady stream.
    static constexpr std::chrono::milliseconds FRAME_GAP{1500};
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

    /// Its event is open while raised.
    struct Condition
    {
        QString code;
        Moment began;
        bool raised = false;
    };

    static bool _isFine(const Observation& observation);
    /// Tells the stream's events apart from those of another source in the same place.
    QString _streamKey() const;
    void _end(AlertEvent::EndReason reason, const Moment& ended);
    void _reset(const Moment& now);
    void _follow(const Observation& observation, Cause cause, const Moment& now);
    void _raiseWhenDue(const Observation& observation, Cause cause, const Moment& now);
    /// Ends what a stream that is fine has recovered from.
    void _recover(qint64 silentMs, const Moment& now);
    /// The failure's cause, with the gaps between unrecognized packets left out.
    Cause _steadyCause(const VideoStreamFailure& failure, const Moment& now);
    Moment _beginningOf(const Observation& observation, Cause cause, const Moment& now) const;
    void _remember(const Moment& now);
    /// The moment @a ms before @a now, with the system time as it was then.
    Moment _momentBefore(const Moment& now, qint64 ms) const;
    QJsonObject _context(const Observation& observation) const;

    AlertEventLog& _log;
    const QString _subject;
    QString _source;
    std::optional<Condition> _condition;
    std::optional<Moment> _fineSince;
    std::optional<Moment> _connectingSince;
    std::optional<qint64> _unrecognizedAtMs;
    /// The decoder's failure from before the picture was hidden, which the receiver tells until it decodes again.
    std::optional<VideoStreamFailure> _staleFailure;
    QList<Moment> _history;  // Of the last updates, oldest first
    VideoReceiver::State _state = VideoReceiver::State::Stopped;
    bool _hidden = false;
    bool _hadPicture = false;
};

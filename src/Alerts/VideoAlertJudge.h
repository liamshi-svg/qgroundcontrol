#pragma once

#include <chrono>
#include <optional>

#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>

#include "AlertEventLog.h"
#include "VideoReceiver.h"
#include "VideoStreamArrival.h"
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
        /// that gave up.
        bool wanted = false;
        /// The picture is on display. While it isn't, nothing is decoded, and that is no fault.
        bool displayed = false;
        bool decoding = false;
        /// An alert is over only once this tells that frames keep coming: pictures while displayed, else data.
        VideoStreamArrival arrival{};
        VideoReceiver::State state = VideoReceiver::State::Stopped;
        /// The stream failed and isn't tried again, so there is nothing to wait for. Its state doesn't tell: it is
        /// Stopped too when the first try fails and another follows.
        bool gaveUp = false;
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

    /// Whether the open alert describes this failure, including a more specific diagnosis of a generic failure.
    [[nodiscard]] bool covers(VideoStreamFailure::Cause cause) const;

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
    void _recover(const Observation& observation);
    /// The failure's cause, with the gaps between unrecognized packets left out.
    Cause _steadyCause(const VideoStreamFailure& failure, const Moment& now);
    Moment _beginningOf(const Observation& observation, Cause cause, const Moment& now) const;
    void _remember(const Moment& now);
    /// A moment since the program started, with the system time as it was then.
    Moment _momentAt(qint64 monoMs) const;
    QJsonObject _context(const Observation& observation) const;

    AlertEventLog& _log;
    const QString _subject;
    QString _source;
    std::optional<Condition> _condition;
    /// When the stream was last seen not fine, or judged by its other frames: earlier ones prove no recovery.
    qint64 _notFineMs = 0;
    std::optional<Moment> _connectingSince;
    std::optional<qint64> _unrecognizedAtMs;
    /// The decoder's failure from before the picture was hidden, as long as the receiver hasn't told anything else.
    std::optional<VideoStreamFailure> _staleFailure;
    QList<Moment> _history;  // Of the last updates, oldest first
    VideoReceiver::State _state = VideoReceiver::State::Stopped;
    bool _hidden = false;
    bool _hadPicture = false;
};

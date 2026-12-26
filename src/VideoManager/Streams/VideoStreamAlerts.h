#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QTimer>

#include "AlertEventLog.h"
#include "VideoAlertJudge.h"

class VideoReceiver;
class VideoStreamController;

/// Watches the primary stream for a VideoAlertJudge, and gives the stream the text of its alert
/// (VideoStreamController::alertText). Only a receiver that tells its failures (VideoReceiver::tellsFailure()) is
/// judged.
class VideoStreamAlerts : public QObject
{
    Q_OBJECT

public:
    explicit VideoStreamAlerts(QObject* parent = nullptr, const AlertEventLog::Clock& clock = {});
    ~VideoStreamAlerts() override;

    /// Watches @p stream, the primary stream from now on, instead of any other.
    void follow(VideoStreamController* stream);

    /// Judges the stream as it is now. Call after a change the stream doesn't signal: whether it is to play.
    void update();

    /// Ends the open alert as the application goes away, and watches no longer.
    void finish();

    const AlertEventLog& log() const { return _log; }

    bool covers(VideoStreamFailure::Cause cause) const { return _judge.covers(cause); }

    /// What the user is told of @p alert. A code without a text of its own is told as such.
    static QString textFor(const AlertEvent& alert);

private:
    AlertEventLog _log;
    VideoAlertJudge _judge;
    QPointer<VideoStreamController> _stream;
    QPointer<const VideoReceiver> _receiver;
    quint64 _streamSerial = 0;
    QTimer _timer;
};

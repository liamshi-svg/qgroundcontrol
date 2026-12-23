#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QTimer>

#include "AlertEventLog.h"
#include "VideoAlertJudge.h"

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

    /// What the user is told of @p alert. A code without a text of its own is told as such.
    static QString textFor(const AlertEvent& alert);

private:
    /// @p failureIsNew: the receiver has just told it, so it isn't about what was played before.
    void _update(bool failureIsNew);

    AlertEventLog _log;
    VideoAlertJudge _judge;
    QPointer<VideoStreamController> _stream;
    QTimer _timer;
    /// What the stream was playing at the last update; empty while it wasn't to play.
    QString _source;
    /// The receiver still tells what became of what it played before: it learns of the change on its own thread.
    bool _failureIsOld = false;
    bool _pictureIsOld = false;
};

#include "VideoStreamAlerts.h"

#include <chrono>
#include <utility>

#include <QtCore/QUrl>

#include "QGCLoggingCategory.h"
#include "VideoReceiver.h"
#include "VideoStreamController.h"
#include "VideoStreamUri.h"

QGC_LOGGING_CATEGORY(VideoStreamAlertsLog, "Video.VideoStreamAlerts")

namespace {

constexpr std::chrono::seconds kUpdateInterval{1};

}  // namespace

VideoStreamAlerts::VideoStreamAlerts(QObject* parent, const AlertEventLog::Clock& clock)
    : QObject(parent)
    , _log(clock)
    , _judge(_log, QStringLiteral("primary"))
{
    _timer.setInterval(kUpdateInterval);
    (void) connect(&_timer, &QTimer::timeout, this, &VideoStreamAlerts::update);
}

VideoStreamAlerts::~VideoStreamAlerts() = default;

void VideoStreamAlerts::follow(VideoStreamController* stream)
{
    if (stream == _stream) {
        return;
    }
    if (_stream) {
        (void) disconnect(_stream, nullptr, this, nullptr);
        _stream->setAlertText(QString());
    }
    _stream = stream;
    _source.clear();
    if (!_stream) {
        _timer.stop();
        return;
    }
    (void) connect(_stream, &VideoStreamController::failureChanged, this, [this] { _update(true); });
    (void) connect(_stream, &VideoStreamController::decodingChanged, this, &VideoStreamAlerts::update);
    (void) connect(_stream, &VideoStreamController::receiverStateChanged, this, &VideoStreamAlerts::update);
    _timer.start();
    update();
    // It has been playing what it plays, as a stream that comes from a tile: what it tells is about that.
    _failureIsOld = false;
    _pictureIsOld = false;
    update();
}

void VideoStreamAlerts::update()
{
    _update(false);
}

void VideoStreamAlerts::_update(bool failureIsNew)
{
    if (!_stream) {
        return;
    }

    const VideoReceiver* const receiver = _stream->receiver();
    VideoAlertJudge::Observation observation;
    observation.wanted = receiver && receiver->tellsFailure() && _stream->wantsStream();
    if (observation.wanted) {
        // The receiver's own URI: the settings may be ahead of it.
        const QString uri = receiver->config().uri;
        observation.source = _stream->name() + QLatin1Char('\n') + uri;
        observation.displayed = receiver->videoOutput() != nullptr;
        observation.decoding = receiver->decoding();
        observation.arrival = receiver->arrival();
        observation.state = receiver->state();
        observation.failure = receiver->failure();
        observation.transport = VideoStreamUri::transportFor(QUrl(uri));
    }

    if (std::exchange(_source, observation.source) != observation.source) {
        _failureIsOld = true;
        _pictureIsOld = true;
    }
    _failureIsOld = _failureIsOld && !failureIsNew && (observation.failure.cause != VideoStreamFailure::Cause::None);
    _pictureIsOld = _pictureIsOld && observation.decoding;
    if (_failureIsOld) {
        observation.failure = {};
    }
    if (_pictureIsOld) {
        observation.decoding = false;
    }

    _judge.update(observation);

    const AlertEvent* const alert = _judge.alert();
    const QString text = alert ? textFor(*alert) : QString();
    if (text != _stream->alertText()) {
        qCDebug(VideoStreamAlertsLog) << _stream->name() << (alert ? alert->id : QStringLiteral("no alert"))
                                      << (alert ? alert->code : QString());
        _stream->setAlertText(text);
    }
}

void VideoStreamAlerts::finish()
{
    _log.endAll(AlertEvent::EndReason::AppClosed);
    follow(nullptr);
}

QString VideoStreamAlerts::textFor(const AlertEvent& alert)
{
    if (alert.code == QLatin1StringView("VID-114")) {
        return tr("This device can't start receiving UDP video. Another program may be using the port.");
    }
    if ((alert.code == QLatin1StringView("VID-121")) &&
        (alert.ctx.value(QLatin1StringView("transport")).toString() == QLatin1StringView("mpegts_udp"))) {
        return tr("No video received, or the video format setting doesn't match.");
    }
    if (alert.code == QLatin1StringView("VID-133")) {
        return tr("A signal is received, but no video is recognized in it. Check the video format setting.");
    }
    if (alert.code.startsWith(QLatin1StringView("VID-11"))) {
        return tr("Can't connect to the camera. Check the video link and the video address.");
    }
    if (alert.code.startsWith(QLatin1StringView("VID-12"))) {
        return tr("No video received. Check that the camera is sending video.");
    }
    if (alert.code.startsWith(QLatin1StringView("VID-13"))) {
        return tr("A video signal is received, but no picture can be shown.");
    }
    return tr("Unknown problem (code %1)").arg(alert.code);
}

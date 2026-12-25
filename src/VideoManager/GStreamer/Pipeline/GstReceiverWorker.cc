#include "GstReceiverWorker.h"

#include <chrono>
#include <utility>

#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QUrl>

#include "GstSourceFactory.h"
#include "GstVideoReceiver.h"
#include "QGCNetworkHelper.h"
#include "VideoStreamUri.h"
#include "gstqgc/GstQgcSinkStats.h"

namespace {

// The live GPU path counters are logged every this many watchdog ticks.
constexpr int kHwStatsLogIntervalTicks = 10;
// Packets that yield no video may come with gaps, as over a lossy link. Longer ones are silence.
constexpr qint64 kMaxPacketGapMs = 3000;

}  // namespace

GstReceiverWorker::GstReceiverWorker(const GstReceiverTimings& timings, QObject* parent)
    : QObject(parent)
    , _timings(timings)
    , _watchdogTimer(new QTimer(this))
    , _supervisor(new StreamSupervisor(this))
    , _statsSampler(*_supervisor)
{
    _watchdogTimer->setInterval(_timings.watchdogInterval);
    (void) connect(_watchdogTimer, &QTimer::timeout, this, [this]() { _onWatchdogTick(); });
    (void) connect(_supervisor, &StreamSupervisor::stateChanged, this,
                   [this](VideoReceiver::State state) { _updateStatus(&Status::state, state); });
    (void) connect(_supervisor, &StreamSupervisor::reconnectDue, this, [this]() {
        qCDebug(GstVideoReceiverLog) << "Reconnecting (attempt" << _supervisor->reconnectAttempts() << ")"
                                     << _redactedUri();
        _reconcile();
    });
}

GstReceiverWorker::~GstReceiverWorker()
{
    _stopSession();
}

void GstReceiverWorker::apply(const Request& request)
{
    const Request previous = std::exchange(_requested, request);

    // A start, stop or restart takes the config and the video sink as they are now.
    if (request.active != previous.active) {
        _onActiveChanged();
    } else if (request.restarts != previous.restarts) {
        if (_requested.active) {
            _restartStream();
        }
    } else {
        if (request.config != previous.config) {
            _onConfigChanged(previous.config);
        }
        if ((request.videoSink != previous.videoSink) && _session) {
            // The new sink gets a decoder of its own, whose failure is news even when it is the same again.
            if (_status.failure.decoding()) {
                _updateStatus(&Status::failure, VideoStreamFailure{});
            }
            _session->setVideoSink(_requested.videoSink.get());
            _updateArrival();
        }
        if (request.reconnects != previous.reconnects) {
            _supervisor->reconnectNow();
        }
    }

    const quint64 recordingId = request.recording ? request.recording->id : 0;
    const quint64 previousRecordingId = previous.recording ? previous.recording->id : 0;
    if (recordingId != previousRecordingId) {
        if (request.recording) {
            _startRecording(*request.recording);
        } else {
            _stopRecording();
        }
    }
    // For whatever was asked for that took no new start.
    _updateStatus(&Status::stream, _requested.stream);
}

void GstReceiverWorker::_onActiveChanged()
{
    _supervisor->startOver();
    _forgetFailures();
    if (_requested.active) {
        _dotDumper.setReceiverName(_requested.name);
        _updateStatus(&Status::stream, _requested.stream);
    } else {
        _endRecording();
    }
    _reconcile();
}

void GstReceiverWorker::_onConfigChanged(const VideoReceiver::Config& previous)
{
    if (!_requested.active) {
        return;
    }
    const VideoReceiver::Config& config = _requested.config;
    if (!config.sameStreamAs(previous)) {
        _restartStream();
        return;
    }

    // Only autoReconnect changed, which applies at once.
    switch (_supervisor->autoReconnectChanged(config.autoReconnect)) {
        case StreamSupervisor::AutoReconnectChange::Halted:
            _onHalted(_supervisor->lastFailure());
            break;
        case StreamSupervisor::AutoReconnectChange::Resumable:
            _updateStatus(&Status::gaveUp, false);
            _reconcile();
            break;
        case StreamSupervisor::AutoReconnectChange::None:
            break;
    }
}

void GstReceiverWorker::_startRecording(const RecordingRequest& request)
{
    if (!_requested.active) {
        return;
    }
    if (_supervisor->halted()) {
        const QString message =
            QCoreApplication::translate("GstVideoReceiver", "Unable to record video: the video stream has stopped.");
        emit errorOccurred(message);
        return;
    }

    _recording.emplace(request.file, request.format, _timings.recordingPartDuration);
    _updateStatus(&Status::recording, true);
    if (_session) {
        _session->setRecording(_recordingRequest());
    }
}

void GstReceiverWorker::_stopRecording()
{
    if (!_recording) {
        return;
    }
    _endRecording();
    if (_session) {
        _session->setRecording(std::nullopt);
    }
}

void GstReceiverWorker::shutdown()
{
    _requested.active = false;
    _stopSession();
    _supervisor->stop();
    thread()->quit();
}

void GstReceiverWorker::_reconcile()
{
    if (!_requested.active || _requested.config.uri.isEmpty()) {
        _stopSession();
        _supervisor->stop();
        return;
    }
    if (_session || _supervisor->halted() || _supervisor->reconnectPending()) {
        return;
    }
    _startSession();
}

void GstReceiverWorker::_restartStream()
{
    _supervisor->startOver();
    _forgetFailures();
    _stopSession();
    // Once nothing the former stream did is told any more, and before the new one can fail
    _updateStatus(&Status::stream, _requested.stream);
    _reconcile();
}

void GstReceiverWorker::_forgetFailures()
{
    _decoderFailureReported = false;
    _hadData = false;
    _updateStatus(&Status::gaveUp, false);
    _updateStatus(&Status::failure, VideoStreamFailure{});
}

void GstReceiverWorker::_startSession()
{
    const PipelineSession::Settings settings{
        .uri = _requested.config.uri,
        .redactedUri = _redactedUri(),
        .lowLatency = _requested.config.lowLatency,
        .rtpJitterLatencyMs = _requested.config.rtpJitterLatencyMs,
        .softwareDecoderThreads = _requested.config.softwareDecoderThreads,
        .timings = _timings,
    };
    _session = new PipelineSession(settings, *this, _watchdog, _dotDumper, this);
    _watchdog.start(_requested.config.timeout, GStreamer::SourceFactory::connectGracePeriod(_requested.config.uri));

    if (const std::optional<PipelineSession::Failure> failure = _session->start()) {
        _recover(*failure);
        return;
    }

    _supervisor->sessionStarted();
    _session->setVideoSink(_requested.videoSink.get());
    _session->setRecording(_recordingRequest());
    _statsTicks = 0;
    _rtpPacketsAtCheck = 0;
    _packetsWithoutData.reset();
    _watchdogTimer->start();
}

void GstReceiverWorker::_stopSession()
{
    if (!_session) {
        return;
    }
    _watchdogTimer->stop();
    if (_statsSampler.reset()) {
        _updateStatus(&Status::stats, _statsSampler.stats());
    }
    PipelineSession* const session = std::exchange(_session, nullptr);
    session->shutdown();
    // Deleted from the event loop: this may run inside one of its calls. Its leftover work is dropped with it.
    session->deleteLater();
    _updateArrival();

    if (_recording) {
        _recording->nextPart();
    }
}

void GstReceiverWorker::_recover(const PipelineSession::Failure& failure)
{
    // Ahead of what follows from it: the end of decoding, which stopping the session tells, and the state.
    _updateStatus(&Status::failure, failure.cause);
    _stopSession();
    const StreamSupervisor::FailureOutcome outcome = _supervisor->sessionFailed(
        failure.message,
        failure.permanent ? StreamSupervisor::Failure::Permanent : StreamSupervisor::Failure::Transient,
        _requested.config.autoReconnect);
    if (outcome.halted) {
        _onHalted(failure.message);
        return;
    }
    qCDebug(GstVideoReceiverLog) << "Scheduling reconnect #" << _supervisor->reconnectAttempts() << "in"
                                 << outcome.reconnectDelay.count() << "ms after" << failure.reason << _redactedUri();
}

void GstReceiverWorker::_onHalted(const QString& message)
{
    qCWarning(GstVideoReceiverLog) << "Video stream stopped:" << message;
    _endRecording();
    _updateStatus(&Status::gaveUp, true);
    emit errorOccurred(message, _status.failure, _status.stream);
}

void GstReceiverWorker::_endRecording()
{
    if (!_recording) {
        return;
    }
    _recording.reset();
    _updateStatus(&Status::recording, false);
}

std::optional<RecordingBranch::Request> GstReceiverWorker::_recordingRequest() const
{
    if (!_recording) {
        return std::nullopt;
    }
    return RecordingBranch::Request{.file = _recording->currentFile(), .format = _recording->format()};
}

void GstReceiverWorker::_onWatchdogTick()
{
    if (!_session) {
        return;
    }

    if (++_statsTicks >= kHwStatsLogIntervalTicks) {
        _statsTicks = 0;
        if (const GstQgc::PathStats hwStats = _session->sinkPathStats(); hwStats.totalDelivered > 0) {
            qCDebug(GstVideoReceiverLog).noquote() << "GPU path live" << _redactedUri() << hwStats.line;
        }
    }
    _sampleStats();
    _updateArrival();
    _checkListening();

    if (_recording && _recording->partDue()) {
        _recording->nextPart();
        qCDebug(GstVideoReceiverLog) << "Recording continues in" << _recording->currentFile();
        _session->setRecording(_recordingRequest());
    }

    const StreamWatchdog::Result result = _watchdog.check(StreamWatchdog::now(), _session->displaying());
    switch (result.stall) {
        case StreamWatchdog::Stall::None:
            return;
        case StreamWatchdog::Stall::Decoder:
            qCDebug(GstVideoReceiverLog) << "Video decoder timeout, no frames for" << result.silentMs << "ms"
                                         << _redactedUri();
            _session->snapshot(QStringLiteral("pipeline-decoder-timeout"));
            _session->restartDecoder(
                "decoder watchdog",
                {.cause = VideoStreamFailure::Cause::DecoderStalled, .silentSinceMs = result.sinceMs},
                QCoreApplication::translate("GstVideoReceiver", "The video decoder gave no picture for %1 s.")
                    .arg(result.silentMs / 1000));
            return;
        case StreamWatchdog::Stall::Source:
            qCDebug(GstVideoReceiverLog) << "Stream timeout, no frames for" << result.silentMs << "ms"
                                         << _redactedUri();
            _session->snapshot(QStringLiteral("pipeline-watchdog-timeout"));
            _recover({.reason = QStringLiteral("source watchdog"),
                      .message = QCoreApplication::translate("GstVideoReceiver", "No video received for %1 s.")
                                     .arg(result.silentMs / 1000),
                      .permanent = false,
                      .cause = {.cause = _silenceCause(), .silentSinceMs = result.sinceMs}});
            return;
    }
}

VideoStreamFailure::Cause GstReceiverWorker::_silenceCause() const
{
    return _hadData ? VideoStreamFailure::Cause::DataStopped : VideoStreamFailure::Cause::NoData;
}

void GstReceiverWorker::_checkListening()
{
    if (_supervisor->phase() != StreamSupervisor::Phase::Connecting) {
        return;
    }
    const std::optional<VideoStreamUri::Transport> transport =
        VideoStreamUri::transportFor(QUrl(_requested.config.uri));
    if (!transport || !VideoStreamUri::listens(*transport)) {
        return;
    }

    const quint64 packets = _session->rtpPacketsReceived();
    const bool arriving = packets > std::exchange(_rtpPacketsAtCheck, packets);
    const qint64 nowMs = StreamWatchdog::now();
    if (_packetsWithoutData && ((nowMs - _packetsWithoutData->lastMs) > kMaxPacketGapMs)) {
        _packetsWithoutData.reset();
    }
    if (arriving) {
        const qint64 beganMs = _packetsWithoutData ? _packetsWithoutData->beganMs : nowMs;
        _packetsWithoutData = VideoFrameRun{.beganMs = beganMs, .lastMs = nowMs};
    }

    using Cause = VideoStreamFailure::Cause;
    const Cause told = _status.failure.cause;
    const bool cutOff = (told == Cause::StreamEnded) || (told == Cause::DataStopped);
    if (_hadData || cutOff) {
        // Silence is what a stream that ended or was cut off leaves behind: it tells nothing new. Packets do once
        // they keep coming, as from a camera that was set to another codec.
        if (_packetsWithoutData && ((nowMs - _packetsWithoutData->beganMs) >= _timings.unrecognizedDataDelay.count())) {
            _updateStatus(&Status::failure,
                          {.cause = Cause::UnrecognizedData, .silentSinceMs = _packetsWithoutData->beganMs});
        } else if (!cutOff && !((told == Cause::UnrecognizedData) && _packetsWithoutData)) {
            _updateStatus(&Status::failure, {.cause = _silenceCause()});
        }
        return;
    }
    _updateStatus(&Status::failure, {.cause = arriving ? Cause::UnrecognizedData : _silenceCause()});
}

void GstReceiverWorker::_sampleStats()
{
    // Rates from before the first frame would only measure the connection's setup.
    if (_supervisor->phase() != StreamSupervisor::Phase::Streaming) {
        return;
    }
    VideoStreamStatsMeter::Counters counters;
    VideoStreamStats stats = _statsSampler.stats();
    _session->sampleStats(counters, stats);
    if (_statsSampler.sample(counters, stats, _recording ? &*_recording : nullptr)) {
        _updateStatus(&Status::stats, _statsSampler.stats());
    }
}

void GstReceiverWorker::_updateArrival()
{
    _updateStatus(&Status::arrival, _session ? _watchdog.arrival() : VideoStreamArrival{});
}

QString GstReceiverWorker::_redactedUri() const
{
    return QGCNetworkHelper::redactedUrlForLogging(_requested.config.uri);
}

void GstReceiverWorker::onSessionStreaming()
{
    _hadData = true;
    _updateArrival();
    // The decoder is inserted before this report, and may have failed already.
    if (!_status.failure.decoding()) {
        _updateStatus(&Status::failure, VideoStreamFailure{});
    }
    _supervisor->sessionStreaming();
}

void GstReceiverWorker::onSessionGraphicsDeviceLost()
{
    emit graphicsDeviceLost();
}

void GstReceiverWorker::onSessionFailed(const PipelineSession::Failure& failure)
{
    qCDebug(GstVideoReceiverLog) << "Stream failed:" << failure.reason << _redactedUri();
    _recover(failure);
}

void GstReceiverWorker::onDecodingChanged(bool decoding)
{
    if (decoding) {
        _decoderFailureReported = false;
        _updateStatus(&Status::failure, VideoStreamFailure{});
    }
    _updateArrival();
    _updateStatus(&Status::decoding, decoding);
}

void GstReceiverWorker::onDecoderNameChanged(const QString& name)
{
    _updateStatus(&Status::decoderName, name);
}

void GstReceiverWorker::onDecoderFault(const VideoStreamFailure& failure)
{
    // The decoders tried after one that stalled, or for a stream that has none, may fail in ways that tell less.
    if ((failure.cause == VideoStreamFailure::Cause::DecodeFailed) && _status.failure.decoding()) {
        return;
    }
    _updateStatus(&Status::failure, failure);
}

void GstReceiverWorker::onDecoderFailed(const QString& cause)
{
    if (std::exchange(_decoderFailureReported, true)) {
        return;
    }
    const QString message =
        QCoreApplication::translate("GstVideoReceiver", "Unable to decode the video: %1").arg(cause);
    qCWarning(GstVideoReceiverLog) << "Video stream without a picture:" << message << _redactedUri();
    emit errorOccurred(message, _status.failure, _status.stream);
}

void GstReceiverWorker::onRecordingFileOpened(const QString& file)
{
    if (_recording) {
        (void) _recording->onFileOpened(file);
    }
    emit recordingStarted(file);
}

void GstReceiverWorker::onRecordingFileClosed(const QString& file, const QString& error)
{
    if (_recording) {
        _recording->onFileClosed(file);
    }
    emit recordingFinished(file, error);
}

void GstReceiverWorker::onRecordingFailed(const QString& file, const QString& error, bool fileOpened)
{
    if (_recording && (file == _recording->currentFile())) {
        _endRecording();
    }
    // A file that opened already reported the error through recordingFinished().
    if (!fileOpened) {
        const QString message =
            QCoreApplication::translate("GstVideoReceiver", "Video recording failed: %1").arg(error);
        emit errorOccurred(message);
    }
}

void GstReceiverWorker::onRecordingNeedsNewFile(const QString& file)
{
    if (!_session || !_recording || (file != _recording->currentFile())) {
        return;
    }
    _recording->nextPart();
    qCDebug(GstVideoReceiverLog) << "Recording continues in" << _recording->currentFile();
    _session->setRecording(_recordingRequest());
}

void GstReceiverWorker::onRecordingNeedsFormat(const QString& file, VideoReceiver::FileFormat format)
{
    if (!_session || !_recording || (file != _recording->currentFile())) {
        return;
    }
    _recording->setFormat(format);
    qCDebug(GstVideoReceiverLog) << "Recording to" << _recording->currentFile() << "instead of" << file;
    _session->setRecording(_recordingRequest());
}

#include "GstVideoReceiverReconnectTest.h"

#include <array>
#include <optional>
#include <utility>

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEvent>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QTimer>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QUdpSocket>

#include "AlertEventLog.h"
#include "MonotonicClock.h"
#include "VideoAlertJudge.h"

namespace {

using GstReceiverTest::FileFormat;
using GstReceiverTest::Gate;
using GstReceiverTest::kFirstReconnectDelayMs;
using GstReceiverTest::kNoReconnectWindowMs;
using GstReceiverTest::kShortWatchdogTimeout;
using GstReceiverTest::loopbackUri;
using GstReceiverTest::Receiver;
using GstReceiverTest::State;
using GstReceiverTest::udpListenUri;
using Cause = VideoStreamFailure::Cause;

// How often the receiver checks its worker while a test holds the worker: a stuck one is reported at the seventh
// check, the sixth in a row at which it has run no task. The two windows are counted in checks, so they follow it.
constexpr std::chrono::milliseconds kHeldWorkerHeartbeat{100};
constexpr char kStuckWorkerWarning[] = "^The worker of .* has run none of its tasks";
// A stuck worker's report would be repeated within these seven checks: at each of them, or once six have added up
// again.
constexpr int kRepeatedReportWindowMs = static_cast<int>(7 * kHeldWorkerHeartbeat.count());
// Ends between the third check, the second at which a held worker has run no task since the one before, and the
// fourth.
constexpr int kBusyWorkerWindowMs = static_cast<int>(7 * kHeldWorkerHeartbeat.count() / 2);
// Two of the worker's looks at a session that gets no data.
constexpr int kSilentSessionWindowMs =
    static_cast<int>(2 * GstReceiverTimings{}.watchdogInterval.count() + GstReceiverTest::kSignalLatencySlackMs);

/// Judges a receiver's stream at each change and every second, as VideoStreamAlerts does.
class JudgedReceiver
{
public:
    explicit JudgedReceiver(VideoReceiver* receiver)
        : _receiver(receiver)
        , _judge(_log, QStringLiteral("primary"))
    {
        const auto update = [this] { _update(); };
        (void) QObject::connect(receiver, &VideoReceiver::failureChanged, &_timer, update);
        (void) QObject::connect(receiver, &VideoReceiver::decodingChanged, &_timer, update);
        (void) QObject::connect(receiver, &VideoReceiver::stateChanged, &_timer, update);
        (void) QObject::connect(receiver, &VideoReceiver::gaveUpChanged, &_timer, update);
        (void) QObject::connect(&_timer, &QTimer::timeout, &_timer, update);
        _timer.start(std::chrono::seconds(1));
    }

    const AlertEvent* alert() const { return _judge.alert(); }

    const AlertEventLog& log() const { return _log; }

private:
    void _update()
    {
        VideoAlertJudge::Observation observation{.source = _receiver->config().uri, .wanted = true, .displayed = true};
        if (_receiver->tellsCurrentStream()) {
            observation.decoding = _receiver->decoding();
            observation.arrival = _receiver->arrival();
            observation.state = _receiver->state();
            observation.gaveUp = _receiver->gaveUp();
            observation.failure = _receiver->failure();
        }
        _judge.update(observation);
    }

    VideoReceiver* const _receiver;
    AlertEventLog _log;
    VideoAlertJudge _judge;
    QTimer _timer;
};

}  // namespace

void GstVideoReceiverReconnectTest::_testPermanentFailureStops()
{
    Receiver stream(QStringLiteral("ftp://127.0.0.1:5600/video"), /*autoReconnect=*/true);
    expectLogMessage("Video.GStreamer.GstSourceFactory", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Unsupported URI scheme")));
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Video stream stopped:")));
    stream.receiver->setActive(true);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();
    QCOMPARE(stream.receiver->state(), State::Stopped);
    // Kept once the stream has given up: it is why.
    QCOMPARE(stream.receiver->failure().cause, Cause::ConnectFailed);
    QCOMPARE(stream.reportedFailure(0), stream.receiver->failure());

    // Recording needs a stream that runs.
    stream.receiver->startRecording(QStringLiteral("unused.mp4"), FileFormat::Mp4);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 2, TestTimeout::mediumMs());
    // Of the recording, not of the stream.
    QCOMPARE(stream.reportedFailure(1).cause, Cause::None);
    QVERIFY(stream.recordingSpy.isEmpty());

    // Not even an attempt to reconnect, though autoReconnect is on.
    QVERIFY_NO_SIGNAL_WAIT(stream.stateSpy, kNoReconnectWindowMs);
    QCOMPARE(stream.errorSpy.count(), 2);
}

void GstVideoReceiverReconnectTest::_testLateStreamError_data()
{
    QTest::addColumn<bool>("restart");

    QTest::newRow("new address") << false;
    QTest::newRow("same address restarted") << true;
}

void GstVideoReceiverReconnectTest::_testLateStreamError()
{
    QFETCH(bool, restart);

    Receiver stream(QStringLiteral("ftp://127.0.0.1:5600/video"), /*autoReconnect=*/false);
    ignoreLogMessage("Video.GStreamer.GstSourceFactory", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Unsupported URI scheme")));
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Video stream stopped:")));
    stream.receiver->setActive(true);
    // The worker has sent its failure, but this thread has not delivered any of its queued reports.
    QVERIFY(runOnPipeline(stream.receiver.get(), [](GstElement*) {}));
    if (restart) {
        stream.receiver->restart();
    } else {
        VideoReceiver::Config config = stream.receiver->config();
        config.uri = udpListenUri();
        stream.receiver->setConfig(config);
    }
    QVERIFY(runOnPipeline(stream.receiver.get(), [](GstElement*) {}));
    QCoreApplication::sendPostedEvents(stream.receiver.get(), QEvent::MetaCall);
    QVERIFY(stream.receiver->tellsCurrentStream());
    QCOMPARE(stream.receiver->state(), restart ? State::Stopped : State::Connecting);
    QCOMPARE(stream.errorSpy.count(), restart ? 1 : 0);
}

void GstVideoReceiverReconnectTest::_testReconnectBacksOffAfterFailedStart()
{
    QUdpSocket portBlocker;
    QVERIFY(portBlocker.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    Receiver stream(loopbackUri(QLatin1StringView("udp265"), portBlocker.localPort()), /*autoReconnect=*/true);

    // The start fails on the bound port; the retry, once it is free, succeeds.
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from ")));
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Failed to start")));
    // Timed from the start, which fails at once: the retry comes at least the first reconnect delay later however
    // late this thread sees the state changes.
    QElapsedTimer clock;
    clock.start();
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForState(State::Reconnecting));
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();
    QCOMPARE(stream.receiver->failure().cause, Cause::PortUnavailable);

    portBlocker.close();
    QVERIFY(stream.waitForState(State::Connecting));
    const qint64 retry = clock.elapsed();
    // Qt's precise timers are multimedia timers on Windows, which run up to 1.5% ahead of this clock.
    const qint64 earliestRetry = kFirstReconnectDelayMs * 95 / 100;
    QVERIFY2(retry >= earliestRetry, qPrintable(QStringLiteral("retried after %1 ms").arg(retry)));
    // It listens now: what is missing is the data.
    QVERIFY(stream.waitForFailure(Cause::NoData));
    QVERIFY(stream.errorSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testTakenPortIsAnAlertOnceGivenUp_data()
{
    QTest::addColumn<bool>("autoReconnect");

    QTest::newRow("auto-reconnect") << true;
    QTest::newRow("no auto-reconnect") << false;
}

void GstVideoReceiverReconnectTest::_testTakenPortIsAnAlertOnceGivenUp()
{
    QFETCH(bool, autoReconnect);

    QUdpSocket portBlocker;
    QVERIFY(portBlocker.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    ignoreLogMessage(
        "Video.GStreamer.GstVideoReceiver", QtWarningMsg,
        QRegularExpression(QStringLiteral("^GStreamer error from |^Failed to start|^Video stream stopped:")));
    Receiver stream(loopbackUri(QLatin1StringView("udp265"), portBlocker.localPort()), autoReconnect);
    VideoReceiver* const receiver = stream.receiver.get();

    // The first try fails before the state ever changes.
    const JudgedReceiver judge(receiver);

    receiver->setActive(true);
    QVERIFY(!receiver->tellsCurrentStream());
    QVERIFY(stream.waitForFailure(Cause::PortUnavailable));
    QVERIFY(receiver->tellsCurrentStream());
    if (autoReconnect) {
        QVERIFY(stream.waitForState(State::Reconnecting));
        QVERIFY(!receiver->gaveUp());
        QVERIFY(!judge.alert());
    } else {
        QVERIFY_TRUE_WAIT(receiver->gaveUp(), TestTimeout::mediumMs());
        QVERIFY(judge.alert());
        QCOMPARE(judge.alert()->code, QStringLiteral("VID-114"));
    }

    // Another address: what is told until the worker takes it up is about the taken port.
    VideoReceiver::Config config = receiver->config();
    config.uri = udpListenUri();
    receiver->setConfig(config);
    QVERIFY(!receiver->tellsCurrentStream());
    QVERIFY(stream.waitForState(State::Connecting));
    QVERIFY(receiver->tellsCurrentStream());
    QVERIFY(!receiver->gaveUp());
    QVERIFY(receiver->failure().cause != Cause::PortUnavailable);
    QVERIFY(!judge.alert());
}

void GstVideoReceiverReconnectTest::_testUnresponsiveRtspServer_data()
{
    QTest::addColumn<bool>("autoReconnect");

    QTest::newRow("auto-reconnect") << true;
    QTest::newRow("no auto-reconnect") << false;
}

void GstVideoReceiverReconnectTest::_testUnresponsiveRtspServer()
{
    QFETCH(bool, autoReconnect);

    GSTTEST_SKIP_UNLESS_FACTORIES("rtspsrc");
    GstTest::FakeRtspServer server;
    QVERIFY(server.listen());

    // Either rtspsrc gives up on the unanswered OPTIONS after its TCP timeout, a second here rather than the app's
    // five, or the first-frame watchdog fires first; which one warns depends on the host's timing, and the receiver's
    // reaction is what is checked.
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from |^Video stream stopped:")));
    Receiver stream(GstReceiverTimings{.rtspTcpTimeout = std::chrono::seconds(1)}, server.uri(), autoReconnect,
                    kShortWatchdogTimeout);
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForState(State::Connecting));
    QVERIFY_TRUE_WAIT(server.connections() == 1, TestTimeout::mediumMs());

    if (autoReconnect) {
        QVERIFY_TRUE_WAIT(server.connections() >= 2, TestTimeout::longMs());
        QVERIFY(stream.errorSpy.isEmpty());
    } else {
        QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::longMs());
        QVERIFY(stream.waitForState(State::Stopped));
        QCOMPARE(server.connections(), 1);
    }
    QVERIFY(!stream.stateSpy.contains(QVariantList{QVariant::fromValue(State::Streaming)}));
}

void GstVideoReceiverReconnectTest::_testRtspUnauthorizedStops()
{
    GSTTEST_SKIP_UNLESS_FACTORIES("rtspsrc");
    GstTest::FakeRtspServer server;
    server.refuseWith(QByteArrayLiteral("401 Unauthorized"));
    QVERIFY(server.listen());

    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from ")));
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Video stream stopped:")));
    Receiver stream(server.uri(QStringLiteral("user:wrong@")), /*autoReconnect=*/true);
    stream.receiver->setActive(true);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();
    QVERIFY2(stream.errorSpy.constFirst().constFirst().toString().contains(QLatin1String("user name or password")),
             qPrintable(stream.errorSpy.constFirst().constFirst().toString()));
    QVERIFY(stream.waitForState(State::Stopped));
    QCOMPARE(stream.receiver->failure().cause, Cause::Unauthorized);
    QCOMPARE(stream.reportedFailure(0), stream.receiver->failure());

    // Not asked again, though autoReconnect is on: a camera may lock an account out over repeated wrong passwords.
    stream.stateSpy.clear();
    QVERIFY_NO_SIGNAL_WAIT(stream.stateSpy, kNoReconnectWindowMs);
    QCOMPARE(server.connections(), 1);
}

void GstVideoReceiverReconnectTest::_testRtspWithoutVideoStreamReconnects()
{
    GSTTEST_SKIP_UNLESS_FACTORIES("rtspsrc");
    // No stream the receiver sets up: rtspsrc reports that as a codec it can't find, which no codec would fix, while a
    // camera that offers its video later would.
    GstTest::FakeRtspServer server(
        QByteArrayLiteral("v=0\r\n"
                          "o=- 0 0 IN IP4 127.0.0.1\r\n"
                          "s=QGC audio-only test\r\n"
                          "c=IN IP4 127.0.0.1\r\n"
                          "t=0 0\r\n"
                          "m=audio 0 RTP/AVP 97\r\n"
                          "a=rtpmap:97 OPUS/48000/2\r\n"
                          "a=control:trackID=0\r\n"));
    QVERIFY(server.listen());

    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from ")));
    Receiver stream(server.uri(), /*autoReconnect=*/true);
    stream.receiver->setActive(true);
    QVERIFY_TRUE_WAIT(server.connections() >= 2, TestTimeout::mediumMs());
    QVERIFY(stream.errorSpy.isEmpty());
    // Not a decoder that is missing either.
    QCOMPARE(stream.receiver->failure().cause, Cause::ConnectFailed);
}

void GstVideoReceiverReconnectTest::_testFailureMessageNamesCause_data()
{
    QTest::addColumn<bool>("rtsp");
    QTest::addColumn<QString>("debug");
    QTest::addColumn<QString>("cause");
    QTest::addColumn<VideoStreamFailure>("failure");

    // The element's error text alone is "Could not get/set settings from/on resource." and "Not found".
    QTest::newRow("udp port in use") << false << QStringLiteral("bind failed") << QStringLiteral("bind failed")
                                     << VideoStreamFailure{.cause = Cause::PortUnavailable};
    QTest::newRow("rtsp path not found") << true << QStringLiteral("Not Found \\(404\\)")
                                         << QStringLiteral("RTSP 404 Not Found")
                                         << VideoStreamFailure{.cause = Cause::NotFound, .rtspStatus = 404};
}

void GstVideoReceiverReconnectTest::_testFailureMessageNamesCause()
{
    QFETCH(bool, rtsp);
    QFETCH(QString, debug);
    QFETCH(QString, cause);
    QFETCH(VideoStreamFailure, failure);

    if (rtsp) {
        GSTTEST_SKIP_UNLESS_FACTORIES("rtspsrc");
    }
    QUdpSocket portBlocker;
    QVERIFY(portBlocker.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    GstTest::FakeRtspServer server;
    server.refuseWith(QByteArrayLiteral("404 Not Found"));
    QVERIFY(server.listen());

    // The log has the element's whole debug string, which spans lines; the user what it says of the cause.
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("(?s)^GStreamer error from .* debug: .*%1").arg(debug)));
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Failed to start|^Video stream stopped:")));
    Receiver stream(rtsp ? server.uri() : loopbackUri(QLatin1StringView("udp265"), portBlocker.localPort()),
                    /*autoReconnect=*/false);
    stream.receiver->setActive(true);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    const QString message = stream.errorSpy.constFirst().constFirst().toString();
    QVERIFY2(message.contains(cause), qPrintable(message));
    QCOMPARE(stream.reportedFailure(0), failure);
    QCOMPARE(stream.receiver->failure(), failure);
}

void GstVideoReceiverReconnectTest::_testListenerFailsForMoreThanItsPort()
{
    // A name that never resolves (RFC 6761): udpsrc fails to start without getting to its port, and posts no error.
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Failed to start")));
    Receiver stream(QStringLiteral("udp://camera.invalid:5600"), /*autoReconnect=*/true);
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForState(State::Reconnecting));
    verifyExpectedLogMessage();
    QCOMPARE(stream.receiver->failure(), VideoStreamFailure{.cause = Cause::ConnectFailed});
}

void GstVideoReceiverReconnectTest::_testUnreachableServerIsTold_data()
{
    QTest::addColumn<QString>("scheme");
    QTest::addColumn<QString>("factory");

    QTest::newRow("rtsp") << QStringLiteral("rtsp") << QStringLiteral("rtspsrc");
    QTest::newRow("mpeg-ts over tcp") << QStringLiteral("tcp") << QStringLiteral("tcpclientsrc");
}

void GstVideoReceiverReconnectTest::_testUnreachableServerIsTold()
{
    QFETCH(QString, scheme);
    QFETCH(QString, factory);

    const QByteArray factoryName = factory.toLatin1();
    GSTTEST_SKIP_UNLESS_FACTORIES(factoryName.constData());
    // A port nobody listens on: one that was free a moment ago.
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const quint16 port = server.serverPort();
    server.close();

    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from |^Failed to start")));
    Receiver stream(QStringLiteral("%1://127.0.0.1:%2/test").arg(scheme).arg(port), /*autoReconnect=*/true);
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForState(State::Reconnecting));
    // Told by the time the state is, though nothing is reported of a stream that reconnects.
    QCOMPARE(stream.receiver->failure(), VideoStreamFailure{.cause = Cause::HostUnreachable});
    QVERIFY(stream.errorSpy.isEmpty());

    // The next attempt keeps it: that one gets no further.
    stream.failureSpy.clear();
    QVERIFY_NO_SIGNAL_WAIT(stream.failureSpy, kNoReconnectWindowMs);
    QCOMPARE(stream.receiver->failure().cause, Cause::HostUnreachable);
}

void GstVideoReceiverReconnectTest::_testSilentServerIsTold()
{
    GSTTEST_SKIP_UNLESS_FACTORIES("tcpclientsrc", "tsdemux");
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    Receiver stream(loopbackUri(QLatin1StringView("tcp"), server.serverPort()), /*autoReconnect=*/true,
                    kShortWatchdogTimeout);
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForState(State::Reconnecting));
    QCOMPARE(stream.receiver->failure().cause, Cause::NoData);
}

void GstVideoReceiverReconnectTest::_testListeningTellsSilenceFromUnrecognizedPackets()
{
    // The camera sends H.265, where the URI says H.264.
    Receiver stream(udpListenUri(), /*autoReconnect=*/true, kShortWatchdogTimeout,
                    QString::fromLatin1(GstTest::kH265Stream));
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg, QRegularExpression(QStringLiteral(".*")));
    stream.receiver->setActive(true);
    QVERIFY(stream.waitForFailure(Cause::NoData));
    QCOMPARE(stream.receiver->state(), State::Connecting);

    QVERIFY2(stream.sender.start(stream.udpPort()), qPrintable(stream.sender.error()));
    QVERIFY(stream.waitForFailure(Cause::UnrecognizedData));
    QVERIFY(stream.framesSent(2 * GstReceiverTest::kFrameRate));
    QCOMPARE(stream.receiver->failure().cause, Cause::UnrecognizedData);
    QCOMPARE(stream.receiver->state(), State::Connecting);

    stream.sender.stop();
    QVERIFY(stream.waitForFailure(Cause::NoData));

    // Stopping the stream leaves nothing to tell.
    stream.receiver->setActive(false);
    QVERIFY(stream.waitForFailure(Cause::None));
    QVERIFY(stream.errorSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testUnrecognizedPacketsAfterVideoAreTold()
{
    // The camera is set to H.265 while its H.264 plays.
    Receiver stream(GstReceiverTimings{.unrecognizedDataDelay = std::chrono::seconds(2)}, udpListenUri(),
                    /*autoReconnect=*/true, kShortWatchdogTimeout);
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg, QRegularExpression(QStringLiteral(".*")));
    QVERIFY(stream.startStreaming());
    stream.sender.stop();
    QVERIFY(stream.waitForFailure(Cause::DataStopped));
    QVERIFY(stream.waitForState(State::Connecting));

    GstTest::FixtureRtpSender h265(QString::fromLatin1(GstTest::kH265Stream));
    stream.failureSpy.clear();
    QVERIFY2(h265.start(stream.udpPort()), qPrintable(h265.error()));
    QVERIFY(stream.waitForFailure(Cause::UnrecognizedData));
    // Not before they have kept coming, and with no other cause in between.
    QCOMPARE(stream.failureCauses(), QList<Cause>({Cause::UnrecognizedData}));
    const qint64 sinceMs = stream.receiver->failure().silentSinceMs;
    QVERIFY(sinceMs > 0);
    QVERIFY((MonotonicClock::nowMs() - sinceMs) >= 2000);

    // Once they end, it is a stream that was cut off again, and its own video settles it.
    h265.stop();
    QVERIFY(stream.waitForFailure(Cause::DataStopped));
    QVERIFY(stream.resumeSending());
    QCOMPARE(stream.receiver->failure().cause, Cause::None);
    QVERIFY(stream.errorSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testStoppedDataIsToldUntilItReturns()
{
    Receiver stream(udpListenUri(), /*autoReconnect=*/true, kShortWatchdogTimeout);
    QVERIFY(stream.startStreaming());
    QCOMPARE(stream.receiver->failure().cause, Cause::None);

    stream.sender.stop();
    QVERIFY(stream.waitForFailure(Cause::DataStopped));
    const qint64 silentSinceMs = stream.receiver->failure().silentSinceMs;
    QVERIFY(silentSinceMs > 0);
    QVERIFY((MonotonicClock::nowMs() - silentSinceMs) >= std::chrono::milliseconds(kShortWatchdogTimeout).count());
    // The next session listens, and hears nothing either: the same interruption, for as long as it lasts.
    stream.failureSpy.clear();
    QVERIFY(stream.waitForState(State::Connecting));
    QVERIFY_NO_SIGNAL_WAIT(stream.failureSpy, kSilentSessionWindowMs);
    QCOMPARE(stream.receiver->failure().cause, Cause::DataStopped);

    // Data settles it without a picture, as when the stream isn't on display.
    QVERIFY(stream.resumeSending());
    QCOMPARE(stream.receiver->failure().cause, Cause::None);
    QVERIFY(!stream.receiver->decoding());

    // Started anew, the stream had no data yet.
    stream.sender.stop();
    QVERIFY(stream.waitForFailure(Cause::DataStopped));
    stream.receiver->restart();
    QVERIFY(stream.waitForFailure(Cause::NoData));
    QVERIFY(stream.errorSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testStoppedInputIsAnAlertUntilItReturns()
{
    // With the app's timeout for UDP, which is the wait for the alert as well: the watchdog tells once it is over.
    Receiver stream(udpListenUri(), /*autoReconnect=*/true,
                    std::chrono::duration_cast<std::chrono::seconds>(VideoAlertJudge::INTERRUPTION_DELAY));
    const JudgedReceiver judge(stream.receiver.get());
    QVERIFY(stream.startStreaming());
    QVERIFY(stream.display());
    QVERIFY(!judge.alert());

    stream.sender.stop();
    QVERIFY_TRUE_WAIT(judge.alert(), TestTimeout::mediumMs());
    QCOMPARE(judge.alert()->code, QStringLiteral("VID-122"));
    QCOMPARE(judge.alert()->ctx.value(QLatin1StringView("had_picture")).toBool(), true);
    QVERIFY((judge.log().now().monoMs - judge.alert()->startMonoMs) >= VideoAlertJudge::INTERRUPTION_DELAY.count());

    // It outlasts the first pictures, and ends once they have kept coming.
    QVERIFY(stream.resumeSending());
    QVERIFY_TRUE_WAIT(stream.receiver->decoding(), TestTimeout::mediumMs());
    QVERIFY(judge.alert());
    QVERIFY_TRUE_WAIT(!judge.alert(), TestTimeout::mediumMs());
    // One event for all of it, of no other kind.
    QCOMPARE(judge.log().events().count(), 1);
    QCOMPARE(judge.log().events().constFirst().endReason, std::optional(AlertEvent::EndReason::Recovered));
}

void GstVideoReceiverReconnectTest::_testEndedStreamIsTold()
{
    Receiver stream(udpListenUri(), /*autoReconnect=*/true);
    QVERIFY(stream.startStreaming());
    QVERIFY(runOnPipeline(stream.receiver.get(), [](GstElement* pipeline) {
        const GStreamer::GstElementPtr source = GstTest::findByFactory(pipeline, "udpsrc");
        (void) gst_element_send_event(source.get(), gst_event_new_eos());
    }));
    QVERIFY(stream.waitForState(State::Reconnecting));
    QCOMPARE(stream.receiver->failure().cause, Cause::StreamEnded);

    // The next session, which hears nothing, doesn't take it for data that stopped.
    stream.failureSpy.clear();
    QVERIFY(stream.waitForState(State::Connecting));
    QVERIFY_NO_SIGNAL_WAIT(stream.failureSpy, kSilentSessionWindowMs);
    QCOMPARE(stream.receiver->failure().cause, Cause::StreamEnded);

    // The sender starts over, and its data settles it.
    stream.sender.stop();
    QVERIFY(stream.resumeSending());
    QCOMPARE(stream.failureCauses(), QList<Cause>({Cause::None}));
    QVERIFY(stream.errorSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testFailureIsToldAheadOfItsEffects_data()
{
    QTest::addColumn<bool>("sourceError");
    QTest::addColumn<bool>("autoReconnect");

    QTest::newRow("silence, reconnecting") << false << true;
    QTest::newRow("silence, giving up") << false << false;
    QTest::newRow("source error, reconnecting") << true << true;
    QTest::newRow("source error, giving up") << true << false;
}

void GstVideoReceiverReconnectTest::_testFailureIsToldAheadOfItsEffects()
{
    QFETCH(bool, sourceError);
    QFETCH(bool, autoReconnect);

    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^GStreamer error from |^Video stream stopped:")));
    Receiver stream(udpListenUri(), autoReconnect, kShortWatchdogTimeout);
    QVERIFY(stream.startStreaming());
    QVERIFY(stream.display());

    // What a follower of either signal reads as it is told.
    QList<Cause> atDecodingEnd;
    QList<std::pair<State, Cause>> atState;
    const VideoReceiver* const receiver = stream.receiver.get();
    (void) connect(receiver, &VideoReceiver::decodingChanged, this, [&atDecodingEnd, receiver](bool decoding) {
        if (!decoding) {
            atDecodingEnd.append(receiver->failure().cause);
        }
    });
    (void) connect(receiver, &VideoReceiver::stateChanged, this,
                   [&atState, receiver](State state) { atState.append({state, receiver->failure().cause}); });
    const auto disconnectFollowers = qScopeGuard([this, receiver] { (void) receiver->disconnect(this); });

    if (sourceError) {
        QVERIFY(stream.postError("udpsrc", GST_RESOURCE_ERROR, GST_RESOURCE_ERROR_READ, "injected source failure"));
    } else {
        stream.sender.stop();
    }
    const State failed = autoReconnect ? State::Reconnecting : State::Stopped;
    QVERIFY_TRUE_WAIT(!atState.isEmpty() && !atDecodingEnd.isEmpty(), TestTimeout::mediumMs());
    QCOMPARE(atDecodingEnd, QList<Cause>({Cause::DataStopped}));
    QCOMPARE(atState.constFirst(), std::pair(failed, Cause::DataStopped));

    // Started anew, also once it has given up, the stream has failed at nothing by the time it connects.
    atState.clear();
    stream.receiver->restart();
    QVERIFY_TRUE_WAIT(!atState.isEmpty() && (atState.constLast().first == State::Connecting), TestTimeout::mediumMs());
    QCOMPARE(atState.constLast().second, Cause::None);

    // Stopped, it is told as stopped with nothing left of a failure.
    atState.clear();
    stream.receiver->setActive(false);
    QVERIFY_TRUE_WAIT(!atState.isEmpty() && (atState.constLast().first == State::Stopped), TestTimeout::mediumMs());
    QCOMPARE(atState.constLast().second, Cause::None);
}

void GstVideoReceiverReconnectTest::_testStoppingAStreamThatGaveUpClearsItsFailure()
{
    Receiver stream(udpListenUri(), /*autoReconnect=*/false, kShortWatchdogTimeout);
    ignoreLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QStringLiteral("^Video stream stopped:")));
    QVERIFY(stream.startStreaming());
    stream.sender.stop();
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    QCOMPARE(stream.receiver->state(), State::Stopped);
    QCOMPARE(stream.receiver->failure().cause, Cause::DataStopped);

    // Stopped already: no state is told ahead of the failure that goes.
    stream.stateSpy.clear();
    stream.receiver->setActive(false);
    QVERIFY(stream.waitForFailure(Cause::None));
    QVERIFY(stream.stateSpy.isEmpty());
}

void GstVideoReceiverReconnectTest::_testStuckWorkerIsReported()
{
    const QRegularExpression stuckWarning(QString::fromLatin1(kStuckWorkerWarning));
    Receiver stream;
    QVERIFY(stream.startStreaming());
    QVERIFY(stream.display());

    // A decoder that doesn't return holds its streaming thread, and with it the worker that stops the pipeline.
    auto gate = std::make_shared<Gate>();
    // After the receiver, so that a failed check lets the worker go before the receiver waits for it.
    const auto openGate = qScopeGuard([&gate] { gate->release(); });
    QVERIFY(stream.blockDecoder(gate));

    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg, stuckWarning);
    stream.receiver->restart();
    // Not before: only a worker that is held may run nothing for intervals this short.
    stream.receiver->setHeartbeatInterval(kHeldWorkerHeartbeat);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    const QString message = stream.errorSpy.constFirst().constFirst().toString();
    QVERIFY2(message.contains(QStringLiteral("stopped responding")), qPrintable(message));
    // The frozen picture goes, as that of a stream that gave up.
    QCOMPARE(stream.receiver->state(), State::Stopped);
    QVERIFY(!stream.receiver->decoding());
    // Once, for as long as the worker is stuck.
    QVERIFY_NO_SIGNAL_WAIT(stream.errorSpy, kRepeatedReportWindowMs);

    // The decoder returns after all: the worker restarts the stream, and the receiver follows it again.
    stream.receiver->setHeartbeatInterval(GstVideoReceiver::kHeartbeatInterval);
    gate->release();
    QVERIFY(stream.resumeSending());
    QVERIFY_TRUE_WAIT(stream.receiver->decoding(), TestTimeout::mediumMs());
    QCOMPARE(stream.errorSpy.count(), 1);

    // Stuck once more, now stopping a stream that is no longer wanted: reported again.
    gate = std::make_shared<Gate>();
    QVERIFY(stream.blockDecoder(gate));
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg, stuckWarning);
    stream.receiver->setActive(false);
    stream.receiver->setHeartbeatInterval(kHeldWorkerHeartbeat);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 2, TestTimeout::mediumMs());
    verifyExpectedLogMessage();
    QVERIFY_TRUE_WAIT(!stream.receiver->decoding(), TestTimeout::mediumMs());

    // The worker gets to its requests again, and stops when the receiver goes.
    gate->release();
    bool stopped = false;
    QVERIFY(runOnPipeline(stream.receiver.get(), [&stopped](GstElement* pipeline) { stopped = !pipeline; }));
    QVERIFY(stopped);
    QCOMPARE(stream.errorSpy.count(), 2);
}

void GstVideoReceiverReconnectTest::_testStuckWorkerKeepsMovingPicture()
{
    // Reconnects, so that the worker, once it is let go, doesn't give up on the stream this test stops.
    Receiver stream(udpListenUri(), /*autoReconnect=*/true);
    QVERIFY(stream.startStreaming());
    QVERIFY(stream.display());

    // Stuck elsewhere than in the display, as behind a recorder that doesn't return from a write to a hung network
    // mount: the pipeline goes on decoding without its worker.
    const auto gate = std::make_shared<Gate>();
    const auto openGate = qScopeGuard([gate] { gate->release(); });
    holdWorker(stream.receiver.get(), gate);
    expectLogMessage("Video.GStreamer.GstVideoReceiver", QtWarningMsg,
                     QRegularExpression(QString::fromLatin1(kStuckWorkerWarning)));
    stream.receiver->setHeartbeatInterval(kHeldWorkerHeartbeat);
    QVERIFY_SIGNAL_COUNT_WAIT(stream.errorSpy, 1, TestTimeout::mediumMs());
    verifyExpectedLogMessage();

    // The user is told, and keeps the picture while its frames arrive. On a busy machine not at once: a check of the
    // worker that no frame came before takes the picture away until one does.
    QVERIFY_TRUE_WAIT(stream.receiver->streaming() && stream.receiver->decoding(), TestTimeout::mediumMs());

    // Nothing reconnects a stream whose worker is stuck: the last frame of one that stops is not left up as its
    // picture.
    stream.sender.stop();
    QVERIFY_TRUE_WAIT(!stream.receiver->streaming() && !stream.receiver->decoding(), TestTimeout::mediumMs());
    QCOMPARE(stream.errorSpy.count(), 1);
}

void GstVideoReceiverReconnectTest::_testBusyWorkerIsNotReported()
{
    Receiver stream;
    QVERIFY(stream.startStreaming());

    // Behind with a row of tasks that each take three checks, as stopping and connecting again to a host that answers
    // late does: twice as long in all as a stuck worker is given, and more of them than it takes their checks without
    // a task run to add up to a report.
    const std::array gates{std::make_shared<Gate>(), std::make_shared<Gate>(), std::make_shared<Gate>(),
                           std::make_shared<Gate>()};
    const auto openGates = qScopeGuard([&gates] {
        for (const std::shared_ptr<Gate>& gate : gates) {
            gate->release();
        }
    });
    for (const std::shared_ptr<Gate>& gate : gates) {
        holdWorker(stream.receiver.get(), gate);
    }

    for (const std::shared_ptr<Gate>& gate : gates) {
        // The worker is through with the task before, and no check ran meanwhile.
        QVERIFY(gate->waitUntilReached(TestTimeout::mediumDuration()));
        // Starts the interval over, so the window ends as far from a check as it can.
        stream.receiver->setHeartbeatInterval(kHeldWorkerHeartbeat);
        QVERIFY_NO_SIGNAL_WAIT(stream.errorSpy, kBusyWorkerWindowMs);
        gate->release();
    }
    QVERIFY(runOnPipeline(stream.receiver.get(), [](GstElement* /*pipeline*/) {}));
    QCOMPARE(stream.receiver->state(), State::Streaming);
}

UT_REGISTER_TEST(GstVideoReceiverReconnectTest, TestLabel::Integration)

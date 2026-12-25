#include "VideoAlertJudgeTest.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

#include "AlertEventLog.h"
#include "VideoAlertJudge.h"

namespace {

using JudgeCause = VideoStreamFailure::Cause;
using JudgeEndReason = AlertEvent::EndReason;
using JudgeEventState = AlertEvent::State;
using JudgeStreamState = VideoReceiver::State;
using JudgeTransport = VideoStreamUri::Transport;

constexpr qint64 JUDGE_TICK_MS = 500;

/// A judge of a stream on display, on clocks that only move when told to
struct JudgeBench
{
    qint64 monoMs = 7'000'000;
    QDateTime utc = QDateTime::fromString(QStringLiteral("2026-12-23T08:00:00.000Z"), Qt::ISODateWithMs);
    AlertEventLog log{AlertEventLog::Clock{
        .monotonicMs = [this] { return monoMs; },
        .utc = [this] { return utc; },
        .earliestUtc = {},
    }};
    VideoAlertJudge judge{log, QStringLiteral("primary")};
    VideoAlertJudge::Observation stream{
        .source = QStringLiteral("udp://user:secret@192.0.2.7:5600"),
        .wanted = true,
        .displayed = true,
        .state = JudgeStreamState::Connecting,
        .transport = JudgeTransport::RtpUdpH264,
    };
    /// Frames come at each tick. The receiver may not have noticed yet that they don't.
    bool arriving = false;

    JudgeBench() { judge.update(stream); }

    void run(qint64 ms)
    {
        for (qint64 passed = 0; passed < ms; passed += JUDGE_TICK_MS) {
            monoMs += JUDGE_TICK_MS;
            utc = utc.addMSecs(JUDGE_TICK_MS);
            if (arriving) {
                noteFrame();
            }
            judge.update(stream);
        }
    }

    void noteFrame()
    {
        const auto note = [this](std::optional<VideoFrameRun>& run) {
            const bool goesOn = run && ((monoMs - run->lastMs) <= VideoFrameRun::MAX_GAP_MS);
            run = {.beganMs = goesOn ? run->beganMs : monoMs, .lastMs = monoMs};
        };
        note(stream.arrival.data);
        if (stream.displayed) {
            note(stream.arrival.pictures);
        }
    }

    void fail(JudgeCause cause, JudgeStreamState state = JudgeStreamState::Reconnecting, qint64 silentMs = 0)
    {
        arriving = false;
        stream.failure = {.cause = cause, .silentSinceMs = (silentMs > 0) ? (monoMs - silentMs) : 0};
        stream.decoding = false;
        stream.state = state;
        judge.update(stream);
    }

    void play()
    {
        arriving = true;
        noteFrame();
        stream.failure = {};
        stream.decoding = stream.displayed;
        stream.state = JudgeStreamState::Streaming;
        judge.update(stream);
    }

    QString code() const { return judge.alert() ? judge.alert()->code : QString(); }
};

}  // namespace

void VideoAlertJudgeTest::_testCodeAndDelay_data()
{
    QTest::addColumn<int>("cause");
    QTest::addColumn<QString>("code");
    QTest::addColumn<qint64>("delayMs");

    const auto row = [](JudgeCause cause, const char* code, qint64 delayMs) {
        QTest::addRow("%s after %lld ms, cause %d", code, delayMs, static_cast<int>(cause))
            << static_cast<int>(cause) << QString::fromLatin1(code) << delayMs;
    };
    row(JudgeCause::ConnectFailed, "VID-110", 10000);
    row(JudgeCause::HostUnreachable, "VID-111", 10000);
    row(JudgeCause::Unauthorized, "VID-112", 0);
    row(JudgeCause::NotFound, "VID-113", 10000);
    row(JudgeCause::PortUnavailable, "VID-114", 10000);
    row(JudgeCause::NoData, "VID-121", 10000);
    row(JudgeCause::DataStopped, "VID-122", 3000);
    row(JudgeCause::StreamEnded, "VID-122", 3000);
    row(JudgeCause::DecodeFailed, "VID-130", 6000);
    row(JudgeCause::NoDecoder, "VID-131", 0);
    row(JudgeCause::DecoderStalled, "VID-132", 0);
    row(JudgeCause::UnrecognizedData, "VID-133", 10000);
}

void VideoAlertJudgeTest::_testCodeAndDelay()
{
    QFETCH(int, cause);
    QFETCH(QString, code);
    QFETCH(qint64, delayMs);

    JudgeBench bench;
    bench.fail(static_cast<JudgeCause>(cause), JudgeStreamState::Connecting);
    if (delayMs > 0) {
        bench.run(delayMs - JUDGE_TICK_MS);
        QCOMPARE(bench.code(), QString());
        bench.run(JUDGE_TICK_MS);
    }
    QCOMPARE(bench.code(), code);
    QCOMPARE(bench.judge.alert()->startMonoMs, 0);
    QCOMPARE(bench.judge.alert()->severity, AlertEvent::Severity::Warning);

    bench.run(60000);
    QCOMPARE(bench.log.events().size(), 1);
}

void VideoAlertJudgeTest::_testWatchdogHasWaitedAlready()
{
    JudgeBench bench;
    bench.play();
    bench.run(20000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3400);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    QCOMPARE(bench.judge.alert()->startMonoMs, 20000 - 3400);
    QCOMPARE(bench.judge.alert()->startUtc, bench.utc.addMSecs(-3400));

    // An RTSP server that takes the connection and sends nothing: told 13 s after connecting to it
    JudgeBench silent;
    silent.run(13000);
    silent.fail(JudgeCause::NoData, JudgeStreamState::Reconnecting, 13000);
    QCOMPARE(silent.code(), QStringLiteral("VID-121"));
    QCOMPARE(silent.judge.alert()->startMonoMs, 0);
}

void VideoAlertJudgeTest::_testHaltedStreamAlertsAtOnce()
{
    // The first try failed before the state changed, and another one follows
    JudgeBench bench;
    bench.fail(JudgeCause::PortUnavailable, JudgeStreamState::Stopped);
    bench.run(9000);
    QVERIFY(!bench.judge.alert());

    bench.stream.gaveUp = true;
    bench.judge.update(bench.stream);
    QCOMPARE(bench.code(), QStringLiteral("VID-114"));
}

void VideoAlertJudgeTest::_testQuickReturnIsNoAlert()
{
    JudgeBench bench;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::StreamEnded);
    bench.run(1000);
    bench.play();
    bench.run(30000);
    QCOMPARE(bench.log.events().size(), 0);

    // Data is back in time, and its picture a little later than that
    bench.fail(JudgeCause::StreamEnded);
    bench.run(2500);
    bench.stream.failure = {};
    bench.stream.state = JudgeStreamState::Streaming;
    bench.run(1000);
    bench.play();
    bench.run(30000);
    QCOMPARE(bench.log.events().size(), 0);
}

void VideoAlertJudgeTest::_testReconnectingKeepsTheTime()
{
    JudgeBench bench;
    bench.fail(JudgeCause::HostUnreachable);
    for (int attempt = 0; attempt < 4; attempt++) {
        bench.run(1500);
        bench.stream.state = JudgeStreamState::Connecting;
        bench.run(500);
        bench.fail((attempt % 2) ? JudgeCause::HostUnreachable : JudgeCause::ConnectFailed);
    }
    QCOMPARE(bench.code(), QString());
    bench.run(2000);
    // The attempts that tell less don't take back what is known
    QCOMPARE(bench.code(), QStringLiteral("VID-111"));
    QCOMPARE(bench.judge.alert()->startMonoMs, 0);
}

void VideoAlertJudgeTest::_testRecoveryTakesSteadyPicture()
{
    JudgeBench bench;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.run(4000);

    bench.play();
    bench.run(1500);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.run(1000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));

    const qint64 returnedMs = bench.log.now().monoMs;
    bench.play();
    bench.run(1500);
    QVERIFY(bench.judge.alert());
    bench.run(500);
    QVERIFY(!bench.judge.alert());
    QCOMPARE(bench.log.events().size(), 1);
    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.endReason.value(), JudgeEndReason::Recovered);
    QCOMPARE(event.count, 1);
    // It ended when the picture came back, not once that was certain
    QCOMPARE(event.durationMs.value(), returnedMs - event.startMonoMs);
}

void VideoAlertJudgeTest::_testBriefReturnIsNoRecovery_data()
{
    QTest::addColumn<bool>("displayed");

    QTest::newRow("pictures") << true;
    QTest::newRow("data in the background") << false;
}

void VideoAlertJudgeTest::_testBriefReturnIsNoRecovery()
{
    QFETCH(bool, displayed);

    JudgeBench bench;
    bench.stream.displayed = displayed;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.run(2000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));

    // Half a second of frames, then none: the watchdog takes 3 s to tell
    bench.play();
    bench.run(500);
    bench.arriving = false;
    bench.run(3000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    QCOMPARE(bench.log.events().size(), 1);
    QCOMPARE(bench.log.events().constFirst().count, 1);

    bench.play();
    bench.run(2000);
    QVERIFY(!bench.judge.alert());
}

void VideoAlertJudgeTest::_testInterruptionsDoNotAddUp()
{
    for (const bool displayed : {true, false}) {
        JudgeBench bench;
        bench.stream.displayed = displayed;
        bench.play();
        bench.run(5000);
        for (int i = 0; i < 5; i++) {
            bench.fail(JudgeCause::StreamEnded);
            bench.run(2500);
            bench.play();
            bench.run(1000);
        }
        QCOMPARE(bench.log.events().size(), 0);

        bench.fail(JudgeCause::StreamEnded);
        const qint64 endedMs = bench.log.now().monoMs;
        bench.run(3000);
        QCOMPARE(bench.code(), QStringLiteral("VID-122"));
        QCOMPARE(bench.judge.alert()->startMonoMs, endedMs);
    }
}

void VideoAlertJudgeTest::_testClockSetDuringTheSilence()
{
    for (const JudgeCause cause : {JudgeCause::DataStopped, JudgeCause::DecoderStalled}) {
        JudgeBench bench;
        bench.play();
        bench.run(20000);
        const QDateTime stoppedUtc = bench.utc;
        bench.arriving = false;
        bench.run(1000);
        bench.utc = bench.utc.addSecs(3600);
        bench.run(5000);
        bench.fail(cause, JudgeStreamState::Streaming, 6000);

        QVERIFY(bench.judge.alert());
        QCOMPARE(bench.judge.alert()->startMonoMs, 20000);
        QCOMPARE(bench.judge.alert()->startUtc, stoppedUtc);
        QCOMPARE(bench.judge.alert()->raisedUtc, bench.utc);
        QVERIFY(bench.judge.alert()->clockJumped);
    }
}

void VideoAlertJudgeTest::_testLateReportKeepsTheBeginning()
{
    for (const JudgeCause cause : {JudgeCause::DataStopped, JudgeCause::DecoderStalled}) {
        JudgeBench bench;
        bench.play();
        bench.run(20000);
        const qint64 lastFrameMs = bench.monoMs;
        const QDateTime lastFrameUtc = bench.utc;
        bench.arriving = false;
        bench.run(6000);

        // The watchdog told now, which arrives 700 ms later
        bench.monoMs += 700;
        bench.utc = bench.utc.addMSecs(700);
        bench.stream.failure = {.cause = cause, .silentSinceMs = lastFrameMs};
        bench.stream.decoding = false;
        bench.judge.update(bench.stream);

        QVERIFY(bench.judge.alert());
        QCOMPARE(bench.judge.alert()->startMonoMs, 20000);
        QCOMPARE(bench.judge.alert()->startUtc, lastFrameUtc);
        QCOMPARE(bench.judge.alert()->raisedUtc, bench.utc);
    }
}

void VideoAlertJudgeTest::_testDecoderGetsTimeWhenShownAgain()
{
    // The receiver keeps telling the old failure until a picture comes
    for (const JudgeCause cause : {JudgeCause::NoDecoder, JudgeCause::DecoderStalled}) {
        JudgeBench bench;
        bench.play();
        bench.run(10000);
        bench.fail(cause, JudgeStreamState::Streaming, 6000);
        QVERIFY(bench.judge.alert());
        bench.stream.displayed = false;
        bench.run(20000);

        const qint64 shownMs = bench.log.now().monoMs;
        bench.stream.displayed = true;
        bench.judge.update(bench.stream);
        bench.run(5500);
        QVERIFY(!bench.judge.alert());
        bench.run(500);
        QVERIFY(bench.judge.alert());
        QCOMPARE(bench.judge.alert()->startMonoMs, shownMs);
        QCOMPARE(bench.log.events().size(), 2);
    }
}

void VideoAlertJudgeTest::_testDecoderFailingAnewAlertsAtOnce()
{
    JudgeBench bench;
    bench.play();
    bench.run(10000);
    bench.fail(JudgeCause::NoDecoder, JudgeStreamState::Streaming);
    bench.stream.displayed = false;
    bench.run(5000);

    // Shown before the receiver took the old failure back, then told the same of the new decoder
    bench.stream.displayed = true;
    bench.run(500);
    QVERIFY(!bench.judge.alert());
    bench.stream.failure = {};
    bench.judge.update(bench.stream);
    bench.fail(JudgeCause::NoDecoder, JudgeStreamState::Streaming);
    QCOMPARE(bench.code(), QStringLiteral("VID-131"));
    QCOMPARE(bench.log.events().size(), 2);
}

void VideoAlertJudgeTest::_testDataAndPicturesDoNotAddUp()
{
    JudgeBench bench;
    bench.stream.displayed = false;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.run(2000);
    bench.play();
    bench.run(1500);

    const qint64 shownMs = bench.log.now().monoMs;
    bench.stream.displayed = true;
    bench.play();
    bench.run(1500);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    bench.run(500);
    QVERIFY(!bench.judge.alert());
    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.startMonoMs + event.durationMs.value(), shownMs);

    // The other way round, though the data never paused
    bench.fail(JudgeCause::DecodeFailed, JudgeStreamState::Streaming);
    bench.run(7000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.play();
    bench.run(1500);
    bench.stream.displayed = false;
    bench.play();
    bench.run(1500);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    bench.run(500);
    QVERIFY(!bench.judge.alert());
}

void VideoAlertJudgeTest::_testCauseChange()
{
    // The whole RTSP server goes: no data first, then no connection
    JudgeBench bench;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 8000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    bench.run(1000);
    const qint64 changedMs = bench.log.now().monoMs;
    bench.fail(JudgeCause::HostUnreachable);
    // The old cause no longer holds, and the new one has to last first
    QCOMPARE(bench.code(), QString());
    QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Superseded);
    QCOMPARE(bench.log.events().constFirst().startMonoMs + bench.log.events().constFirst().durationMs.value(),
             changedMs);
    bench.run(9500);
    QCOMPARE(bench.code(), QString());
    QCOMPARE(bench.log.events().size(), 1);
    bench.run(500);
    QCOMPARE(bench.code(), QStringLiteral("VID-111"));
    QCOMPARE(bench.judge.alert()->startMonoMs, changedMs);
    QCOMPARE(bench.log.events().size(), 2);
    QVERIFY(bench.log.events().constFirst().id != bench.log.events().constLast().id);
}

void VideoAlertJudgeTest::_testUnrecognizedPacketsWithGaps()
{
    JudgeBench bench;
    for (int second = 0; second < 12; second++) {
        bench.fail((second % 3) ? JudgeCause::NoData : JudgeCause::UnrecognizedData, JudgeStreamState::Connecting);
        bench.run(1000);
        QCOMPARE(bench.code(), (second < 9) ? QString() : QStringLiteral("VID-133"));
    }
    QCOMPARE(bench.log.events().size(), 1);
    QCOMPARE(bench.judge.alert()->startMonoMs, 0);
}

void VideoAlertJudgeTest::_testUnrecognizedPacketsThatEnd()
{
    // Stray packets at first, none in the last three seconds: nobody sends
    JudgeBench bench;
    bench.fail(JudgeCause::UnrecognizedData, JudgeStreamState::Connecting);
    bench.run(2000);
    bench.fail(JudgeCause::NoData, JudgeStreamState::Connecting);
    bench.run(7500);
    QCOMPARE(bench.code(), QString());
    bench.run(500);
    QCOMPARE(bench.code(), QStringLiteral("VID-121"));
}

void VideoAlertJudgeTest::_testUnrecognizedPacketsAfterVideo()
{
    JudgeBench bench;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    bench.run(10000);
    // The receiver has waited already: one alert follows the other, with no time without any
    bench.fail(JudgeCause::UnrecognizedData, JudgeStreamState::Connecting, 10000);
    QCOMPARE(bench.code(), QStringLiteral("VID-133"));
    QCOMPARE(bench.log.events().size(), 2);
    QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Superseded);
}

void VideoAlertJudgeTest::_testExclusions_data()
{
    QTest::addColumn<bool>("raised");

    QTest::newRow("before the alert") << false;
    QTest::newRow("during the alert") << true;
}

void VideoAlertJudgeTest::_testExclusions()
{
    QFETCH(bool, raised);

    JudgeBench bench;
    bench.fail(JudgeCause::NoData, JudgeStreamState::Connecting);
    bench.run(raised ? 12000 : 9000);
    QCOMPARE(!bench.code().isEmpty(), raised);

    bench.stream.wanted = false;
    bench.run(30000);
    QVERIFY(!bench.judge.alert());
    QCOMPARE(bench.log.events().size(), raised ? 1 : 0);
    if (raised) {
        QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Excluded);
    }

    // Started again, the stream gets its whole time again
    bench.stream.wanted = true;
    bench.run(9500);
    QVERIFY(!bench.judge.alert());
}

void VideoAlertJudgeTest::_testBackgroundDropsDecoderAlertsOnly()
{
    for (const JudgeCause cause : {JudgeCause::NoDecoder, JudgeCause::DecoderStalled, JudgeCause::DecodeFailed}) {
        JudgeBench bench;
        bench.fail(cause, JudgeStreamState::Streaming);
        bench.run(7000);
        QVERIFY(bench.judge.alert());
        bench.stream.displayed = false;
        bench.run(30000);
        QCOMPARE(bench.log.events().size(), 1);
        QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Excluded);
    }

    JudgeBench bench;
    bench.stream.displayed = false;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.run(5000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    // Nothing is decoded in the background: the data tells
    bench.play();
    bench.run(2000);
    QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Recovered);

    JudgeBench unrecognized;
    unrecognized.stream.displayed = false;
    unrecognized.fail(JudgeCause::UnrecognizedData, JudgeStreamState::Connecting);
    unrecognized.run(12000);
    QCOMPARE(unrecognized.code(), QStringLiteral("VID-133"));
}

void VideoAlertJudgeTest::_testRepeatedInterruptionsAreOneEvent()
{
    JudgeBench bench;
    bench.play();
    bench.run(10000);
    for (int i = 0; i < 5; i++) {
        bench.stream.state = JudgeStreamState::Streaming;
        bench.run(3000);
        bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
        QVERIFY(bench.judge.alert());
        bench.run(1000);
        bench.play();
        bench.run(4000);
        QVERIFY(!bench.judge.alert());
    }
    QCOMPARE(bench.log.events().size(), 1);
    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.count, 5);
    QCOMPARE(event.state, JudgeEventState::Closed);
    // From the first interruption to the last return, 8 s apart each
    QCOMPARE(event.durationMs.value(), 4 * 8000 + 4000);
}

void VideoAlertJudgeTest::_testSourceChangeEndsEvent()
{
    JudgeBench bench;
    bench.fail(JudgeCause::NoData, JudgeStreamState::Connecting);
    bench.run(10000);
    QVERIFY(bench.judge.alert());

    bench.stream.source = QStringLiteral("rtsp://192.0.2.8/main");
    bench.stream.transport = JudgeTransport::Rtsp;
    bench.stream.failure = {};
    bench.run(500);
    QVERIFY(!bench.judge.alert());
    QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Excluded);
}

void VideoAlertJudgeTest::_testNewSourceKeepsOldEventClosed()
{
    JudgeBench bench;
    bench.play();
    bench.run(5000);
    bench.fail(JudgeCause::DataStopped, JudgeStreamState::Reconnecting, 3000);
    bench.play();
    bench.run(2000);
    QCOMPARE(bench.log.events().constFirst().endReason.value(), JudgeEndReason::Recovered);

    // The same cause within the reopening window, but of another stream
    bench.stream.source = QStringLiteral("rtsp://192.0.2.8/main");
    bench.fail(JudgeCause::StreamEnded);
    bench.run(3000);
    QCOMPARE(bench.code(), QStringLiteral("VID-122"));
    QCOMPARE(bench.log.events().size(), 2);
    QCOMPARE(bench.log.events().constFirst().count, 1);
    QCOMPARE(bench.log.events().constFirst().state, JudgeEventState::Closed);
}

void VideoAlertJudgeTest::_testContextHoldsNoAddress()
{
    JudgeBench bench;
    bench.stream.source = QStringLiteral("rtsp://user:secret@192.0.2.7:8554/main");
    bench.stream.transport = JudgeTransport::Rtsp;
    bench.play();
    bench.run(1000);
    bench.stream.failure = {.cause = JudgeCause::NotFound, .rtspStatus = 404};
    bench.stream.decoding = false;
    bench.stream.state = JudgeStreamState::Reconnecting;
    bench.run(11000);

    QCOMPARE(bench.code(), QStringLiteral("VID-113"));
    const QJsonObject event = bench.judge.alert()->toJson();
    const QJsonObject expected{
        {QStringLiteral("role"), QStringLiteral("primary")},
        {QStringLiteral("transport"), QStringLiteral("rtsp")},
        {QStringLiteral("backend"), QStringLiteral("gstreamer")},
        {QStringLiteral("had_picture"), true},
        {QStringLiteral("rtsp_status"), 404},
    };
    QCOMPARE(event.value(QStringLiteral("ctx")).toObject(), expected);
    const QByteArray json = QJsonDocument(event).toJson();
    for (const char* const part : {"192.0.2.7", "secret", "user", "8554", "main"}) {
        QVERIFY2(!json.contains(part), part);
    }
}

UT_REGISTER_TEST_LIGHTWEIGHT(VideoAlertJudgeTest, TestLabel::Unit)

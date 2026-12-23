#include "AlertEventLogTest.h"

#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include "AlertEventLog.h"

namespace {

using AlertEndReason = AlertEvent::EndReason;
using AlertState = AlertEvent::State;

const QString ALERT_VIDEO = QStringLiteral("VID");
const QString ALERT_STREAM = QStringLiteral("rtsp://user:secret@192.0.2.7/main");

/// A log on clocks that only move when told to. The program starts at 2026-12-23T08:00:00.000Z.
struct AlertLogBench
{
    qint64 monoMs = 5'000'000;
    QDateTime utc = QDateTime::fromString(QStringLiteral("2026-12-23T08:00:00.000Z"), Qt::ISODateWithMs);
    AlertEventLog log{AlertEventLog::Clock{
        .monotonicMs = [this] { return monoMs; },
        .utc = [this] { return utc; },
        .earliestUtc = QDateTime::fromString(QStringLiteral("2026-12-01T00:00:00Z"), Qt::ISODate),
    }};

    void advance(qint64 ms)
    {
        monoMs += ms;
        utc = utc.addMSecs(ms);
    }

    /// Raises @a code for a condition that begins now and becomes an alert after @a delayMs
    QString raise(const QString& code, qint64 delayMs = 3000, const QString& subject = ALERT_STREAM)
    {
        const AlertEventLog::Moment began = log.now();
        advance(delayMs);
        return log.raise({.subject = subject, .code = code, .began = began});
    }

    bool recover() { return log.end(ALERT_STREAM, ALERT_VIDEO, AlertEndReason::Recovered, log.now()); }
};

}  // namespace

void AlertEventLogTest::_testBuildDateIsKnown()
{
    // Without it, a wrong system time would be recorded as if it were right
    QVERIFY(AlertEventLog::buildDate().isValid());
    const AlertEventLog log;
    QVERIFY(log.now().utc.isValid());
}

void AlertEventLogTest::_testIds()
{
    AlertLogBench bench;
    QCOMPARE(bench.log.events().size(), 0);

    const QRegularExpression format(
        QRegularExpression::anchoredPattern(QStringLiteral("(E-[0-9A-HJKMNP-TV-Z]{6})-([0-9]{4,10})")));
    const AlertEventLog::Alert alert{
        .subject = ALERT_STREAM, .code = QStringLiteral("ARM-120"), .began = bench.log.now()};
    const QRegularExpressionMatch first = format.match(bench.log.recordInstant(alert));
    QVERIFY(first.hasMatch());
    QCOMPARE(first.captured(2), QStringLiteral("0001"));

    for (int i = 2; i < 10000; i++) {
        (void) bench.log.recordInstant(alert);
    }
    QCOMPARE(bench.log.events().last().id, first.captured(1) + QStringLiteral("-9999"));
    QCOMPARE(bench.log.recordInstant(alert), first.captured(1) + QStringLiteral("-10000"));

    // Another program run gets another session. 20 equal ones in a row can't happen by chance.
    QSet<QString> sessions;
    for (int i = 0; i < 20; i++) {
        AlertLogBench other;
        sessions.insert(format.match(other.raise(QStringLiteral("VID-121"))).captured(1));
    }
    QVERIFY(sessions.size() > 1);
}

void AlertEventLogTest::_testOpenEventJson()
{
    AlertLogBench bench;
    bench.advance(412300);
    const AlertEventLog::Moment began = bench.log.now();
    bench.advance(3287);
    const QJsonObject ctx{{QStringLiteral("role"), QStringLiteral("primary")}};
    const QString id = bench.log.raise({.subject = ALERT_STREAM,
                                        .code = QStringLiteral("VID-122"),
                                        .severity = AlertEvent::Severity::Critical,
                                        .ctx = ctx,
                                        .began = began});

    const QJsonObject expected{
        {QStringLiteral("schema"), 1},
        {QStringLiteral("id"), id},
        {QStringLiteral("code"), QStringLiteral("VID-122")},
        {QStringLiteral("state"), QStringLiteral("open")},
        {QStringLiteral("end_reason"), QJsonValue::Null},
        {QStringLiteral("severity"), QStringLiteral("critical")},
        {QStringLiteral("start_utc"), QStringLiteral("2026-12-23T08:06:52.300Z")},
        {QStringLiteral("raised_utc"), QStringLiteral("2026-12-23T08:06:55.587Z")},
        {QStringLiteral("end_utc"), QJsonValue::Null},
        {QStringLiteral("start_mono_ms"), 412300},
        {QStringLiteral("duration_ms"), QJsonValue::Null},
        {QStringLiteral("clock_jumped"), false},
        {QStringLiteral("count"), 1},
        {QStringLiteral("ctx"), ctx},
    };
    // Equality also proves the subject, which can hold an address, is nowhere in the event
    QCOMPARE(bench.log.events().constFirst().toJson(), expected);
}

void AlertEventLogTest::_testRecoveredEventJson()
{
    AlertLogBench bench;
    (void) bench.raise(QStringLiteral("VID-122"), 3000);
    bench.advance(18000);
    const AlertEventLog::Moment pictureBack = bench.log.now();
    bench.advance(2000);
    QVERIFY(bench.log.end(ALERT_STREAM, ALERT_VIDEO, AlertEndReason::Recovered, pictureBack));

    // The 2 s that confirm the recovery are not part of the event
    const QJsonObject json = bench.log.events().constFirst().toJson();
    QCOMPARE(json.value(QStringLiteral("state")).toString(), QStringLiteral("closed"));
    QCOMPARE(json.value(QStringLiteral("end_reason")).toString(), QStringLiteral("recovered"));
    QCOMPARE(json.value(QStringLiteral("end_utc")).toString(), QStringLiteral("2026-12-23T08:00:21.000Z"));
    QCOMPARE(json.value(QStringLiteral("duration_ms")).toInteger(), 21000);

    QVERIFY(!bench.log.openEvent(ALERT_STREAM, ALERT_VIDEO));
    QVERIFY(!bench.recover());
}

void AlertEventLogTest::_testDetailChangeKeepsEvent()
{
    AlertLogBench bench;
    const QString id = bench.raise(QStringLiteral("VID-110"));
    const AlertEvent before = bench.log.events().constFirst();
    QCOMPARE(bench.raise(QStringLiteral("VID-113")), id);

    QCOMPARE(bench.log.events().size(), 1);
    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.code, QStringLiteral("VID-113"));
    QCOMPARE(event.count, 1);
    QCOMPARE(event.startMonoMs, before.startMonoMs);
    QCOMPARE(event.raisedUtc, before.raisedUtc);
}

void AlertEventLogTest::_testCauseChangeStartsNewEvent()
{
    AlertLogBench bench;
    const QString id = bench.raise(QStringLiteral("VID-122"));
    const QString newId = bench.raise(QStringLiteral("VID-111"));
    QVERIFY(newId != id);
    QCOMPARE(bench.log.events().size(), 2);
    QVERIFY(bench.log.events().at(0).endReason == AlertEndReason::Superseded);
    QCOMPARE(bench.log.events().at(0).durationMs, 6000);
    QCOMPARE(bench.log.openEvent(ALERT_STREAM, ALERT_VIDEO)->id, newId);

    // Going back to the first cause is a change of cause too
    const QString thirdId = bench.raise(QStringLiteral("VID-122"));
    QCOMPARE(bench.log.events().size(), 3);
    QCOMPARE(bench.log.openEvent(ALERT_STREAM, ALERT_VIDEO)->id, thirdId);
}

void AlertEventLogTest::_testReopen_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<qint64>("gapMs");
    QTest::addColumn<bool>("reopens");

    // The alert itself comes 10 s after the condition, so counting to the alert would never reopen
    QTest::newRow("at once") << QStringLiteral("VID-121") << qint64(0) << true;
    QTest::newRow("before the end") << QStringLiteral("VID-121") << qint64(-1) << false;
    QTest::newRow("at the limit") << QStringLiteral("VID-121") << qint64(10000) << true;
    QTest::newRow("past the limit") << QStringLiteral("VID-121") << qint64(10001) << false;
    QTest::newRow("other detail") << QStringLiteral("VID-122") << qint64(5000) << true;
    QTest::newRow("other cause") << QStringLiteral("VID-111") << qint64(5000) << false;
}

void AlertEventLogTest::_testReopen()
{
    QFETCH(QString, code);
    QFETCH(qint64, gapMs);
    QFETCH(bool, reopens);

    AlertLogBench bench;
    const QString id = bench.raise(QStringLiteral("VID-121"), 10000);
    const AlertEvent first = bench.log.events().constFirst();
    QVERIFY(bench.recover());
    bench.advance(gapMs);
    const QString secondId = bench.raise(code, 10000);

    QCOMPARE(secondId == id, reopens);
    QCOMPARE(bench.log.events().size(), reopens ? 1 : 2);
    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.count, reopens ? 2 : 1);
    QCOMPARE(event.startUtc, first.startUtc);
    QCOMPARE(event.startMonoMs, first.startMonoMs);
    QCOMPARE(event.raisedUtc, first.raisedUtc);
    if (reopens) {
        QCOMPARE(event.code, code);
        QVERIFY(event.state == AlertState::Open);
        QVERIFY(!event.endReason);
        QVERIFY(!event.endUtc.isValid());
        QVERIFY(!event.durationMs);
    }
}

void AlertEventLogTest::_testRepeatedInterruptionsAreOneEvent()
{
    AlertLogBench bench;
    for (int i = 0; i < 5; i++) {
        (void) bench.raise(QStringLiteral("VID-122"), 3000);
        QVERIFY(bench.recover());
        bench.advance(4000);
    }
    QCOMPARE(bench.log.events().size(), 1);
    QCOMPARE(bench.log.events().constFirst().count, 5);
    // 5 interruptions of 3 s and the 4 recoveries of 4 s between them
    QCOMPARE(bench.log.events().constFirst().durationMs, 31000);
}

void AlertEventLogTest::_testEndReasonDecidesReopening_data()
{
    QTest::addColumn<AlertEndReason>("reason");
    QTest::addColumn<bool>("reopens");

    QTest::newRow("recovered") << AlertEndReason::Recovered << true;
    QTest::newRow("excluded") << AlertEndReason::Excluded << false;
    QTest::newRow("vehicle removed") << AlertEndReason::VehicleRemoved << false;
}

void AlertEventLogTest::_testEndReasonDecidesReopening()
{
    QFETCH(AlertEndReason, reason);
    QFETCH(bool, reopens);

    AlertLogBench bench;
    const QString id = bench.raise(QStringLiteral("VID-122"));
    QVERIFY(bench.log.end(ALERT_STREAM, ALERT_VIDEO, reason, bench.log.now()));
    QCOMPARE(bench.raise(QStringLiteral("VID-122")) == id, reopens);
}

void AlertEventLogTest::_testSubjectsAndCategoriesAreSeparate()
{
    AlertLogBench bench;
    const QString vehicle = QStringLiteral("vehicle 2");
    (void) bench.raise(QStringLiteral("LNK-110"), 3000, ALERT_STREAM);
    (void) bench.raise(QStringLiteral("VID-110"), 3000, ALERT_STREAM);
    (void) bench.raise(QStringLiteral("LNK-110"), 3000, vehicle);
    QCOMPARE(bench.log.events().size(), 3);

    QVERIFY(bench.log.end(vehicle, QStringLiteral("LNK"), AlertEndReason::Recovered, bench.log.now()));
    QVERIFY(bench.log.openEvent(ALERT_STREAM, QStringLiteral("LNK")));
    QVERIFY(bench.log.openEvent(ALERT_STREAM, ALERT_VIDEO));
}

void AlertEventLogTest::_testInstantEventsNeverMerge()
{
    AlertLogBench bench;
    for (int i = 0; i < 2; i++) {
        const AlertEventLog::Moment requested = bench.log.now();
        bench.advance(1700);
        (void) bench.log.recordInstant(
            {.subject = ALERT_STREAM, .code = QStringLiteral("ARM-120"), .began = requested});
    }

    QCOMPARE(bench.log.events().size(), 2);
    for (const AlertEvent& event : bench.log.events()) {
        QVERIFY(event.state == AlertState::Closed);
        QVERIFY(event.endReason == AlertEndReason::Instant);
        QCOMPARE(event.endUtc, event.raisedUtc);
        QCOMPARE(event.durationMs, 1700);
        QCOMPARE(event.count, 1);
    }
}

void AlertEventLogTest::_testClockJump_data()
{
    QTest::addColumn<qint64>("jumpMs");
    QTest::addColumn<bool>("jumped");

    QTest::newRow("an hour ahead") << qint64(3600000) << true;
    QTest::newRow("an hour back") << qint64(-3600000) << true;
    QTest::newRow("at the tolerance") << qint64(2000) << false;
    QTest::newRow("past the tolerance") << qint64(-2001) << true;
}

void AlertEventLogTest::_testClockJump()
{
    QFETCH(qint64, jumpMs);
    QFETCH(bool, jumped);

    AlertLogBench bench;
    (void) bench.raise(QStringLiteral("VID-122"));
    const AlertEvent before = bench.log.events().constFirst();
    QVERIFY(!before.clockJumped);
    bench.utc = bench.utc.addMSecs(jumpMs);
    bench.advance(5000);
    QVERIFY(bench.recover());

    const AlertEvent& event = bench.log.events().constFirst();
    QCOMPARE(event.clockJumped, jumped);
    QCOMPARE(event.durationMs, 8000);
    QCOMPARE(event.startUtc, before.startUtc);
    QCOMPARE(event.raisedUtc, before.raisedUtc);
}

void AlertEventLogTest::_testUntrustedSystemTimeIsNull()
{
    AlertLogBench bench;
    bench.utc = QDateTime::fromString(QStringLiteral("2026-11-30T23:59:59.999Z"), Qt::ISODateWithMs);
    (void) bench.raise(QStringLiteral("VID-122"), 0);
    // The tablet gets its time from the network while the alert is on
    bench.advance(4000);
    bench.utc = QDateTime::fromString(QStringLiteral("2026-12-23T08:00:00.000Z"), Qt::ISODateWithMs);
    QVERIFY(bench.recover());

    const QJsonObject json = bench.log.events().constFirst().toJson();
    QVERIFY(json.value(QStringLiteral("start_utc")).isNull());
    QVERIFY(json.value(QStringLiteral("raised_utc")).isNull());
    QCOMPARE(json.value(QStringLiteral("end_utc")).toString(), QStringLiteral("2026-12-23T08:00:00.000Z"));
    QCOMPARE(json.value(QStringLiteral("start_mono_ms")).toInteger(-1), 0);
    QCOMPARE(json.value(QStringLiteral("duration_ms")).toInteger(), 4000);
}

void AlertEventLogTest::_testEndAll()
{
    AlertLogBench bench;
    (void) bench.raise(QStringLiteral("VID-122"));
    QVERIFY(bench.recover());
    (void) bench.raise(QStringLiteral("LNK-110"));
    (void) bench.raise(QStringLiteral("VID-111"));
    bench.log.endAll(AlertEndReason::AppClosed);

    QCOMPARE(bench.log.events().size(), 3);
    QVERIFY(bench.log.events().at(0).endReason == AlertEndReason::Recovered);
    QVERIFY(bench.log.events().at(1).endReason == AlertEndReason::AppClosed);
    QVERIFY(bench.log.events().at(2).endReason == AlertEndReason::AppClosed);
}

void AlertEventLogTest::_testMalformedCode_data()
{
    QTest::addColumn<QString>("code");

    QTest::newRow("empty") << QString();
    QTest::newRow("no detail") << QStringLiteral("VID-12");
    QTest::newRow("trailing newline") << QStringLiteral("VID-121\n");
    QTest::newRow("trailing text") << QStringLiteral("VID-121 rtsp");
}

void AlertEventLogTest::_testMalformedCode()
{
    QFETCH(QString, code);

    AlertLogBench bench;
    for (const bool instant : {false, true}) {
        expectLogMessage("Alerts.AlertEventLog", QtCriticalMsg,
                         QRegularExpression(QStringLiteral("Malformed alert code")));
        const AlertEventLog::Alert alert{.subject = ALERT_STREAM, .code = code, .began = bench.log.now()};
        QVERIFY((instant ? bench.log.recordInstant(alert) : bench.log.raise(alert)).isEmpty());
        verifyExpectedLogMessage();
    }
    QCOMPARE(bench.log.events().size(), 0);
}

UT_REGISTER_TEST_LIGHTWEIGHT(AlertEventLogTest, TestLabel::Unit)

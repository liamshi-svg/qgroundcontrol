#include "DeviceBatteryTest.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

#include "DeviceBattery.h"

UT_REGISTER_TEST(DeviceBatteryTest, TestLabel::Unit)

namespace {

void addSupply(const QString& root, const QString& name, const QString& type, const QString& capacity,
               const QString& status, const QString& scope = QString(), const QString& online = QString())
{
    QDir().mkpath(root + QLatin1Char('/') + name);
    const auto write = [&](const QString& file, const QString& text) {
        if (text.isEmpty()) {
            return;
        }
        QFile f(root + QLatin1Char('/') + name + QLatin1Char('/') + file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text.toUtf8() + '\n');
    };
    write(QStringLiteral("type"), type);
    write(QStringLiteral("capacity"), capacity);
    write(QStringLiteral("status"), status);
    write(QStringLiteral("scope"), scope);
    write(QStringLiteral("online"), online);
}

}  // namespace

void DeviceBatteryTest::_testNoBatteryMeansUnavailable()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path()).available);
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path() + QStringLiteral("/missing")).available);
}

void DeviceBatteryTest::_testSingleBattery()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    addSupply(dir.path(), QStringLiteral("BAT0"), QStringLiteral("Battery"), QStringLiteral("64"),
              QStringLiteral("Discharging"));

    const DeviceBattery::State state = DeviceBattery::readPowerSupply(dir.path());
    QVERIFY(state.available);
    QCOMPARE(state.percent, 64);
    QVERIFY(!state.charging);

    addSupply(dir.path(), QStringLiteral("BAT0"), QStringLiteral("Battery"), QStringLiteral("65"),
              QStringLiteral("Charging"));
    const DeviceBattery::State charging = DeviceBattery::readPowerSupply(dir.path());
    QCOMPARE(charging.percent, 65);
    QVERIFY(charging.charging);
}

void DeviceBatteryTest::_testPeripheralsAndMainsAreSkipped()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    addSupply(dir.path(), QStringLiteral("AC"), QStringLiteral("Mains"), QString(), QString());
    addSupply(dir.path(), QStringLiteral("hidpp_battery_0"), QStringLiteral("Battery"), QStringLiteral("10"),
              QStringLiteral("Discharging"), QStringLiteral("Device"));
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path()).available);

    addSupply(dir.path(), QStringLiteral("BAT1"), QStringLiteral("Battery"), QStringLiteral("80"),
              QStringLiteral("Full"), QStringLiteral("System"));
    const DeviceBattery::State state = DeviceBattery::readPowerSupply(dir.path());
    QVERIFY(state.available);
    QCOMPARE(state.percent, 80);
}

void DeviceBatteryTest::_testSeveralBatteriesAreAveraged()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    addSupply(dir.path(), QStringLiteral("BAT0"), QStringLiteral("Battery"), QStringLiteral("40"),
              QStringLiteral("Discharging"));
    addSupply(dir.path(), QStringLiteral("BAT1"), QStringLiteral("Battery"), QStringLiteral("81"),
              QStringLiteral("Charging"));

    const DeviceBattery::State state = DeviceBattery::readPowerSupply(dir.path());
    QCOMPARE(state.percent, 61);
    QVERIFY(state.charging);
}

void DeviceBatteryTest::_testUnreadableCapacityIsSkipped()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    addSupply(dir.path(), QStringLiteral("BAT0"), QStringLiteral("Battery"), QStringLiteral("abc"),
              QStringLiteral("Unknown"));
    addSupply(dir.path(), QStringLiteral("BAT1"), QStringLiteral("Battery"), QStringLiteral("140"),
              QStringLiteral("Unknown"));
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path()).available);
}

void DeviceBatteryTest::_testPluggedInWithoutChargingStillCounts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    addSupply(dir.path(), QStringLiteral("BAT0"), QStringLiteral("Battery"), QStringLiteral("90"),
              QStringLiteral("Not charging"));
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path()).charging);

    addSupply(dir.path(), QStringLiteral("AC"), QStringLiteral("Mains"), QString(), QString(), QString(),
              QStringLiteral("0"));
    QVERIFY(!DeviceBattery::readPowerSupply(dir.path()).charging);

    addSupply(dir.path(), QStringLiteral("AC"), QStringLiteral("Mains"), QString(), QString(), QString(),
              QStringLiteral("1"));
    QVERIFY(DeviceBattery::readPowerSupply(dir.path()).charging);
}

void DeviceBatteryTest::_testSystemReadDoesNotCrash()
{
    const DeviceBattery::State state = DeviceBattery::readSystem();
    if (state.available) {
        QVERIFY(state.percent >= 0 && state.percent <= 100);
    }
}

#include "DeviceBattery.h"

#include <QtCore/QDir>
#include <QtCore/QFile>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_ANDROID)
#include <QtCore/QCoreApplication>
#include <QtCore/QJniEnvironment>
#include <QtCore/QJniObject>
#endif

namespace {

constexpr int kRefreshIntervalMs = 2000;

QString readText(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

#ifdef Q_OS_ANDROID
DeviceBattery::State readAndroidBattery()
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) {
        return {};
    }

    // A null receiver returns the last battery broadcast, which Android keeps for this purpose
    const QJniObject filter(
        "android/content/IntentFilter", "(Ljava/lang/String;)V",
        QJniObject::fromString(QStringLiteral("android.intent.action.BATTERY_CHANGED")).object<jstring>());
    const QJniObject intent = context.callObjectMethod(
        "registerReceiver",
        "(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)Landroid/content/Intent;", nullptr,
        filter.object());
    QJniEnvironment().checkAndClearExceptions();
    if (!intent.isValid()) {
        return {};
    }

    const auto intExtra = [&intent](const QString& name) {
        return intent.callMethod<jint>("getIntExtra", "(Ljava/lang/String;I)I",
                                       QJniObject::fromString(name).object<jstring>(), jint(-1));
    };
    const int level = intExtra(QStringLiteral("level"));
    const int scale = intExtra(QStringLiteral("scale"));
    const int plugged = intExtra(QStringLiteral("plugged"));
    const bool present = intent.callMethod<jboolean>(
        "getBooleanExtra", "(Ljava/lang/String;Z)Z",
        QJniObject::fromString(QStringLiteral("present")).object<jstring>(), jboolean(true));
    QJniEnvironment().checkAndClearExceptions();
    if (!present || level < 0 || scale <= 0) {
        return {};
    }
    return {true, qBound(0, qRound(100.0 * level / scale), 100), plugged > 0};
}
#endif

}  // namespace

DeviceBattery::DeviceBattery(QObject* parent)
    : QObject(parent)
{
    _timer.setInterval(kRefreshIntervalMs);
    connect(&_timer, &QTimer::timeout, this, &DeviceBattery::refresh);
    _timer.start();
    refresh();
}

void DeviceBattery::refresh()
{
    const State state = readSystem();
    if (state == _state) {
        return;
    }
    _state = state;
    emit changed();
}

DeviceBattery::State DeviceBattery::readPowerSupply(const QString& root)
{
    State result;
    int total = 0;
    bool mainsOnline = false;
    int count = 0;
    bool anyCharging = false;

    const QStringList names = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& name : names) {
        const QString dir = root + QLatin1Char('/') + name;
        const QString type = readText(dir + QStringLiteral("/type"));
        if (type != QStringLiteral("Battery")) {
            mainsOnline = mainsOnline || ((type == QStringLiteral("Mains") || type.startsWith(QStringLiteral("USB"))) &&
                                          readText(dir + QStringLiteral("/online")) == QStringLiteral("1"));
            continue;
        }
        if (readText(dir + QStringLiteral("/scope")) == QStringLiteral("Device")) {
            continue;
        }
        bool ok = false;
        const int capacity = readText(dir + QStringLiteral("/capacity")).toInt(&ok);
        if (!ok || capacity < 0 || capacity > 100) {
            continue;
        }
        total += capacity;
        count++;
        const QString status = readText(dir + QStringLiteral("/status"));
        anyCharging = anyCharging || status == QStringLiteral("Charging") || status == QStringLiteral("Full");
    }

    if (count > 0) {
        result.available = true;
        result.percent = qRound(static_cast<double>(total) / count);
        result.charging = anyCharging || mainsOnline;
    }
    return result;
}

DeviceBattery::State DeviceBattery::readSystem()
{
#if defined(Q_OS_WIN)
    constexpr BYTE kNoBattery = 128;
    constexpr BYTE kMainsOnline = 1;
    constexpr BYTE kUnknown = 255;

    SYSTEM_POWER_STATUS status{};
    if (!GetSystemPowerStatus(&status) || (status.BatteryFlag & kNoBattery) || status.BatteryFlag == kUnknown ||
        status.BatteryLifePercent > 100) {
        return {};
    }
    return {true, status.BatteryLifePercent, status.ACLineStatus == kMainsOnline};
#elif defined(Q_OS_ANDROID)
    return readAndroidBattery();
#elif defined(Q_OS_LINUX)
    return readPowerSupply(QStringLiteral("/sys/class/power_supply"));
#else
    return {};
#endif
}

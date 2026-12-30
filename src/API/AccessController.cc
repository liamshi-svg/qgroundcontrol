#include "AccessController.h"

#include <algorithm>
#include <array>
#include <iterator>

#include <QtCore/QApplicationStatic>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QRandomGenerator>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtGui/QImageReader>
#include <QtNetwork/QPasswordDigestor>
#include <QtQml/QJSEngine>

#include "AppMessages.h"
#include "QGCLoggingCategory.h"

QGC_LOGGING_CATEGORY(AccessControllerLog, "API.AccessController")

Q_APPLICATION_STATIC(AccessController, _accessControllerInstance, nullptr);

namespace {

constexpr const char* kSettingsGroup = "AccessControl";
constexpr const char* kOperatorInterfacesKey = "operatorInterfaces";
constexpr const char* kPinHashKey = "pinHash";
constexpr const char* kPinSaltKey = "pinSalt";
constexpr const char* kPinIterationsKey = "pinIterations";
constexpr const char* kFailedAttemptsKey = "failedAttempts";
constexpr const char* kLockoutUntilKey = "lockoutUntil";
constexpr const char* kRememberedPinSaltKey = "rememberedAdministratorPinSalt";

constexpr int kPinIterations = 100000;
constexpr int kPinHashBytes = 32;
constexpr int kPinSaltWords = 4;
constexpr qint64 kFirstLockoutMSecs = 30 * 1000;
constexpr qint64 kMaxLockoutMSecs = 15 * 60 * 1000;

/// Changes what the operator can open, so it can never be opened up to the operator
constexpr const char* kUserAccessInterface = "settings.User Access";
constexpr const char* kAirspaceSettingsInterface = "settings.Civil Airspace";
constexpr const char* kAirspaceOptionsKey = "civilAirspace";

constexpr const char* kOtherVehicleInterface = "vehicle.other";

QString accessSettingsKey(const char* key)
{
    return QStringLiteral("%1/%2").arg(QLatin1String(kSettingsGroup), QLatin1String(key));
}

QString loginCoverPath()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return path.isEmpty() ? QString() : QDir(path).filePath(QStringLiteral("login-cover.jpg"));
}

QVariantMap interfaceEntry(const char* id, const QString& title)
{
    return {{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("title"), title}};
}

/// Component names are translated, so the class identifies the page
const QHash<QByteArray, const char*>& vehicleComponentInterfaces()
{
    static const QHash<QByteArray, const char*> interfaces = {
        {"SensorsComponent", "vehicle.sensors"},
        {"APMSensorsComponent", "vehicle.sensors"},
        {"PX4RadioComponent", "vehicle.radio"},
        {"APMRadioComponent", "vehicle.radio"},
        {"JoystickComponent", "vehicle.joystick"},
        {"AirframeComponent", "vehicle.airframe"},
        {"APMAirframeComponent", "vehicle.airframe"},
        {"APMSubFrameComponent", "vehicle.airframe"},
        {"FlightModesComponent", "vehicle.flightModes"},
        {"APMFlightModesComponent", "vehicle.flightModes"},
        {"PX4BatteryComponent", "vehicle.power"},
        {"APMPowerComponent", "vehicle.power"},
        {"PX4EscComponent", "vehicle.esc"},
        {"APMESCComponent", "vehicle.esc"},
        {"ActuatorComponent", "vehicle.motors"},
        {"MotorComponent", "vehicle.motors"},
        {"APMServoComponent", "vehicle.motors"},
        {"PX4FailsafesComponent", "vehicle.safety"},
        {"PX4ReturnLandComponent", "vehicle.safety"},
        {"PX4CollisionComponent", "vehicle.safety"},
        {"APMFailsafesComponent", "vehicle.safety"},
        {"APMFlightSafetyComponent", "vehicle.safety"},
        {"APMSafetyComponent", "vehicle.safety"},
        {"PX4TuningComponent", "vehicle.tuning"},
        {"PX4FlightBehavior", "vehicle.tuning"},
        {"APMTuningComponent", "vehicle.tuning"},
        {"APMAdvancedTuningCopterComponent", "vehicle.tuning"},
        {"FailureInjectionComponent", "vehicle.failureInjection"},
    };
    return interfaces;
}

}  // namespace

AccessController::AccessController(QObject* parent)
    : QObject(parent)
{
    const QSettings settings;
    const QString interfacesKey = accessSettingsKey(kOperatorInterfacesKey);
    _operatorInterfaces =
        settings.contains(interfacesKey) ? settings.value(interfacesKey).toStringList() : _defaultOperatorInterfaces();
    _pinHash = QByteArray::fromHex(settings.value(accessSettingsKey(kPinHashKey)).toByteArray());
    _pinSalt = QByteArray::fromHex(settings.value(accessSettingsKey(kPinSaltKey)).toByteArray());
    _pinIterations = settings.value(accessSettingsKey(kPinIterationsKey)).toInt();
    _failedAttempts = settings.value(accessSettingsKey(kFailedAttemptsKey)).toInt();
    _lockoutUntilMSecs = settings.value(accessSettingsKey(kLockoutUntilKey)).toLongLong();
    _rememberAdministrator = _pinHash.size() == kPinHashBytes && !_pinSalt.isEmpty() && _pinIterations > 0 &&
                             lockoutSecondsRemaining() == 0 &&
                             settings.value(accessSettingsKey(kRememberedPinSaltKey)).toByteArray() == _pinSalt.toHex();
    _administrator = _rememberAdministrator;
    const auto savedAirspace = settings.value(accessSettingsKey(kAirspaceOptionsKey)).toMap();
    _airspaceOptions = {
        {QStringLiteral("enabled"), savedAirspace.value(QStringLiteral("enabled"), true).toBool()},
        {QStringLiteral("alerts"), savedAirspace.value(QStringLiteral("alerts"), true).toBool()},
        {QStringLiteral("voice"), savedAirspace.value(QStringLiteral("voice"), true).toBool()},
        {QStringLiteral("stop"), savedAirspace.value(QStringLiteral("stop"), false).toBool()},
        {QStringLiteral("lookup"), savedAirspace.value(QStringLiteral("lookup"), false).toBool()},
        {QStringLiteral("autoUpdate"), savedAirspace.value(QStringLiteral("autoUpdate"), true).toBool()},
        {QStringLiteral("map"), savedAirspace.value(QStringLiteral("map"), true).toBool()},
        {QStringLiteral("redPercent"),
         std::clamp(savedAirspace.value(QStringLiteral("redPercent"), 35).toInt(), 10, 90)},
    };

#ifdef QGC_UNITTEST_BUILD
    // The UI tests exercise every view
    _administrator = _administrator || QGC::runningUnitTests();
#endif
}

AccessController* AccessController::instance()
{
    return _accessControllerInstance();
}

AccessController* AccessController::create(QQmlEngine*, QJSEngine*)
{
    AccessController* const controller = instance();
    QJSEngine::setObjectOwnership(controller, QJSEngine::CppOwnership);
    return controller;
}

void AccessController::clearOtherSettings(QSettings& settings)
{
    QVariantHash saved;
    const QStringList keys = settings.allKeys();
    for (const QString& key : keys) {
        if (key.startsWith(accessSettingsKey("")) && key != accessSettingsKey(kRememberedPinSaltKey)) {
            saved.insert(key, settings.value(key));
        }
    }
    settings.clear();
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
        settings.setValue(it.key(), it.value());
    }
}

QVariantList AccessController::mainInterfaces() const
{
    return {
        interfaceEntry("plan", tr("Plan")),
        interfaceEntry("fly.indicatorSettings", tr("Toolbar indicator settings")),
    };
}

QVariantList AccessController::vehicleInterfaces() const
{
    return {
        interfaceEntry("vehicle.sensors", tr("Sensors calibration")),
        interfaceEntry("vehicle.radio", tr("Radio calibration")),
        interfaceEntry("vehicle.joystick", tr("Joystick calibration and buttons")),
        interfaceEntry("vehicle.summary", tr("Overview")),
        interfaceEntry("vehicle.airframe", tr("Airframe")),
        interfaceEntry("vehicle.flightModes", tr("Flight Modes")),
        interfaceEntry("vehicle.power", tr("Battery and power")),
        interfaceEntry("vehicle.esc", tr("ESC")),
        interfaceEntry("vehicle.motors", tr("Motors and actuators")),
        interfaceEntry("vehicle.safety", tr("Safety, failsafes and return")),
        interfaceEntry("vehicle.tuning", tr("Tuning")),
        interfaceEntry("vehicle.failureInjection", tr("Failure injection")),
        interfaceEntry("vehicle.opticalflow", tr("Optical Flow")),
        interfaceEntry(kOtherVehicleInterface, tr("Other vehicle pages")),
        interfaceEntry("vehicle.parameters", tr("Parameters")),
        interfaceEntry("vehicle.firmware", tr("Firmware")),
    };
}

bool AccessController::canAccess(const QString& interfaceId) const
{
    return _administrator || operatorCanAccess(interfaceId);
}

bool AccessController::canAccessAny(const QString& prefix) const
{
    return _administrator ||
           std::any_of(_operatorInterfaces.cbegin(), _operatorInterfaces.cend(),
                       [this, &prefix](const QString& id) { return id.startsWith(prefix) && operatorCanAccess(id); });
}

QString AccessController::vehicleComponentInterface(const QObject* vehicleComponent)
{
    if (vehicleComponent) {
        for (const QMetaObject* meta = vehicleComponent->metaObject(); meta; meta = meta->superClass()) {
            const char* const interfaceId = vehicleComponentInterfaces().value(meta->className());
            if (interfaceId) {
                return QString::fromLatin1(interfaceId);
            }
        }
    }
    return QString::fromLatin1(kOtherVehicleInterface);
}

QString AccessController::analyzePageInterface(const QUrl& pageUrl)
{
    return QStringLiteral("analyze.") + QFileInfo(pageUrl.path()).completeBaseName();
}

QString AccessController::settingsPageInterface(const QString& pageNameKey)
{
    return QStringLiteral("settings.") + pageNameKey;
}

bool AccessController::operatorCanAccess(const QString& interfaceId) const
{
    return interfaceId != QLatin1String(kUserAccessInterface) &&
           interfaceId != QLatin1String(kAirspaceSettingsInterface) && _operatorInterfaces.contains(interfaceId);
}

bool AccessController::setOperatorAccess(const QString& interfaceId, bool allowed)
{
    if (!_administrator || interfaceId.isEmpty() || interfaceId == QLatin1String(kUserAccessInterface) ||
        interfaceId == QLatin1String(kAirspaceSettingsInterface)) {
        qCWarning(AccessControllerLog) << "Operator access change refused:" << interfaceId;
        return false;
    }
    if (operatorCanAccess(interfaceId) != allowed) {
        if (allowed) {
            _operatorInterfaces.append(interfaceId);
        } else {
            _operatorInterfaces.removeAll(interfaceId);
        }
        _saveOperatorInterfaces();
    }
    return true;
}

bool AccessController::resetOperatorAccess()
{
    if (!_administrator) {
        qCWarning(AccessControllerLog) << "Operator access reset refused";
        return false;
    }
    _operatorInterfaces = _defaultOperatorInterfaces();
    _saveOperatorInterfaces();
    return true;
}

AccessController::PinResult AccessController::login(const QString& pin)
{
    const PinResult result = _verifyPin(pin);
    if (result != PinResult::Accepted) {
        return result;
    }
    if (isDefaultPinActive()) {
        return PinResult::ChangeRequired;
    }
    _setAdministrator(true);
    return PinResult::Accepted;
}

void AccessController::logout()
{
    _saveRememberAdministrator(false);
    _setAdministrator(false);
}

bool AccessController::setRememberAdministrator(bool remember)
{
    return _administrator && !isDefaultPinActive() && _saveRememberAdministrator(remember);
}

bool AccessController::_saveRememberAdministrator(bool remember)
{
    QSettings settings;
    const QString key = accessSettingsKey(kRememberedPinSaltKey);
    if (remember) {
        settings.setValue(key, _pinSalt.toHex());
    } else {
        settings.remove(key);
    }
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(AccessControllerLog) << "Could not save the administrator sign-in preference:" << settings.status();
        return false;
    }
    if (_rememberAdministrator != remember) {
        _rememberAdministrator = remember;
        emit rememberAdministratorChanged();
    }
    return true;
}

QUrl AccessController::loginCover() const
{
    const QString cover = loginCoverPath();
    return QFileInfo::exists(cover) ? QUrl::fromLocalFile(cover) : QUrl(QStringLiteral("qrc:/res/LoginCover.jpg"));
}

bool AccessController::setLoginCover(const QUrl& source)
{
    if (!_administrator || (!source.isLocalFile() && source.scheme() != QStringLiteral("content"))) {
        return false;
    }
    const QString destination = loginCoverPath();
    if (destination.isEmpty() || !QDir().mkpath(QFileInfo(destination).absolutePath())) {
        return false;
    }
    QImageReader reader(source.isLocalFile() ? source.toLocalFile() : source.toString());
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid()) {
        return false;
    }
    const QSize cap(1920, 1920);
    if (size.width() > cap.width() || size.height() > cap.height()) {
        reader.setScaledSize(size.scaled(cap, Qt::KeepAspectRatio));
    }
    const QImage image = reader.read();
    QSaveFile file(destination);
    if (image.isNull() || !file.open(QIODevice::WriteOnly) || !image.save(&file, "JPEG", 90) || !file.commit()) {
        return false;
    }
    emit loginCoverChanged();
    return true;
}

bool AccessController::resetLoginCover()
{
    if (!_administrator) {
        return false;
    }
    const QString cover = loginCoverPath();
    if (QFileInfo::exists(cover) && !QFile::remove(cover)) {
        return false;
    }
    emit loginCoverChanged();
    return true;
}

bool AccessController::setAirspaceOption(const QString& option, int value)
{
    if (!_administrator || !_airspaceOptions.contains(option)) {
        return false;
    }
    auto updated = _airspaceOptions;
    updated.insert(option,
                   option == QStringLiteral("redPercent") ? QVariant(std::clamp(value, 10, 90)) : QVariant(value != 0));
    if (updated == _airspaceOptions) {
        return true;
    }
    QSettings settings;
    settings.setValue(accessSettingsKey(kAirspaceOptionsKey), updated);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(AccessControllerLog) << "Could not save civil airspace settings:" << settings.status();
        return false;
    }
    _airspaceOptions = std::move(updated);
    emit airspaceOptionsChanged();
    return true;
}

AccessController::PinResult AccessController::changePin(const QString& currentPin, const QString& newPin)
{
    const PinResult result = _verifyPin(currentPin);
    if (result != PinResult::Accepted) {
        return result;
    }
    if (newPin.length() < kMinimumPinLength || newPin == QLatin1String(kDefaultPin)) {
        return PinResult::Rejected;
    }

    std::array<quint32, kPinSaltWords> salt;
    QRandomGenerator::system()->fillRange(salt.data(), salt.size());
    _pinSalt = QByteArray(reinterpret_cast<const char*>(salt.data()), sizeof(salt));
    _pinIterations = kPinIterations;
    const bool defaultPinWasActive = isDefaultPinActive();
    _pinHash = _derivePinHash(newPin, _pinSalt, _pinIterations);

    QSettings settings;
    settings.remove(accessSettingsKey(kRememberedPinSaltKey));
    settings.setValue(accessSettingsKey(kPinHashKey), QString::fromLatin1(_pinHash.toHex()));
    settings.setValue(accessSettingsKey(kPinSaltKey), QString::fromLatin1(_pinSalt.toHex()));
    settings.setValue(accessSettingsKey(kPinIterationsKey), _pinIterations);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(AccessControllerLog) << "The new PIN could not be saved:" << settings.status();
    }

    if (defaultPinWasActive) {
        emit defaultPinActiveChanged();
    }
    if (_rememberAdministrator) {
        _rememberAdministrator = false;
        emit rememberAdministratorChanged();
    }
    return PinResult::Accepted;
}

int AccessController::lockoutSecondsRemaining() const
{
    // Bounded, so a clock that was set back does not lock the administrator out for longer than intended
    const qint64 remaining =
        std::clamp(_lockoutUntilMSecs - QDateTime::currentMSecsSinceEpoch(), qint64(0), kMaxLockoutMSecs);
    return static_cast<int>((remaining + 999) / 1000);
}

AccessController::PinResult AccessController::_verifyPin(const QString& pin)
{
    if (lockoutSecondsRemaining() > 0) {
        return PinResult::LockedOut;
    }

    const bool correct = isDefaultPinActive() ? (pin == QLatin1String(kDefaultPin))
                                              : (_derivePinHash(pin, _pinSalt, _pinIterations) == _pinHash);
    if (correct) {
        _failedAttempts = 0;
        _lockoutUntilMSecs = 0;
    } else {
        _failedAttempts++;
        const int extraAttempts = _failedAttempts - kAttemptsBeforeLockout;
        if (extraAttempts >= 0) {
            const qint64 lockout = std::min(kFirstLockoutMSecs << std::min(extraAttempts, 5), kMaxLockoutMSecs);
            _lockoutUntilMSecs = QDateTime::currentMSecsSinceEpoch() + lockout;
            qCWarning(AccessControllerLog) << "Administrator sign in locked after failed attempts:" << _failedAttempts;
        }
    }

    // Saved, so restarting the application does not give more attempts
    QSettings settings;
    settings.setValue(accessSettingsKey(kFailedAttemptsKey), _failedAttempts);
    settings.setValue(accessSettingsKey(kLockoutUntilKey), _lockoutUntilMSecs);
    settings.sync();

    return correct ? PinResult::Accepted : PinResult::WrongPin;
}

void AccessController::_setAdministrator(bool administrator)
{
    if (_administrator != administrator) {
        _administrator = administrator;
        emit administratorChanged();
    }
}

void AccessController::_saveOperatorInterfaces()
{
    QSettings settings;
    settings.setValue(accessSettingsKey(kOperatorInterfacesKey), _operatorInterfaces);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(AccessControllerLog) << "The operator's interfaces could not be saved:" << settings.status();
    }
    emit operatorAccessChanged();
}

QByteArray AccessController::_derivePinHash(const QString& pin, const QByteArray& salt, int iterations)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, pin.toUtf8(), salt, iterations,
                                              kPinHashBytes);
}

QStringList AccessController::_defaultOperatorInterfaces()
{
    return {
        QStringLiteral("vehicle.sensors"),
        QStringLiteral("vehicle.radio"),
        QStringLiteral("vehicle.joystick"),
    };
}

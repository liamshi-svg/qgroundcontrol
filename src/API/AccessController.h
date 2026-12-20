#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

class QJSEngine;
class QQmlEngine;
class QSettings;

/// Decides which interfaces the signed in role may open. The application starts as the operator (general user);
/// the administrator (engineer) signs in with a PIN, can open everything and chooses what the operator can open.
///
/// Interfaces have stable, untranslated ids: "plan", "fly.indicatorSettings", "vehicle.<page>",
/// "analyze.<page file name>" and "settings.<page name from SettingsPages.json>". An id the administrator has not
/// enabled, including one this version does not know, is denied to the operator.
///
/// QML bindings on canAccess() do not re-evaluate by themselves: MainWindow returns to the Fly view whenever the role
/// changes, so views and drawers are created again for the new role.
class AccessController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool administrator READ isAdministrator NOTIFY administratorChanged)
    Q_PROPERTY(bool defaultPinActive READ isDefaultPinActive NOTIFY defaultPinActiveChanged)
    Q_PROPERTY(bool rememberAdministrator READ rememberAdministrator NOTIFY rememberAdministratorChanged)
    Q_PROPERTY(QUrl loginCover READ loginCover NOTIFY loginCoverChanged)
    Q_PROPERTY(QVariantMap airspaceOptions READ airspaceOptions NOTIFY airspaceOptionsChanged)
    Q_PROPERTY(int minimumPinLength MEMBER kMinimumPinLength CONSTANT)
    Q_PROPERTY(QVariantList mainInterfaces READ mainInterfaces CONSTANT)
    Q_PROPERTY(QVariantList vehicleInterfaces READ vehicleInterfaces CONSTANT)

public:
    /// No default argument, so that QML uses create() instead of constructing its own instance
    explicit AccessController(QObject* parent);

    enum class PinResult
    {
        Accepted,
        ChangeRequired,  ///< The default PIN is correct but has to be replaced before it signs in
        WrongPin,
        LockedOut,
        Rejected,  ///< The new PIN is too short or is the default PIN
    };
    Q_ENUM(PinResult)

    static AccessController* instance();
    static AccessController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Clears the settings but keeps the PIN and the operator's interfaces, so clearing is not a way around them
    static void clearOtherSettings(QSettings& settings);

    bool isAdministrator() const { return _administrator; }

    bool isDefaultPinActive() const { return _pinHash.isEmpty(); }

    bool rememberAdministrator() const { return _rememberAdministrator; }

    QUrl loginCover() const;

    QVariantMap airspaceOptions() const { return _airspaceOptions; }

    /// Interfaces with a fixed list, as {id, title}. The analyze and settings pages come from their own models.
    QVariantList mainInterfaces() const;
    QVariantList vehicleInterfaces() const;

    Q_INVOKABLE bool canAccess(const QString& interfaceId) const;

    /// True when at least one interface whose id starts with prefix can be opened
    Q_INVOKABLE bool canAccessAny(const QString& prefix) const;

    Q_INVOKABLE static QString vehicleComponentInterface(const QObject* vehicleComponent);
    Q_INVOKABLE static QString analyzePageInterface(const QUrl& pageUrl);
    Q_INVOKABLE static QString settingsPageInterface(const QString& pageNameKey);

    Q_INVOKABLE bool operatorCanAccess(const QString& interfaceId) const;

    /// Administrator only. Saved and effective immediately.
    Q_INVOKABLE bool setOperatorAccess(const QString& interfaceId, bool allowed);
    Q_INVOKABLE bool resetOperatorAccess();

    Q_INVOKABLE AccessController::PinResult login(const QString& pin);
    Q_INVOKABLE void logout();
    Q_INVOKABLE bool setRememberAdministrator(bool remember);
    Q_INVOKABLE bool setLoginCover(const QUrl& source);
    Q_INVOKABLE bool resetLoginCover();
    Q_INVOKABLE bool setAirspaceOption(const QString& option, int value);
    Q_INVOKABLE AccessController::PinResult changePin(const QString& currentPin, const QString& newPin);

    /// Seconds until another PIN attempt is accepted, 0 when there is no lockout
    Q_INVOKABLE int lockoutSecondsRemaining() const;

    static constexpr int kMinimumPinLength = 6;
    static constexpr int kAttemptsBeforeLockout = 5;
    static constexpr const char* kDefaultPin = "123456";

signals:
    void administratorChanged();
    void defaultPinActiveChanged();
    void operatorAccessChanged();
    void rememberAdministratorChanged();
    void loginCoverChanged();
    void airspaceOptionsChanged();

private:
    PinResult _verifyPin(const QString& pin);
    void _setAdministrator(bool administrator);
    void _saveOperatorInterfaces();
    bool _saveRememberAdministrator(bool remember);

    static QByteArray _derivePinHash(const QString& pin, const QByteArray& salt, int iterations);
    static QStringList _defaultOperatorInterfaces();

    bool _administrator = false;
    bool _rememberAdministrator = false;
    QVariantMap _airspaceOptions;
    QStringList _operatorInterfaces;
    QByteArray _pinHash;
    QByteArray _pinSalt;
    int _pinIterations = 0;
    int _failedAttempts = 0;
    qint64 _lockoutUntilMSecs = 0;
};

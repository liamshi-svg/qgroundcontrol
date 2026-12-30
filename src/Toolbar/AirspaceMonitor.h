#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QPointF>
#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

namespace AirspaceCore {
struct Catalog;
}

class AirspaceMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    friend class AirspaceCoreTest;

    Q_PROPERTY(State state READ state NOTIFY resultChanged)
    Q_PROPERTY(QStringList details READ details NOTIFY resultChanged)
    Q_PROPERTY(QString datasetDate READ datasetDate NOTIFY catalogChanged)
    Q_PROPERTY(bool dataAvailable READ dataAvailable NOTIFY catalogChanged)
    Q_PROPERTY(QString dataSource READ dataSource NOTIFY catalogChanged)
    Q_PROPERTY(QString dataFolder READ dataFolder CONSTANT)
    /// The zone the vehicle reaches within a few seconds if it goes on like this: Yellow or Red, else Clear
    Q_PROPERTY(State approachZone READ approachZone NOTIFY approachChanged)
    Q_PROPERTY(int approachSeconds READ approachSeconds NOTIFY approachChanged)
    Q_PROPERTY(QString approachDetail READ approachDetail NOTIFY approachChanged)
    Q_PROPERTY(bool voiceAlerts READ voiceAlerts WRITE setVoiceAlerts NOTIFY voiceAlertsChanged)
    Q_PROPERTY(QString extraDirectory READ extraDirectory WRITE setExtraDirectory NOTIFY extraDirectoryChanged)

public:
    enum State
    {
        Loading,
        MissingData,
        Disconnected,
        WaitingForPosition,
        Stale,
        Clear,
        Yellow,
        Red
    };
    Q_ENUM(State)

    explicit AirspaceMonitor(QObject* parent = nullptr);

    State state() const { return _state; }

    QStringList details() const { return _details; }

    QString datasetDate() const;

    bool dataAvailable() const { return static_cast<bool>(_catalog); }

    QString dataSource() const;

    /// The folder shared with the separate airspace updater
    static QString dataFolder();

    /// The folder that AirspaceUpdater installs into
    static QString updateFolder();

    /// A folder the user can reach (on Android, a folder in the save path)
    QString extraDirectory() const { return _extraDirectory; }

    void setExtraDirectory(const QString& directory);

    State approachZone() const { return _approachZone; }

    int approachSeconds() const { return _approachSeconds; }

    QString approachDetail() const { return _approachDetail; }

    bool voiceAlerts() const { return _voiceAlerts; }

    /// Speaks when the vehicle enters or leaves a red or yellow zone.
    void setVoiceAlerts(bool voiceAlerts);

    /// Reads the newest data again, after it was added or updated.
    Q_INVOKABLE void reload();

    Q_INVOKABLE void resetVehicle(bool connected);
    /// @param velocityNorth, velocityEast In m/s, for the zones ahead
    Q_INVOKABLE void acceptPosition(const QGeoCoordinate& coordinate, qreal velocityNorth = 0, qreal velocityEast = 0);
    /// Speaks that the vehicle was stopped before a red zone.
    Q_INVOKABLE void announceStop();

    /// The "state" (Loading, MissingData, Clear, Yellow or Red) and "details" of a position, whatever the vehicle does
    Q_INVOKABLE QVariantMap lookup(const QGeoCoordinate& coordinate) const;

    /// What to draw in an area: "polygons" and "yellowLines" hold keys, which are valid until catalogChanged, and
    /// "limited" tells that some shapes were left out.
    Q_INVOKABLE QVariantMap mapPolygons(double south, double west, double north, double east) const;
    /// The "outer" ring and the "holes" of one of the polygons, empty for an unknown key
    Q_INVOKABLE QVariantMap mapPolygon(const QString& key) const;
    /// The path of one of the yellow lines, empty for an unknown key
    Q_INVOKABLE QVariantList mapYellowLine(const QString& key) const;

signals:
    void resultChanged();
    void catalogChanged();
    void extraDirectoryChanged();
    void voiceAlertsChanged();
    void zoneAnnounced(const QString& message);
    void approachChanged();
    void redAlert(const QStringList& newReasons);
    void yellowAlert(const QStringList& newReasons);
    /// The vehicle has to stop now to stay out of a red zone. Once for each approach.
    void stopNeeded();

private:
    void _applyPosition();
    void _setResult(State state, QStringList details = {});
    void _updateAnnouncedZone(State zone);
    void _announceZone(State zone);
    void _updateApproach(State zone);
    void _setApproach(State zone, int seconds = 0, const QString& detail = {});
    void _say(const QString& message);

    std::shared_ptr<const AirspaceCore::Catalog> _catalog;
    QString _extraDirectory;
    quint64 _loadSerial = 0;
    bool _started = false;
    State _state = Loading;
    bool _connected = false;
    bool _loadFinished = false;
    QGeoCoordinate _position;
    QTimer _positionTimeout;
    QPointF _velocity;  ///< East and north in m/s
    QSet<QString> _redHits;
    QSet<QString> _yellowHits;
    State _approachZone = Clear;
    int _approachSeconds = 0;
    QString _approachDetail;
    State _announcedApproach = Clear;
    bool _stopRequested = false;
    QTimer _approachOverTimer;
    bool _voiceAlerts = false;
    State _announcedZone = Clear;
    State _pendingZone = Clear;
    QTimer _leaveTimer;
    QStringList _details;
};

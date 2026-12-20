#pragma once

#include <memory>

#include <QtCore/QObject>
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
    Q_PROPERTY(State state READ state NOTIFY resultChanged)
    Q_PROPERTY(QStringList details READ details NOTIFY resultChanged)
    Q_PROPERTY(QString datasetDate READ datasetDate NOTIFY catalogChanged)
    Q_PROPERTY(bool dataAvailable READ dataAvailable NOTIFY catalogChanged)
    Q_PROPERTY(QString dataSource READ dataSource NOTIFY catalogChanged)
    Q_PROPERTY(QString dataFolder READ dataFolder CONSTANT)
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

    /// The folder shared with the airspace updater, read after the extra directory.
    static QString dataFolder();

    /// A folder the user can reach (on Android, a folder in the save path), read before the others.
    QString extraDirectory() const { return _extraDirectory; }

    void setExtraDirectory(const QString& directory);

    /// Reads the data again, after it was added or updated.
    Q_INVOKABLE void reload();

    Q_INVOKABLE void resetVehicle(bool connected);
    Q_INVOKABLE void acceptPosition(const QGeoCoordinate& coordinate);
    Q_INVOKABLE QVariantMap mapPolygons(double south, double west, double north, double east) const;

signals:
    void resultChanged();
    void catalogChanged();
    void extraDirectoryChanged();
    void redAlert(const QStringList& newReasons);

private:
    void _applyPosition();
    void _setResult(State state, QStringList details = {});

    std::shared_ptr<const AirspaceCore::Catalog> _catalog;
    QString _extraDirectory;
    quint64 _loadSerial = 0;
    bool _started = false;
    State _state = Loading;
    bool _connected = false;
    bool _loadFinished = false;
    QGeoCoordinate _position;
    QTimer _positionTimeout;
    QSet<QString> _redHits;
    QStringList _details;
};

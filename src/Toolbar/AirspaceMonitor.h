#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

class AirspaceMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(State state READ state NOTIFY resultChanged)
    Q_PROPERTY(QStringList details READ details NOTIFY resultChanged)
    Q_PROPERTY(QString datasetDate READ datasetDate NOTIFY resultChanged)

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

    Q_INVOKABLE void resetVehicle(bool connected);
    Q_INVOKABLE void acceptPosition(const QGeoCoordinate& coordinate);
    Q_INVOKABLE QVariantMap mapPolygons(double south, double west, double north, double east) const;

signals:
    void resultChanged();
    void catalogChanged();
    void redAlert(const QStringList& newReasons);

private:
    struct Catalog;
    void _applyPosition();
    void _setResult(State state, QStringList details = {});

    std::shared_ptr<const Catalog> _catalog;
    State _state = Loading;
    bool _connected = false;
    bool _loadFinished = false;
    QGeoCoordinate _position;
    QTimer _positionTimeout;
    QSet<QString> _redHits;
    QStringList _details;
};

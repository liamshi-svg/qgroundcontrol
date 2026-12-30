#pragma once

#include <QtCore/QObject>
#include <QtCore/QVector>
#include <QtCore/QPointF>
#include <QtCore/QTimer>
#include <QtQmlIntegration/QtQmlIntegration>

#include "MAVLinkMessageType.h"
#include "QGCMAVLinkTypes.h"

class Vehicle;

class VehicleObjectAvoidance : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
public:
    explicit VehicleObjectAvoidance(Vehicle* vehicle, QObject* parent = nullptr);

    Q_PROPERTY(bool             available   READ available      NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(bool             enabled     READ enabled        NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(QList<int>       distances   READ distances      NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(qreal            increment   READ increment      NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(int              minDistance READ minDistance    NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(int              maxDistance READ maxDistance    NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(qreal            angleOffset READ angleOffset    NOTIFY objectAvoidanceChanged)
    Q_PROPERTY(int              gridSize    READ gridSize       NOTIFY objectAvoidanceChanged)
    /// A companion computer reports that it steers around obstacles
    Q_PROPERTY(bool             plannerActive   READ plannerActive  NOTIFY plannerActiveChanged)
    /// Highest horizontal speed (m/s) the companion computer allows, NaN without a limit
    Q_PROPERTY(qreal            speedLimit      READ speedLimit     NOTIFY speedLimitChanged)

    //-- Start collision avoidance. Argument is minimum distance the vehicle should keep to all obstacles
    Q_INVOKABLE void    start   (int minDistance);
    //-- Stop collision avoidance.
    Q_INVOKABLE void    stop    ();
    //-- Object locations (in relationship to vehicle)
    Q_INVOKABLE QPointF grid    (int i);
    Q_INVOKABLE qreal   distance(int i);

    bool            available   () { return _distances.count() > 0; }
    bool            enabled     ();
    QList<int>      distances   () { return _distances; }
    qreal           increment   () const{ return _increment; }
    int             minDistance () const{ return _minDistance; }
    int             maxDistance () const{ return _maxDistance; }
    qreal           angleOffset () const{ return _angleOffset; }
    int             gridSize    () { return _objGrid.count(); }

    bool            plannerActive() const { return _plannerActive; }
    qreal           speedLimit  () const { return _speedLimit; }

    void            update      (mavlink_obstacle_distance_t* message);
    void            handleMessage(const mavlink_message_t& message);

signals:
    void            objectAvoidanceChanged  ();
    void            plannerActiveChanged    ();
    void            speedLimitChanged       ();

private:
    void            _setPlannerActive(bool active);
    void            _setSpeedLimit(qreal limit);

    QList<int>      _distances;
    QVector<QPointF>_objGrid;
    QVector<qreal>  _objDistance;
    qreal           _increment      = 0;
    int             _minDistance    = 0;
    int             _maxDistance    = 0;
    qreal           _angleOffset    = 0;
    Vehicle*        _vehicle        = nullptr;
    bool            _plannerActive  = false;
    qreal           _speedLimit     = qQNaN();
    QTimer          _plannerTimeout;
    QTimer          _speedLimitTimeout;

    static constexpr const char* kColPrevParam = "CP_DIST";
    static constexpr int kPlannerTimeoutMSecs = 3000;   ///< Both messages come once a second
};

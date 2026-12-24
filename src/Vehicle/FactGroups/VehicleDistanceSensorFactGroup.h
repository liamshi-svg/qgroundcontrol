#pragma once

#include <array>
#include <chrono>

#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>

#include "FactGroup.h"

class VehicleDistanceSensorFactGroup : public FactGroup
{
    Q_OBJECT
    Q_PROPERTY(Fact *rotationNone       READ rotationNone       CONSTANT)
    Q_PROPERTY(Fact *rotationYaw45      READ rotationYaw45      CONSTANT)
    Q_PROPERTY(Fact *rotationYaw90      READ rotationYaw90      CONSTANT)
    Q_PROPERTY(Fact *rotationYaw135     READ rotationYaw135     CONSTANT)
    Q_PROPERTY(Fact *rotationYaw180     READ rotationYaw180     CONSTANT)
    Q_PROPERTY(Fact *rotationYaw225     READ rotationYaw225     CONSTANT)
    Q_PROPERTY(Fact *rotationYaw270     READ rotationYaw270     CONSTANT)
    Q_PROPERTY(Fact *rotationYaw315     READ rotationYaw315     CONSTANT)
    Q_PROPERTY(Fact *rotationPitch90    READ rotationPitch90    CONSTANT)
    Q_PROPERTY(Fact *rotationPitch270   READ rotationPitch270   CONSTANT)
    Q_PROPERTY(Fact *minDistance        READ minDistance        CONSTANT)
    Q_PROPERTY(Fact *maxDistance        READ maxDistance        CONSTANT)
    Q_PROPERTY(bool proximityAvailable READ proximityAvailable NOTIFY proximityAvailableChanged)
    Q_PROPERTY(bool proximityStale READ proximityStale NOTIFY proximityStaleChanged)

public:
    explicit VehicleDistanceSensorFactGroup(QObject *parent = nullptr);

    Fact *rotationNone() { return &_rotationNoneFact; }
    Fact *rotationYaw45() { return &_rotationYaw45Fact; }
    Fact *rotationYaw90() { return &_rotationYaw90Fact; }
    Fact *rotationYaw135() { return &_rotationYaw135Fact; }
    Fact *rotationYaw180() { return &_rotationYaw180Fact; }
    Fact *rotationYaw225() { return &_rotationYaw225Fact; }
    Fact *rotationYaw270() { return &_rotationYaw270Fact; }
    Fact *rotationYaw315() { return &_rotationYaw315Fact; }
    Fact *rotationPitch90() { return &_rotationPitch90Fact; }
    Fact *rotationPitch270() { return &_rotationPitch270Fact; }
    Fact *minDistance() { return &_minDistanceFact; }
    Fact *maxDistance() { return &_maxDistanceFact; }

    /// A sensor which looks around the vehicle, not only up or down, has reported
    bool proximityAvailable() const { return _proximityAvailable; }

    /// Such sensors have reported, but none does any more
    bool proximityStale() const { return _proximityStale; }

    /// A direction not reported for this long has no value any more
    static constexpr std::chrono::milliseconds PROXIMITY_TIMEOUT{1500};

    // Overrides from FactGroup
    void handleMessage(Vehicle *vehicle, const mavlink_message_t &message) final;

signals:
    void proximityAvailableChanged(bool proximityAvailable);
    void proximityStaleChanged(bool proximityStale);

private slots:
    void _clearOutdated();

private:
    void _setProximityStale(bool stale);

    Fact _rotationNoneFact = Fact(0, QStringLiteral("rotationNone"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw45Fact = Fact(0, QStringLiteral("rotationYaw45"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw90Fact = Fact(0, QStringLiteral("rotationYaw90"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw135Fact = Fact(0, QStringLiteral("rotationYaw135"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw180Fact = Fact(0, QStringLiteral("rotationYaw180"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw225Fact = Fact(0, QStringLiteral("rotationYaw225"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw270Fact = Fact(0, QStringLiteral("rotationYaw270"), FactMetaData::valueTypeDouble);
    Fact _rotationYaw315Fact = Fact(0, QStringLiteral("rotationYaw315"), FactMetaData::valueTypeDouble);
    Fact _rotationPitch90Fact = Fact(0, QStringLiteral("rotationPitch90"), FactMetaData::valueTypeDouble);
    Fact _rotationPitch270Fact = Fact(0, QStringLiteral("rotationPitch270"), FactMetaData::valueTypeDouble);
    Fact _minDistanceFact = Fact(0, QStringLiteral("minDistance"), FactMetaData::valueTypeDouble);
    Fact _maxDistanceFact = Fact(0, QStringLiteral("maxDistance"), FactMetaData::valueTypeDouble);

    /// Clockwise from the nose, every 45 degrees
    const std::array<Fact*, 8> _sectorFacts{&_rotationNoneFact,   &_rotationYaw45Fact,  &_rotationYaw90Fact,
                                            &_rotationYaw135Fact, &_rotationYaw180Fact, &_rotationYaw225Fact,
                                            &_rotationYaw270Fact, &_rotationYaw315Fact};
    std::array<QElapsedTimer, 8> _sectorAges;
    QTimer _outdatedTimer;
    bool _proximityAvailable = false;
    bool _proximityStale = false;
};

#pragma once

#include <QtQmlIntegration/QtQmlIntegration>

#include "SettingsGroup.h"

class FlyViewSettings : public SettingsGroup
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
public:
    enum FlyViewStyle
    {
        VideoFirst = 0,
        Classic
    };
    Q_ENUM(FlyViewStyle)

    FlyViewSettings(QObject* parent = nullptr);

    DEFINE_SETTING_NAME_GROUP()

    DEFINE_SETTINGFACT(flyViewStyle)
    DEFINE_SETTINGFACT(geoMapDebugUI)
    DEFINE_SETTINGFACT(geoMapCameraMode)
    DEFINE_SETTINGFACT(geoMapCameraTilt)
    DEFINE_SETTINGFACT(guidedMinimumAltitude)
    DEFINE_SETTINGFACT(guidedMaximumAltitude)
    DEFINE_SETTINGFACT(showLogReplayStatusBar)
    DEFINE_SETTINGFACT(showAdditionalIndicatorsCompass)
    DEFINE_SETTINGFACT(lockNoseUpCompass)
    DEFINE_SETTINGFACT(maxGoToLocationDistance)
    DEFINE_SETTINGFACT(forwardFlightGoToLocationLoiterRad)
    DEFINE_SETTINGFACT(goToLocationRequiresConfirmInGuided)
    DEFINE_SETTINGFACT(keepMapCenteredOnVehicle)
    DEFINE_SETTINGFACT(followVehicleIn3D)
    DEFINE_SETTINGFACT(showSimpleCameraControl)
    DEFINE_SETTINGFACT(showObstacleDistanceOverlay)
    DEFINE_SETTINGFACT(updateHomePosition)
    DEFINE_SETTINGFACT(instrumentQmlFile2)
    DEFINE_SETTINGFACT(requestControlAllowTakeover)
    DEFINE_SETTINGFACT(requestControlTimeout)
    DEFINE_SETTINGFACT(enableAutomaticMissionPopups)
    DEFINE_SETTINGFACT(allowForceArm)
    DEFINE_SETTINGFACT(showGripperButton)
    DEFINE_SETTINGFACT(showObstacleRadar)
    DEFINE_SETTINGFACT(obstacleRadarSize)
    DEFINE_SETTINGFACT(obstacleDangerDistance)
    DEFINE_SETTINGFACT(obstacleCautionDistance)
    DEFINE_SETTINGFACT(obstacleSensorFov)
    DEFINE_SETTINGFACT(showObstacleVideoHints)
};

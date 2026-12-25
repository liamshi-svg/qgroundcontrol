import QtQuick
import QtLocation
import QtPositioning

import QGroundControl
import QGroundControl.Controls

/// Marker for displaying a vehicle location on the map
MapQuickItem {
    id: _root

    property var    vehicle                                                         /// Vehicle object
    property var    map
    property double heading:        vehicle ? vehicle.heading.value : Number.NaN    ///< Vehicle heading, NAN for none
    property real   size:           ScreenTools.defaultFontPixelHeight * 3          /// Default size for icon, most usage overrides this

    anchorPoint.x:  vehicleItem.width  / 2
    anchorPoint.y:  vehicleItem.height / 2
    visible:        coordinate.isValid

    property var    _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    property var    _map:           map
    property bool   _multiVehicle:  QGroundControl.multiVehicleManager.vehicles.count > 1

    sourceItem: Item {
        id:         vehicleItem
        width:      vehicleIcon.width
        height:     vehicleIcon.height
        opacity:    vehicle === _activeVehicle ? 1.0 : 0.5

        Repeater {
            model: vehicle ? vehicle.gimbalController.gimbals : []

            GimbalViewFan {
                property var gimbalYaw: object.absoluteYaw.rawValue

                anchors.centerIn:   vehicleItem
                width:              _root.size * 4
                height:             width
                rotation:           gimbalYaw
                visible:            vehicle && !isNaN(gimbalYaw) && QGroundControl.settingsManager.gimbalControllerSettings.showAzimuthIndicatorOnMap.rawValue
                opacity:            object === vehicle.gimbalController.activeGimbal ? 1.0 : 0.4
            }
        }

        Image {
            id:                 vehicleIcon
            source:             vehicle ? vehicle.vehicleImageOpaque : ""
            mipmap:             true
            width:              _root.size
            sourceSize.width:   _root.size
            fillMode:           Image.PreserveAspectFit
            transform: Rotation {
                origin.x:       vehicleIcon.width  / 2
                origin.y:       vehicleIcon.height / 2
                angle:          isNaN(heading) ? 0 : heading
            }
        }

        QGCMapLabel {
            id:                         vehicleLabel
            anchors.top:                parent.bottom
            anchors.horizontalCenter:   parent.horizontalCenter
            map:                        _map
            text:                       visible && vehicle ? qsTr("Vehicle %1").arg(vehicle.id) : ""
            font.pointSize:             ScreenTools.smallFontPointSize
            visible:                    _multiVehicle
        }
    }
}

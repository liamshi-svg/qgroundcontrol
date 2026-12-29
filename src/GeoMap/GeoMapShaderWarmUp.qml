import QtQuick
import QtQuick3D

import QGroundControl.GeoMap

/// The materials of the markers that only 3D mode draws, too small to see. Qt Quick 3D builds the shaders of a material
/// the first time it is drawn. On a tablet that blocks the application for most of a second, which must not happen when
/// the user switches to 3D in flight. Keep them as in GeoMapVehicleItem, GeoMapWaypointItem, GeoMapDropLine and
/// GeoMapADSBVehicleItem. Place inside the camera until it has been drawn.
Node {
    id: root

    required property real clipNear

    position: Qt.vector3d(0, 0, -2 * clipNear)
    scale: Qt.vector3d(clipNear * 0.000001, clipNear * 0.000001, clipNear * 0.000001)

    Repeater3D {
        model: [1, 0.5]     // the markers fade in

        delegate: Node {
            required property real modelData

            opacity: modelData

            Model {
                geometry: PaperPlaneGeometry {}
                materials: PrincipledMaterial {
                    vertexColorsEnabled: true
                    cullMode: Material.NoCulling
                }
            }

            Model {
                source: "#Sphere"
                materials: PrincipledMaterial {}
            }

            Model {
                source: "#Cylinder"
                materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting }
            }

            Model {
                source: "#Rectangle"
                materials: PrincipledMaterial {
                    lighting: PrincipledMaterial.NoLighting
                    alphaMode: PrincipledMaterial.Blend
                    cullMode: Material.NoCulling
                    baseColorMap: Texture { textureData: CheckerboardTextureData {} }
                }
            }
        }
    }
}

#include "Viewer3DSettings.h"

namespace {
// These strings are emitted by the generated Viewer3DSettings.qml from a JSON QML
// expression, so keep them visible to the regular source translation extractor.
[[maybe_unused]] constexpr const char* kViewer3DSettingsTranslationStrings[] = {
    QT_TRANSLATE_NOOP(
        "Viewer3DSettings",
        "The 3D View is deprecated and will be removed in a future release in favor of the GeoMap engine."),
    QT_TRANSLATE_NOOP("Viewer3DSettings", "OpenStreetMap files (*.osm)"),
    QT_TRANSLATE_NOOP("Viewer3DSettings", "All Files (*)"),
};
}  // namespace

DECLARE_SETTINGGROUP(Viewer3D, "Viewer3D")
{
#ifdef Q_OS_ANDROID
    // 3D view is disabled on Android (see QGCCorePlugin::adjustSettingMetaData);
    // hide the whole 3D View settings page
    setUserVisible(false);
#endif
}

DECLARE_SETTINGSFACT(Viewer3DSettings, enabled)
DECLARE_SETTINGSFACT(Viewer3DSettings, mapProvider)
DECLARE_SETTINGSFACT(Viewer3DSettings, osmFilePath)
DECLARE_SETTINGSFACT(Viewer3DSettings, buildingLevelHeight)
DECLARE_SETTINGSFACT(Viewer3DSettings, altitudeBias)
DECLARE_SETTINGSFACT(Viewer3DSettings, keepSceneAlive)

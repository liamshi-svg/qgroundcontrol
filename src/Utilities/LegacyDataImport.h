#pragma once

#include <QtCore/QString>

/// Copies user data that earlier releases stored under QGroundControl's organization name or under the application
/// name "QGroundControl Daily". The originals are left in place, because an installed QGroundControl may use them.
namespace LegacyDataImport {

struct Paths
{
    QString settingsFile;
    QString configDir;
    QString mapCacheDir;
};

/// Locations the running application uses under the given organization name
[[nodiscard]] Paths pathsForOrganization(const QString& organization);

/// Locations an application of the given name uses under the given organization name
[[nodiscard]] Paths pathsForApplication(const QString& organization, const QString& application);

/// Copies the settings file and the files kept beside it, unless the destination already has settings.
/// Must run before anything writes QSettings.
void importSettings(const Paths& from, const Paths& to);

/// Copies the offline map database, unless the destination already has one. Must run before the map engine opens its
/// database and while no other instance is writing to the source.
void importMapCache(const Paths& from, const Paths& to);

/// Copies the files of the save folder that earlier releases kept under the name "QGroundControl Daily" into
/// the one named after the running application. Existing files are kept and the originals stay. A marker file in the
/// destination records that it was done, so files the user deletes later do not come back. Meant to run off the main
/// thread, because the folder can hold large videos.
void importSaveFolder(const QString& source, const QString& destination);

/// Same, for the folders of this application and the legacy name inside the given root folder
void importSaveFolder(const QString& rootPath);

/// Same as above, from the legacy organization name to the current one
void importSettings();
void importMapCache();

}  // namespace LegacyDataImport

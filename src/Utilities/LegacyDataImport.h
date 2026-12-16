#pragma once

#include <QtCore/QString>

/// Copies user data that releases up to v1.1.1 stored under QGroundControl's organization name. The originals are
/// left in place, because an installed QGroundControl uses the same files.
namespace LegacyDataImport {

struct Paths
{
    QString settingsFile;
    QString configDir;
    QString mapCacheDir;
};

/// Locations the running application uses under the given organization name
[[nodiscard]] Paths pathsForOrganization(const QString& organization);

/// Copies the settings file and the files kept beside it, unless the destination already has settings.
/// Must run before anything writes QSettings.
void importSettings(const Paths& from, const Paths& to);

/// Copies the offline map database, unless the destination already has one. Must run before the map engine opens its
/// database and while no other instance is writing to the source.
void importMapCache(const Paths& from, const Paths& to);

/// Same as above, from the legacy organization name to the current one
void importSettings();
void importMapCache();

}  // namespace LegacyDataImport

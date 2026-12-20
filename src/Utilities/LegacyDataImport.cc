#include "LegacyDataImport.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QStorageInfo>

#include "QGCLoggingCategory.h"
#include "qgc_version.h"

QGC_LOGGING_CATEGORY(LegacyDataImportLog, "Utilities.LegacyDataImport")

namespace LegacyDataImport {

namespace {

constexpr QLatin1StringView kLegacyOrganization = QLatin1StringView("QGroundControl");
constexpr QLatin1StringView kLegacyApplication = QLatin1StringView("QGroundControl Daily");
constexpr QLatin1StringView kMapDatabase = QLatin1StringView("qgcMapCache.db");

/// Copies through a temporary name, so that an interrupted copy never looks like a complete file.
/// @return false only if a file had to be copied and could not be
bool copyIfMissing(const QString& source, const QString& destination)
{
    if (!QFile::exists(source) || QFile::exists(destination)) {
        return true;
    }

    const QString partial = destination + QStringLiteral(".import");
    (void) QFile::remove(partial);
    if (!QDir().mkpath(QFileInfo(destination).path()) || !QFile::copy(source, partial) ||
        !QFile::rename(partial, destination)) {
        (void) QFile::remove(partial);
        qCWarning(LegacyDataImportLog) << "Could not copy" << source << "to" << destination;
        return false;
    }
    qCDebug(LegacyDataImportLog) << "Copied" << source << "to" << destination;
    return true;
}

}  // namespace

Paths pathsForOrganization(const QString& organization)
{
    return pathsForApplication(organization, QCoreApplication::applicationName());
}

Paths pathsForApplication(const QString& organization, const QString& application)
{
    const QString currentOrganization = QCoreApplication::organizationName();
    const QString currentApplication = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(organization);
    QCoreApplication::setApplicationName(application);

    Paths paths;
    // Apple platforms name the settings file after the organization domain, so there it is the same for both names.
    paths.settingsFile = QSettings().fileName();
    paths.configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    paths.mapCacheDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#else
    paths.mapCacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#endif
    paths.mapCacheDir += QStringLiteral("/QGCMapCache");

    QCoreApplication::setOrganizationName(currentOrganization);
    QCoreApplication::setApplicationName(currentApplication);
    return paths;
}

void importSettings(const Paths& from, const Paths& to)
{
    if ((from.settingsFile != to.settingsFile) && QFile::exists(to.settingsFile)) {
        return;
    }

    const QDir fromDir = QFileInfo(from.settingsFile).dir();
    const QDir toDir = QFileInfo(to.settingsFile).dir();
    for (const QString& name :
         {QStringLiteral("ParameterFactMetaData.json"), QStringLiteral("PX4AirframeFactMetaData.xml")}) {
        (void) copyIfMissing(fromDir.filePath(name), toDir.filePath(name));
    }

    const QString joystickMappings = QStringLiteral("gamecontrollerdb.txt");
    (void) copyIfMissing(QDir(from.configDir).filePath(joystickMappings),
                         QDir(to.configDir).filePath(joystickMappings));

    // Last, because its presence marks the import as done
    (void) copyIfMissing(from.settingsFile, to.settingsFile);
}

void importMapCache(const Paths& from, const Paths& to)
{
    const QString source = QDir(from.mapCacheDir).filePath(kMapDatabase);
    const QString destination = QDir(to.mapCacheDir).filePath(kMapDatabase);
    if (!QFile::exists(source) || QFile::exists(destination)) {
        return;
    }
    if (!QDir().mkpath(to.mapCacheDir)) {
        qCWarning(LegacyDataImportLog) << "Could not create" << to.mapCacheDir;
        return;
    }

    // After a crash the write-ahead log still holds tiles that are not in the database file
    const QString walSuffix = QStringLiteral("-wal");
    const qint64 requiredBytes = QFileInfo(source).size() + QFileInfo(source + walSuffix).size();
    const qint64 availableBytes = QStorageInfo(to.mapCacheDir).bytesAvailable();
    if ((availableBytes >= 0) && (availableBytes / 2 < requiredBytes)) {
        qCWarning(LegacyDataImportLog) << "Not enough disk space to copy the offline map cache, bytes required:"
                                       << requiredBytes << "available:" << availableBytes;
        return;
    }

    // SQLite would replay a log left without its database into the next database created there
    (void) QFile::remove(destination + walSuffix);
    if (!copyIfMissing(source + walSuffix, destination + walSuffix) || !copyIfMissing(source, destination)) {
        (void) QFile::remove(destination + walSuffix);
    }
}

void importSettings()
{
    const QString organization = QStringLiteral(QGC_ORG_NAME);
    const Paths to = pathsForApplication(organization, QStringLiteral(QGC_APP_STORAGE_NAME));
    // The first source that has settings wins; once the destination has settings the later ones do nothing
    importSettings(pathsForApplication(organization, kLegacyApplication), to);
    importSettings(pathsForApplication(kLegacyOrganization, kLegacyApplication), to);
}

void importMapCache()
{
    const QString organization = QStringLiteral(QGC_ORG_NAME);
    const Paths to = pathsForApplication(organization, QStringLiteral(QGC_APP_STORAGE_NAME));
    importMapCache(pathsForApplication(organization, kLegacyApplication), to);
    importMapCache(pathsForApplication(kLegacyOrganization, kLegacyApplication), to);
}

}  // namespace LegacyDataImport

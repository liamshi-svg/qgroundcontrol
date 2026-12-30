#pragma once

#include <optional>

#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>

namespace AirspaceCore {

/// The public GIS of the Civil Aeronautics Administration
inline const QString kServiceUrl =
    QStringLiteral("https://dronegis.caa.gov.tw/server/rest/services/Hosted/UAV_fs/FeatureServer");

/// What the public GIS reports about one layer. The service has no "last changed" stamp for the whole layer,
/// so a layer is compared by its number of zones, the newest edit time and the sum of the object IDs.
struct LayerFingerprint
{
    qint64 count = 0;
    qint64 lastEdited = 0;
    qint64 idSum = 0;

    bool operator==(const LayerFingerprint& other) const = default;
};

struct Fingerprint
{
    LayerFingerprint red;
    LayerFingerprint yellow;

    bool operator==(const Fingerprint& other) const = default;

    QJsonObject toJson() const;
    static std::optional<Fingerprint> fromJson(const QJsonObject& object);
};

enum class StageStatus
{
    Ok,
    FolderMissing,
    CreateFolderFailed,
    MissingFile,
    CopyFailed,
    WriteFailed,
    InvalidData,
    InstallFailed
};

struct StageResult
{
    StageStatus status = StageStatus::Ok;
    QString detail;

    bool ok() const { return status == StageStatus::Ok; }
};

struct InstalledInfo
{
    bool hasManifest = false;
    QString retrievedAt;
    std::optional<Fingerprint> fingerprint;

    QString date() const { return retrievedAt.left(10); }
};

enum class Freshness
{
    NoData,   // nothing is installed
    Unknown,  // installed, but without a fingerprint to compare
    UpToDate,
    Newer     // the server has something different
};

/// Compares what is installed with what the server reports. Geometry edits that leave the newest edit time,
/// the number of zones and the object IDs unchanged are not detected.
Freshness compareWithRemote(const InstalledInfo& installed, const Fingerprint& remote);

/// The folder shared by TTGCS and the updater: <local data folder>/<organization>/airspace. It does not depend on
/// the application name, which differs between stable and daily builds.
QString sharedDataDirectory(const QString& organization);

/// Reads the answer to a statistics query (count as "n", newest edit as "m", ID sum as "s") for one layer.
std::optional<LayerFingerprint> layerFingerprintFromStatistics(const QJsonObject& answer);

/// Joins the GeoJSON pages of one layer into a FeatureCollection. Features get the ID caa-gis-<layer>-<objectid>
/// and are sorted by object ID. Features the loader would reject are left out and counted in @a dropped.
QJsonObject buildCollection(const QList<QJsonObject>& pages, int layer, int* dropped = nullptr);

QJsonObject buildManifest(const QString& retrievedAt, int redCount, int yellowCount, int droppedCount,
                          const Fingerprint& fingerprint);

/// The current time with its offset from UTC, as the manifest records it.
QString nowWithOffset();

InstalledInfo readInstalled(const QString& directory);

/// Writes red.geojson, yellow.geojson and source-manifest.json into the folder.
StageResult writeDataset(const QString& directory, const QJsonObject& red, const QJsonObject& yellow,
                         const QJsonObject& manifest);

/// Copies the three files from a folder into the staging folder. Both the deployed names and the names that
/// sync_gis.py writes (caa-footprints, yellow-footprints, manifest) are accepted.
StageResult copyDatasetFromFolder(const QString& source, const QString& staging);

/// Copies the three files of a data set into a folder the user chose. Only those three files are replaced; nothing
/// else in the folder is touched.
StageResult exportDataset(const QString& source, const QString& folder);

/// Checks that the loader accepts what is in the staging folder. A folder that fails is removed.
StageResult validateStaged(const QString& staging);

/// Puts the staged folder in place of the target. The old data stays when that fails.
StageResult installStaged(const QString& staging, const QString& target);

}  // namespace AirspaceCore

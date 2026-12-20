#include "AirspaceDataset.h"

#include <algorithm>

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSet>
#include <QtCore/QStandardPaths>

#include "AirspaceCatalog.h"

namespace AirspaceCore {

namespace {

const QString kRedFile = QStringLiteral("red.geojson");
const QString kYellowFile = QStringLiteral("yellow.geojson");
const QString kManifestFile = QStringLiteral("source-manifest.json");

struct SourceFile
{
    QString deployedName;
    QStringList names;
};

const QList<SourceFile>& sourceFiles()
{
    static const QList<SourceFile> files{{kRedFile, {kRedFile, QStringLiteral("caa-footprints.geojson")}},
                                         {kYellowFile, {kYellowFile, QStringLiteral("yellow-footprints.geojson")}},
                                         {kManifestFile, {kManifestFile, QStringLiteral("manifest.json")}}};
    return files;
}

QJsonObject layerToJson(const LayerFingerprint& layer)
{
    return {{QStringLiteral("count"), layer.count},
            {QStringLiteral("last_edited"), layer.lastEdited},
            {QStringLiteral("id_sum"), layer.idSum}};
}

std::optional<LayerFingerprint> layerFromJson(const QJsonObject& object)
{
    if (!object.contains(QStringLiteral("count")) || !object.contains(QStringLiteral("last_edited")) ||
        !object.contains(QStringLiteral("id_sum"))) {
        return std::nullopt;
    }
    return LayerFingerprint{object.value(QStringLiteral("count")).toVariant().toLongLong(),
                            object.value(QStringLiteral("last_edited")).toVariant().toLongLong(),
                            object.value(QStringLiteral("id_sum")).toVariant().toLongLong()};
}

bool writeJsonFile(const QString& path, const QJsonObject& object)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return file.write(bytes) == bytes.size();
}

}  // namespace

QJsonObject Fingerprint::toJson() const
{
    return {{QStringLiteral("red"), layerToJson(red)}, {QStringLiteral("yellow"), layerToJson(yellow)}};
}

std::optional<Fingerprint> Fingerprint::fromJson(const QJsonObject& object)
{
    const auto red = layerFromJson(object.value(QStringLiteral("red")).toObject());
    const auto yellow = layerFromJson(object.value(QStringLiteral("yellow")).toObject());
    if (!red || !yellow) {
        return std::nullopt;
    }
    return Fingerprint{*red, *yellow};
}

QString sharedDataDirectory(const QString& organization)
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(root).filePath(organization + QStringLiteral("/airspace"));
}

std::optional<LayerFingerprint> layerFingerprintFromStatistics(const QJsonObject& answer)
{
    const QJsonArray features = answer.value(QStringLiteral("features")).toArray();
    if (features.size() != 1) {
        return std::nullopt;
    }
    const QJsonObject attributes = features.first().toObject().value(QStringLiteral("attributes")).toObject();
    if (!attributes.contains(QStringLiteral("n")) || !attributes.contains(QStringLiteral("s"))) {
        return std::nullopt;
    }
    return LayerFingerprint{attributes.value(QStringLiteral("n")).toVariant().toLongLong(),
                            attributes.value(QStringLiteral("m")).toVariant().toLongLong(),
                            attributes.value(QStringLiteral("s")).toVariant().toLongLong()};
}

QJsonObject buildCollection(const QList<QJsonObject>& pages, int layer, int* dropped)
{
    QList<QPair<qint64, QJsonObject>> kept;
    QSet<qint64> seen;
    int droppedCount = 0;
    for (const QJsonObject& page : pages) {
        for (const QJsonValue& value : page.value(QStringLiteral("features")).toArray()) {
            QJsonObject feature = value.toObject();
            const QJsonObject properties = feature.value(QStringLiteral("properties")).toObject();
            const QJsonValue objectId = properties.contains(QStringLiteral("objectid"))
                                            ? properties.value(QStringLiteral("objectid"))
                                            : properties.value(QStringLiteral("OBJECTID"));
            const qint64 id = objectId.toVariant().toLongLong();
            if (objectId.isUndefined() || seen.contains(id)) {
                ++droppedCount;
                continue;
            }
            seen.insert(id);
            feature.insert(QStringLiteral("id"), QStringLiteral("caa-gis-%1-%2").arg(layer).arg(id));
            if (!Catalog::isUsableFeature(feature)) {
                ++droppedCount;
                continue;
            }
            kept.append({id, feature});
        }
    }
    std::sort(kept.begin(), kept.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    QJsonArray features;
    for (const auto& entry : kept) {
        features.append(entry.second);
    }
    if (dropped) {
        *dropped = droppedCount;
    }
    return {{QStringLiteral("type"), QStringLiteral("FeatureCollection")}, {QStringLiteral("features"), features}};
}

QJsonObject buildManifest(const QString& retrievedAt, int redCount, int yellowCount, int droppedCount,
                          const Fingerprint& fingerprint)
{
    return {{QStringLiteral("retrieved_at"), retrievedAt},
            {QStringLiteral("publisher"), QStringLiteral("交通部民用航空局公開 GIS")},
            {QStringLiteral("source"),
             QStringLiteral("https://dronegis.caa.gov.tw/server/rest/services/Hosted/UAV_fs/FeatureServer")},
            {QStringLiteral("legal_conditions_evaluated"), false},
            {QStringLiteral("dropped_invalid_features"), droppedCount},
            {QStringLiteral("fingerprint"), fingerprint.toJson()},
            {QStringLiteral("red"), QJsonObject{{QStringLiteral("loaded_count"), redCount}}},
            {QStringLiteral("yellow"), QJsonObject{{QStringLiteral("loaded_count"), yellowCount}}}};
}

Freshness compareWithRemote(const InstalledInfo& installed, const Fingerprint& remote)
{
    if (!installed.hasManifest) {
        return Freshness::NoData;
    }
    if (!installed.fingerprint) {
        return Freshness::Unknown;
    }
    return *installed.fingerprint == remote ? Freshness::UpToDate : Freshness::Newer;
}

QString nowWithOffset()
{
    const QDateTime now = QDateTime::currentDateTime();
    return now.toOffsetFromUtc(now.offsetFromUtc()).toString(Qt::ISODate);
}

InstalledInfo readInstalled(const QString& directory)
{
    InstalledInfo info;
    const QJsonObject manifest = Catalog::readObject(QDir(directory).filePath(kManifestFile));
    if (manifest.isEmpty()) {
        return info;
    }
    info.hasManifest = true;
    info.retrievedAt = manifest.value(QStringLiteral("retrieved_at")).toString();
    info.fingerprint = Fingerprint::fromJson(manifest.value(QStringLiteral("fingerprint")).toObject());
    return info;
}

StageResult writeDataset(const QString& directory, const QJsonObject& red, const QJsonObject& yellow,
                         const QJsonObject& manifest)
{
    if (!QDir().mkpath(directory)) {
        return {StageStatus::CreateFolderFailed, directory};
    }
    const QDir dir(directory);
    if (!writeJsonFile(dir.filePath(kRedFile), red) || !writeJsonFile(dir.filePath(kYellowFile), yellow) ||
        !writeJsonFile(dir.filePath(kManifestFile), manifest)) {
        return {StageStatus::WriteFailed, directory};
    }
    return {};
}

StageResult copyDatasetFromFolder(const QString& source, const QString& staging)
{
    const QDir sourceDir(source);
    if (!sourceDir.exists()) {
        return {StageStatus::FolderMissing, source};
    }
    QDir(staging).removeRecursively();
    if (!QDir().mkpath(staging)) {
        return {StageStatus::CreateFolderFailed, staging};
    }

    for (const SourceFile& file : sourceFiles()) {
        QString found;
        for (const QString& name : file.names) {
            if (QFileInfo(sourceDir.filePath(name)).isFile()) {
                found = sourceDir.filePath(name);
                break;
            }
        }
        if (found.isEmpty()) {
            QDir(staging).removeRecursively();
            return {StageStatus::MissingFile, file.names.join(QStringLiteral(" / "))};
        }
        if (!QFile::copy(found, QDir(staging).filePath(file.deployedName))) {
            QDir(staging).removeRecursively();
            return {StageStatus::CopyFailed, QFileInfo(found).fileName()};
        }
    }
    return {};
}

StageResult exportDataset(const QString& source, const QString& folder)
{
    if (!QDir().mkpath(folder)) {
        return {StageStatus::CreateFolderFailed, folder};
    }
    for (const SourceFile& file : sourceFiles()) {
        const QString destination = QDir(folder).filePath(file.deployedName);
        QFile::remove(destination);
        if (!QFile::copy(QDir(source).filePath(file.deployedName), destination)) {
            return {StageStatus::CopyFailed, file.deployedName};
        }
    }
    return {};
}

StageResult validateStaged(const QString& staging)
{
    if (!Catalog::validateDirectory(staging)) {
        QDir(staging).removeRecursively();
        return {StageStatus::InvalidData, staging};
    }
    return {};
}

StageResult installStaged(const QString& staging, const QString& target)
{
    const QString previous = target + QStringLiteral(".previous");
    QDir(previous).removeRecursively();
    const bool hadTarget = QFileInfo::exists(target);
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
        return {StageStatus::CreateFolderFailed, target};
    }
    if (hadTarget && !QDir().rename(target, previous)) {
        return {StageStatus::InstallFailed, target};
    }
    if (!QDir().rename(staging, target)) {
        if (hadTarget) {
            QDir().rename(previous, target);
        }
        return {StageStatus::InstallFailed, target};
    }
    QDir(previous).removeRecursively();
    return {};
}

}  // namespace AirspaceCore

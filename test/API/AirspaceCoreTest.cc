#include "AirspaceCoreTest.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>

#include "AirspaceCatalog.h"
#include "AirspaceDataset.h"
#include "AirspaceMonitor.h"

UT_REGISTER_TEST(AirspaceCoreTest, TestLabel::Unit)

using namespace AirspaceCore;

namespace {

constexpr int kTimeoutMs = 15000;

QString polygonLayer(const QString& id)
{
    return QStringLiteral(
               R"({"type":"FeatureCollection","features":[{"type":"Feature","id":"%1","properties":{"name":"Zone %1"},)"
               R"("geometry":{"type":"Polygon","coordinates":[[[120,24],[121,24],[121,25],[120,25],[120,24]]]}}]})")
        .arg(id);
}

bool writeFile(const QString& path, const QString& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    return file.write(bytes) == bytes.size();
}

QString manifest(const QString& date, int redCount)
{
    return QStringLiteral(
               R"({"retrieved_at":"%1T10:00:00+08:00","red":{"loaded_count":%2},"yellow":{"loaded_count":1}})")
        .arg(date)
        .arg(redCount);
}

/// Writes a data set into a folder, with the file names of the deployed folder or those sync_gis.py writes.
bool writeDataset(const QString& folder, bool syncNames, const QString& date, int redCount = 1)
{
    const QDir dir(folder);
    return writeFile(dir.filePath(syncNames ? QStringLiteral("caa-footprints.geojson") : QStringLiteral("red.geojson")),
                     polygonLayer(QStringLiteral("red-1"))) &&
           writeFile(
               dir.filePath(syncNames ? QStringLiteral("yellow-footprints.geojson") : QStringLiteral("yellow.geojson")),
               polygonLayer(QStringLiteral("yellow-1"))) &&
           writeFile(dir.filePath(syncNames ? QStringLiteral("manifest.json") : QStringLiteral("source-manifest.json")),
                     manifest(date, redCount));
}

void removeSharedFolders()
{
    const QString folder = AirspaceMonitor::dataFolder();
    for (const QString& path : {folder, folder + QStringLiteral(".staging"), folder + QStringLiteral(".previous")}) {
        QDir(path).removeRecursively();
    }
}

QJsonObject feature(int objectId, const QString& type, const QJsonArray& coordinates)
{
    return {{QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("properties"), QJsonObject{{QStringLiteral("objectid"), objectId}}},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), type}, {QStringLiteral("coordinates"), coordinates}}}};
}

QJsonObject page(const QList<QJsonObject>& features)
{
    QJsonArray array;
    for (const auto& f : features) {
        array.append(f);
    }
    return {{QStringLiteral("type"), QStringLiteral("FeatureCollection")}, {QStringLiteral("features"), array}};
}

}  // namespace

void AirspaceCoreTest::init()
{
    UnitTest::init();
    QStandardPaths::setTestModeEnabled(true);
    removeSharedFolders();
}

void AirspaceCoreTest::cleanup()
{
    removeSharedFolders();
    QStandardPaths::setTestModeEnabled(false);
    UnitTest::cleanup();
}

void AirspaceCoreTest::_testNoDataMeansUnavailable()
{
    AirspaceMonitor monitor;
    QTRY_COMPARE_WITH_TIMEOUT(monitor.state(), AirspaceMonitor::MissingData, kTimeoutMs);
    QVERIFY(!monitor.dataAvailable());
    QVERIFY(monitor.datasetDate().isEmpty());
    QVERIFY(monitor.dataSource().isEmpty());
}

void AirspaceCoreTest::_testSharedFolderAndExtraDirectory()
{
    QVERIFY(QDir().mkpath(AirspaceMonitor::dataFolder()));
    QVERIFY(writeDataset(AirspaceMonitor::dataFolder(), false, QStringLiteral("2026-11-12")));

    AirspaceMonitor monitor;
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QCOMPARE(monitor.datasetDate(), QStringLiteral("2026-11-12"));
    QCOMPARE(QDir(monitor.dataSource()).canonicalPath(), QDir(AirspaceMonitor::dataFolder()).canonicalPath());

    QTemporaryDir extra;
    QVERIFY(extra.isValid());
    QVERIFY(writeDataset(extra.path(), false, QStringLiteral("2026-12-20")));
    monitor.setExtraDirectory(extra.path());
    QTRY_COMPARE_WITH_TIMEOUT(monitor.datasetDate(), QStringLiteral("2026-12-20"), kTimeoutMs);
    QCOMPARE(QDir(monitor.dataSource()).canonicalPath(), QDir(extra.path()).canonicalPath());
}

void AirspaceCoreTest::_testReloadPicksUpNewData()
{
    AirspaceMonitor monitor;
    QTRY_COMPARE_WITH_TIMEOUT(monitor.state(), AirspaceMonitor::MissingData, kTimeoutMs);

    QVERIFY(QDir().mkpath(AirspaceMonitor::dataFolder()));
    QVERIFY(writeDataset(AirspaceMonitor::dataFolder(), false, QStringLiteral("2026-12-01")));
    QVERIFY(!monitor.dataAvailable());
    monitor.reload();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QCOMPARE(monitor.datasetDate(), QStringLiteral("2026-12-01"));
}

void AirspaceCoreTest::_testMapShapesByKey()
{
    QVERIFY(QDir().mkpath(AirspaceMonitor::dataFolder()));
    QVERIFY(writeDataset(AirspaceMonitor::dataFolder(), false, QStringLiteral("2026-11-12")));
    AirspaceMonitor monitor;
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);

    const QVariantMap shapes = monitor.mapPolygons(23, 119, 26, 122);
    QCOMPARE(shapes.value(QStringLiteral("limited")).toBool(), false);
    const QStringList polygons = shapes.value(QStringLiteral("polygons")).toStringList();
    const QStringList yellowLines = shapes.value(QStringLiteral("yellowLines")).toStringList();
    QCOMPARE(polygons.size(), 1);
    QCOMPARE(yellowLines.size(), 1);

    // A moved view gives the same shapes the same keys
    QCOMPARE(monitor.mapPolygons(23.5, 119.5, 26, 122), shapes);
    QVERIFY(monitor.mapPolygons(10, 100, 11, 101).value(QStringLiteral("polygons")).toList().isEmpty());

    // The map closes the ring of a polygon itself, but not the path of a line
    const QVariantMap polygon = monitor.mapPolygon(polygons.first());
    QCOMPARE(polygon.value(QStringLiteral("outer")).toList().size(), 4);
    QVERIFY(polygon.value(QStringLiteral("holes")).toList().isEmpty());
    const QVariantList line = monitor.mapYellowLine(yellowLines.first());
    QCOMPARE(line.size(), 5);
    QCOMPARE(line.first().value<QGeoCoordinate>(), QGeoCoordinate(24, 120));

    for (const QString& key : {QString(), QStringLiteral("9/0/0"), QStringLiteral("0/0/9"), QStringLiteral("-1/0/0")}) {
        QVERIFY(monitor.mapPolygon(key).isEmpty());
        QVERIFY(monitor.mapYellowLine(key).isEmpty());
    }
}

void AirspaceCoreTest::_testBuildCollection()
{
    const QJsonArray square{QJsonArray{QJsonArray{120, 24}, QJsonArray{121, 24}, QJsonArray{121, 25},
                                       QJsonArray{120, 25}, QJsonArray{120, 24}}};
    const QJsonArray openRing{QJsonArray{QJsonArray{120, 24}, QJsonArray{121, 24}, QJsonArray{121, 25}}};

    expectLogMessage("qgc.airspace.data", QtWarningMsg, QRegularExpression(QStringLiteral("invalid polygon ring")));
    expectLogMessage("qgc.airspace.data", QtWarningMsg, QRegularExpression(QStringLiteral("unsupported geometry")));
    int dropped = -1;
    const QJsonObject collection = buildCollection(
        {page({feature(7, QStringLiteral("Polygon"), square), feature(3, QStringLiteral("Polygon"), openRing)}),
         page({feature(5, QStringLiteral("Polygon"), square), feature(7, QStringLiteral("Polygon"), square),
               feature(9, QStringLiteral("Point"), square)})},
        1, &dropped);
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();

    const QJsonArray features = collection.value(QStringLiteral("features")).toArray();
    QCOMPARE(collection.value(QStringLiteral("type")).toString(), QStringLiteral("FeatureCollection"));
    QCOMPARE(features.size(), 2);
    QCOMPARE(features[0].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("caa-gis-1-5"));
    QCOMPARE(features[1].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("caa-gis-1-7"));
    // The open ring, the point and the second feature with object ID 7 are left out
    QCOMPARE(dropped, 3);
}

void AirspaceCoreTest::_testFingerprintRoundTrip()
{
    const Fingerprint fingerprint{{4956, 1776662307000, 224276361}, {128, 1717319707000, 149952}};
    const QJsonObject written = buildManifest(QStringLiteral("2026-12-20T10:00:00+08:00"), 4956, 128, 0, fingerprint);

    QCOMPARE(written.value(QStringLiteral("legal_conditions_evaluated")).toBool(true), false);
    QCOMPARE(written.value(QStringLiteral("retrieved_at")).toString(), QStringLiteral("2026-12-20T10:00:00+08:00"));
    const auto read = Fingerprint::fromJson(written.value(QStringLiteral("fingerprint")).toObject());
    QVERIFY(read.has_value());
    QVERIFY(*read == fingerprint);

    Fingerprint changed = fingerprint;
    changed.red.lastEdited += 1;
    QVERIFY(!(*read == changed));
    QVERIFY(!Fingerprint::fromJson(QJsonObject()).has_value());

    // A manifest without a fingerprint, like the earlier snapshot, has none to compare
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QVERIFY(writeDataset(folder.path(), false, QStringLiteral("2026-11-12")));
    const InstalledInfo info = readInstalled(folder.path());
    QVERIFY(info.hasManifest);
    QCOMPARE(info.date(), QStringLiteral("2026-11-12"));
    QVERIFY(!info.fingerprint.has_value());
    QVERIFY(!readInstalled(folder.path() + QStringLiteral("/missing")).hasManifest);

    QVERIFY(nowWithOffset().contains(QRegularExpression(QStringLiteral(R"([+-]\d\d:\d\d$|Z$)"))));
}

void AirspaceCoreTest::_testStatisticsAnswer()
{
    const QJsonDocument answer =
        QJsonDocument::fromJson(R"({"features":[{"attributes":{"s":224276361,"m":1776662307000,"n":4956}}]})");
    const auto layer = layerFingerprintFromStatistics(answer.object());
    QVERIFY(layer.has_value());
    QCOMPARE(layer->count, 4956);
    QCOMPARE(layer->lastEdited, 1776662307000);
    QCOMPARE(layer->idSum, 224276361);

    QVERIFY(!layerFingerprintFromStatistics(QJsonObject()).has_value());
    QVERIFY(!layerFingerprintFromStatistics(QJsonDocument::fromJson(R"({"features":[]})").object()).has_value());
}

void AirspaceCoreTest::_testCopyAcceptsBothFileNames_data()
{
    QTest::addColumn<bool>("syncNames");

    QTest::newRow("deployed names") << false;
    QTest::newRow("sync_gis.py names") << true;
}

void AirspaceCoreTest::_testCopyAcceptsBothFileNames()
{
    QFETCH(bool, syncNames);

    QTemporaryDir source;
    QTemporaryDir work;
    QVERIFY(source.isValid() && work.isValid());
    QVERIFY(writeDataset(source.path(), syncNames, QStringLiteral("2026-12-01")));

    const QString staging = work.filePath(QStringLiteral("staging"));
    const QString target = work.filePath(QStringLiteral("airspace"));
    QVERIFY(copyDatasetFromFolder(source.path(), staging).ok());
    QVERIFY(validateStaged(staging).ok());
    QVERIFY(installStaged(staging, target).ok());

    for (const QString& name :
         {QStringLiteral("red.geojson"), QStringLiteral("yellow.geojson"), QStringLiteral("source-manifest.json")}) {
        QVERIFY2(QDir(target).exists(name), qPrintable(name));
    }
    QVERIFY(!QDir(staging).exists());
    QCOMPARE(readInstalled(target).date(), QStringLiteral("2026-12-01"));
}

void AirspaceCoreTest::_testMissingFileIsReported()
{
    QTemporaryDir source;
    QTemporaryDir work;
    QVERIFY(source.isValid() && work.isValid());
    QVERIFY(writeDataset(source.path(), false, QStringLiteral("2026-12-01")));
    QVERIFY(QFile::remove(QDir(source.path()).filePath(QStringLiteral("yellow.geojson"))));

    const StageResult missing = copyDatasetFromFolder(source.path(), work.filePath(QStringLiteral("staging")));
    QCOMPARE(missing.status, StageStatus::MissingFile);
    QVERIFY2(missing.detail.contains(QStringLiteral("yellow.geojson")), qPrintable(missing.detail));
    QVERIFY(!QDir(work.filePath(QStringLiteral("staging"))).exists());

    QCOMPARE(copyDatasetFromFolder(source.path() + QStringLiteral("/none"), work.filePath(QStringLiteral("s"))).status,
             StageStatus::FolderMissing);
}

void AirspaceCoreTest::_testBadDataIsRejectedAndEarlierDataStays()
{
    QTemporaryDir work;
    QVERIFY(work.isValid());
    const QString target = work.filePath(QStringLiteral("airspace"));

    QTemporaryDir good;
    QVERIFY(good.isValid());
    QVERIFY(writeDataset(good.path(), false, QStringLiteral("2026-11-12")));
    const QString stagingGood = work.filePath(QStringLiteral("staging-good"));
    QVERIFY(copyDatasetFromFolder(good.path(), stagingGood).ok());
    QVERIFY(installStaged(stagingGood, target).ok());

    // The manifest announces two red zones, the file holds one
    QTemporaryDir bad;
    QVERIFY(bad.isValid());
    QVERIFY(writeDataset(bad.path(), false, QStringLiteral("2026-12-20"), 2));
    const QString stagingBad = work.filePath(QStringLiteral("staging-bad"));
    QVERIFY(copyDatasetFromFolder(bad.path(), stagingBad).ok());
    expectLogMessage("qgc.airspace.data", QtWarningMsg, QRegularExpression(QStringLiteral("feature count")));
    expectLogMessage("qgc.airspace.data", QtWarningMsg,
                     QRegularExpression(QStringLiteral("Could not load airspace data")));
    const StageResult rejected = validateStaged(stagingBad);
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();

    QCOMPARE(rejected.status, StageStatus::InvalidData);
    QVERIFY(!QDir(stagingBad).exists());
    QCOMPARE(readInstalled(target).date(), QStringLiteral("2026-11-12"));
    QVERIFY(Catalog::validateDirectory(target));
    QVERIFY(!QDir(target + QStringLiteral(".previous")).exists());
}

void AirspaceCoreTest::_testFreshness()
{
    const Fingerprint remote{{4956, 1776662307000, 224276361}, {128, 1717319707000, 149952}};

    InstalledInfo installed;
    QCOMPARE(compareWithRemote(installed, remote), Freshness::NoData);

    installed.hasManifest = true;
    QCOMPARE(compareWithRemote(installed, remote), Freshness::Unknown);

    installed.fingerprint = remote;
    QCOMPARE(compareWithRemote(installed, remote), Freshness::UpToDate);

    Fingerprint edited = remote;
    edited.yellow.lastEdited += 1000;
    QCOMPARE(compareWithRemote(installed, edited), Freshness::Newer);

    Fingerprint added = remote;
    added.red.count += 1;
    added.red.idSum += 99999;
    QCOMPARE(compareWithRemote(installed, added), Freshness::Newer);
}

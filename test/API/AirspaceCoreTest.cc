#include "AirspaceCoreTest.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtTest/QSignalSpy>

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

const QGeoCoordinate kOutside(26, 122);
const QGeoCoordinate kInYellow(24.2, 120.2);
const QGeoCoordinate kInRed(24.5, 120.5);

/// Installs a small red zone inside the yellow zone.
bool writeNestedZones()
{
    const QString folder = AirspaceMonitor::dataFolder();
    return QDir().mkpath(folder) && writeDataset(folder, false, QStringLiteral("2026-11-12")) &&
           writeFile(QDir(folder).filePath(QStringLiteral("red.geojson")),
                     QStringLiteral(R"({"type":"FeatureCollection","features":[{"type":"Feature","id":"red-1",)"
                                    R"("properties":{"name":"Red"},"geometry":{"type":"Polygon","coordinates":)"
                                    R"([[[120.4,24.4],[120.6,24.4],[120.6,24.6],[120.4,24.6],[120.4,24.4]]]}}]})"));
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

void AirspaceCoreTest::_testNewestDataIsUsed()
{
    QTemporaryDir extra;
    QVERIFY(extra.isValid());
    QVERIFY(QDir().mkpath(AirspaceMonitor::dataFolder()));
    QVERIFY(writeDataset(AirspaceMonitor::dataFolder(), false, QStringLiteral("2026-12-20")));

    AirspaceMonitor monitor;
    monitor.setExtraDirectory(extra.path());
    // Older data, and data dated by a clock that was years ahead
    for (const QString& date : {QStringLiteral("2026-11-12"), QStringLiteral("2099-01-01")}) {
        QVERIFY(writeDataset(extra.path(), false, date));
        QSignalSpy loaded(&monitor, &AirspaceMonitor::catalogChanged);
        monitor.reload();
        QVERIFY(loaded.wait(kTimeoutMs));
        QCOMPARE(monitor.datasetDate(), QStringLiteral("2026-12-20"));
    }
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

void AirspaceCoreTest::_testLookup()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    const auto state = [&monitor](const QGeoCoordinate& coordinate) {
        return monitor.lookup(coordinate).value(QStringLiteral("state")).toInt();
    };
    QCOMPARE(state(kInRed), static_cast<int>(AirspaceMonitor::Loading));
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    monitor.resetVehicle(true);
    monitor.acceptPosition(kOutside);
    QSignalSpy redSpy(&monitor, &AirspaceMonitor::redAlert);
    QSignalSpy yellowSpy(&monitor, &AirspaceMonitor::yellowAlert);

    QCOMPARE(state(kInRed), static_cast<int>(AirspaceMonitor::Red));
    QCOMPARE(state(kInYellow), static_cast<int>(AirspaceMonitor::Yellow));
    QCOMPARE(state(kOutside), static_cast<int>(AirspaceMonitor::Clear));
    const QStringList details = monitor.lookup(kInRed).value(QStringLiteral("details")).toStringList();
    QCOMPARE(details, QStringList({QStringLiteral("Red"), QStringLiteral("Zone yellow-1")}));
    QVERIFY(monitor.lookup(kOutside).value(QStringLiteral("details")).toStringList().isEmpty());

    // The vehicle is still outside
    QCOMPARE(monitor.state(), AirspaceMonitor::Clear);
    QCOMPARE(redSpy.count(), 0);
    QCOMPARE(yellowSpy.count(), 0);
}

void AirspaceCoreTest::_testZoneAnnouncements()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    monitor.setVoiceAlerts(true);
    monitor._leaveTimer.setInterval(50);
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QSignalSpy spy(&monitor, &AirspaceMonitor::zoneAnnounced);
    monitor.resetVehicle(true);

    monitor.acceptPosition(kOutside);
    QCOMPARE(spy.count(), 0);
    monitor.acceptPosition(kInYellow);
    QCOMPARE(spy.count(), 1);
    QVERIFY(spy.last().first().toString().contains(QStringLiteral("entered a restricted zone")));
    monitor.acceptPosition(kInRed);
    QCOMPARE(spy.count(), 2);
    QVERIFY(spy.last().first().toString().contains(QStringLiteral("entered a no-fly zone")));

    monitor.acceptPosition(kInYellow);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 3, kTimeoutMs);
    QVERIFY(spy.last().first().toString().contains(QStringLiteral("is in a restricted zone")));
    monitor.acceptPosition(kOutside);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 4, kTimeoutMs);
    QVERIFY(spy.last().first().toString().contains(QStringLiteral("left the restricted zone")));

    monitor.setVoiceAlerts(false);
    monitor.acceptPosition(kInRed);
    QCOMPARE(monitor.state(), AirspaceMonitor::Red);
    QCOMPARE(spy.count(), 4);
    monitor.setVoiceAlerts(true);
    QCOMPARE(spy.count(), 5);
}

void AirspaceCoreTest::_testZoneAnnouncementsAtBoundary()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    monitor.setVoiceAlerts(true);
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QSignalSpy spy(&monitor, &AirspaceMonitor::zoneAnnounced);
    monitor.resetVehicle(true);

    for (int i = 0; i < 5; ++i) {
        monitor.acceptPosition(kInRed);
        monitor.acceptPosition(kInYellow);
        QVERIFY(monitor._leaveTimer.isActive());
    }
    monitor.acceptPosition(kInRed);
    QVERIFY(!monitor._leaveTimer.isActive());
    QCOMPARE(spy.count(), 1);

    monitor.resetVehicle(false);
    monitor.resetVehicle(true);
    monitor.acceptPosition(kInRed);
    QCOMPARE(spy.count(), 2);
}

void AirspaceCoreTest::_testApproach()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    monitor.setVoiceAlerts(true);
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QSignalSpy spy(&monitor, &AirspaceMonitor::zoneAnnounced);
    monitor.resetVehicle(true);

    // About 111 m south of the yellow zone
    const QGeoCoordinate southOfYellow(23.999, 120.5);
    monitor.acceptPosition(southOfYellow, -10, 0);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Clear);
    monitor.acceptPosition(southOfYellow, 5, 0);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Clear);
    monitor.acceptPosition(southOfYellow, 10, 0);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Yellow);
    QCOMPARE(monitor.approachSeconds(), 12);
    QVERIFY(monitor.approachDetail().contains(QStringLiteral("yellow-1")));
    QCOMPARE(spy.count(), 1);
    QVERIFY(spy.last().first().toString().contains(QStringLiteral("restricted zone ahead")));

    // A wavering course does not repeat it
    monitor.acceptPosition(southOfYellow, 0, 10);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Clear);
    monitor.acceptPosition(southOfYellow, 10, 0);
    QCOMPARE(spy.count(), 1);

    // About 102 m west of the red zone, inside the yellow one
    monitor.acceptPosition(QGeoCoordinate(24.5, 120.399), 0, 10);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Red);
    QCOMPARE(monitor.approachSeconds(), 11);
    QCOMPARE(spy.count(), 3);

    monitor.acceptPosition(kInRed, 0, 10);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Clear);
}

void AirspaceCoreTest::_testStopBeforeRedZone()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QSignalSpy spy(&monitor, &AirspaceMonitor::stopNeeded);
    monitor.resetVehicle(true);
    monitor._approachOverTimer.setInterval(50);

    // At 10 m/s it takes 60 m
    monitor.acceptPosition(QGeoCoordinate(24.399, 120.5), 10, 0);
    QCOMPARE(monitor.approachZone(), AirspaceMonitor::Red);
    QCOMPARE(spy.count(), 0);
    monitor.acceptPosition(QGeoCoordinate(24.3995, 120.5), 10, 0);
    QCOMPARE(spy.count(), 1);
    monitor.acceptPosition(QGeoCoordinate(24.3997, 120.5), 9, 0);
    QCOMPARE(spy.count(), 1);

    // Going on after the stop is a new approach
    monitor.acceptPosition(QGeoCoordinate(24.3998, 120.5), 0, 0);
    QTRY_VERIFY_WITH_TIMEOUT(!monitor._stopRequested, kTimeoutMs);
    monitor.acceptPosition(QGeoCoordinate(24.3997, 120.5), 3, 0);
    QCOMPARE(spy.count(), 1);
    monitor.acceptPosition(QGeoCoordinate(24.3998, 120.5), 3, 0);
    QCOMPARE(spy.count(), 2);

    // The margin holds for a slow vehicle too
    monitor.resetVehicle(true);
    monitor.acceptPosition(QGeoCoordinate(24.3997, 120.5), 1, 0);
    QCOMPARE(spy.count(), 2);
    monitor.acceptPosition(QGeoCoordinate(24.39982, 120.5), 1, 0);
    QCOMPARE(spy.count(), 3);

    // Neither along the boundary nor out of the zone
    monitor.resetVehicle(true);
    monitor.acceptPosition(QGeoCoordinate(24.3999, 120.5), 0, 10);
    monitor.acceptPosition(kInRed, 10, 0);
    QCOMPARE(spy.count(), 3);
}

void AirspaceCoreTest::_testYellowReasons()
{
    QVERIFY(writeNestedZones());
    AirspaceMonitor monitor;
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kTimeoutMs);
    QSignalSpy spy(&monitor, &AirspaceMonitor::yellowAlert);
    monitor.resetVehicle(true);
    monitor.acceptPosition(kInYellow);
    monitor.acceptPosition(QGeoCoordinate(24.21, 120.21));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().first().toStringList().size(), 1);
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

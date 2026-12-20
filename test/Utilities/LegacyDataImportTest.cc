#include "LegacyDataImportTest.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>

#include "LegacyDataImport.h"

using LegacyDataImport::Paths;

namespace {

Paths importTestPaths(const QTemporaryDir& root, const QString& organization)
{
    return {.settingsFile = root.filePath(organization + QStringLiteral("/App.ini")),
            .configDir = root.filePath(organization + QStringLiteral("/App")),
            .mapCacheDir = root.filePath(organization + QStringLiteral("/App/cache/QGCMapCache"))};
}

bool writeImportTestFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly) &&
           (file.write(contents) == contents.size());
}

QByteArray readImportTestFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}  // namespace

void LegacyDataImportTest::_organizationSelectsPaths()
{
    const QString organization = QCoreApplication::organizationName();
    const Paths first = LegacyDataImport::pathsForOrganization(QStringLiteral("FirstOrg"));
    const Paths second = LegacyDataImport::pathsForOrganization(QStringLiteral("SecondOrg"));

    QCOMPARE(QCoreApplication::organizationName(), organization);
    QVERIFY(first.mapCacheDir.contains(QStringLiteral("FirstOrg")));
    QVERIFY(second.mapCacheDir.contains(QStringLiteral("SecondOrg")));
}

void LegacyDataImportTest::_applicationSelectsPaths()
{
    const QString organization = QCoreApplication::organizationName();
    const QString application = QCoreApplication::applicationName();
    const Paths daily = LegacyDataImport::pathsForApplication(QStringLiteral("SomeOrg"), QStringLiteral("Daily App"));
    const Paths fixed = LegacyDataImport::pathsForApplication(QStringLiteral("SomeOrg"), QStringLiteral("Fixed App"));

    QCOMPARE(QCoreApplication::organizationName(), organization);
    QCOMPARE(QCoreApplication::applicationName(), application);
    QVERIFY(daily.settingsFile.contains(QStringLiteral("Daily App")));
    QVERIFY(fixed.settingsFile.contains(QStringLiteral("Fixed App")));
    QVERIFY(daily.settingsFile != fixed.settingsFile);
}

void LegacyDataImportTest::_importSettingsCopiesAndKeepsOriginals()
{
    const QTemporaryDir root;
    QVERIFY(root.isValid());
    const Paths from = importTestPaths(root, QStringLiteral("Old"));
    const Paths to = importTestPaths(root, QStringLiteral("New"));
    const QStringList files = {QStringLiteral("App.ini"), QStringLiteral("ParameterFactMetaData.json"),
                               QStringLiteral("PX4AirframeFactMetaData.xml"),
                               QStringLiteral("App/gamecontrollerdb.txt")};
    for (const QString& file : files) {
        QVERIFY(writeImportTestFile(root.filePath(QStringLiteral("Old/") + file), file.toUtf8()));
    }
    QVERIFY(writeImportTestFile(root.filePath(QStringLiteral("Old/Unrelated.ini")), "unrelated"));

    LegacyDataImport::importSettings(from, to);

    for (const QString& file : files) {
        QCOMPARE(readImportTestFile(root.filePath(QStringLiteral("New/") + file)), file.toUtf8());
        QCOMPARE(readImportTestFile(root.filePath(QStringLiteral("Old/") + file)), file.toUtf8());
    }
    QCOMPARE(QDir(root.filePath(QStringLiteral("New"))).entryList(QDir::Files).size(), 3);
}

void LegacyDataImportTest::_importSettingsKeepsExistingSettings()
{
    const QTemporaryDir root;
    QVERIFY(root.isValid());
    const Paths from = importTestPaths(root, QStringLiteral("Old"));
    const Paths to = importTestPaths(root, QStringLiteral("New"));
    QVERIFY(writeImportTestFile(from.settingsFile, "old"));
    QVERIFY(writeImportTestFile(root.filePath(QStringLiteral("Old/ParameterFactMetaData.json")), "old"));
    QVERIFY(writeImportTestFile(to.settingsFile, "new"));

    LegacyDataImport::importSettings(from, to);

    QCOMPARE(readImportTestFile(to.settingsFile), QByteArray("new"));
    QVERIFY(!QFile::exists(root.filePath(QStringLiteral("New/ParameterFactMetaData.json"))));
}

void LegacyDataImportTest::_importMapCacheCopiesDatabaseAndLog()
{
    const QTemporaryDir root;
    QVERIFY(root.isValid());
    const Paths from = importTestPaths(root, QStringLiteral("Old"));
    const Paths to = importTestPaths(root, QStringLiteral("New"));
    const QString database = QStringLiteral("/qgcMapCache.db");
    const QString log = database + QStringLiteral("-wal");
    QVERIFY(writeImportTestFile(from.mapCacheDir + database, "database"));
    QVERIFY(writeImportTestFile(from.mapCacheDir + log, "log"));
    QVERIFY(writeImportTestFile(to.mapCacheDir + log, "stale"));

    LegacyDataImport::importMapCache(from, to);

    QCOMPARE(readImportTestFile(to.mapCacheDir + database), QByteArray("database"));
    QCOMPARE(readImportTestFile(to.mapCacheDir + log), QByteArray("log"));
    QCOMPARE(readImportTestFile(from.mapCacheDir + database), QByteArray("database"));
    QCOMPARE(readImportTestFile(from.mapCacheDir + log), QByteArray("log"));
}

void LegacyDataImportTest::_importMapCacheKeepsExistingDatabase()
{
    const QTemporaryDir root;
    QVERIFY(root.isValid());
    const Paths from = importTestPaths(root, QStringLiteral("Old"));
    const Paths to = importTestPaths(root, QStringLiteral("New"));
    const QString database = QStringLiteral("/qgcMapCache.db");
    const QString log = database + QStringLiteral("-wal");
    QVERIFY(writeImportTestFile(from.mapCacheDir + database, "old"));
    QVERIFY(writeImportTestFile(to.mapCacheDir + database, "new"));
    QVERIFY(writeImportTestFile(to.mapCacheDir + log, "new log"));

    LegacyDataImport::importMapCache(from, to);

    QCOMPARE(readImportTestFile(to.mapCacheDir + database), QByteArray("new"));
    QCOMPARE(readImportTestFile(to.mapCacheDir + log), QByteArray("new log"));
}

void LegacyDataImportTest::_importWithoutLegacyDataCreatesNothing()
{
    const QTemporaryDir root;
    QVERIFY(root.isValid());
    const Paths from = importTestPaths(root, QStringLiteral("Old"));
    const Paths to = importTestPaths(root, QStringLiteral("New"));

    LegacyDataImport::importSettings(from, to);
    LegacyDataImport::importMapCache(from, to);

    QVERIFY(QDir(root.path()).isEmpty());
}

QGC_REGISTER_PORTABLE_TEST(LegacyDataImportTest, TestLabel::Unit, TestLabel::Utilities)

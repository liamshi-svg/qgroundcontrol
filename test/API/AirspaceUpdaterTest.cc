#include "AirspaceUpdaterTest.h"

#include <QtCore/QDir>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtTest/QSignalSpy>

#include "AirspaceCatalog.h"
#include "AirspaceDataset.h"
#include "AirspaceMonitor.h"
#include "AirspaceUpdater.h"

UT_REGISTER_TEST(AirspaceUpdaterTest, TestLabel::Unit)

namespace {

constexpr int kUpdaterTimeoutMs = 15000;

/// Answers the queries of the updater like the public GIS, with two layers of small square zones.
class GisServer : public QTcpServer
{
public:
    int zoneCount = 150;
    bool failing = false;
    bool shortPages = false;
    int pageRequests = 0;

    GisServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* const socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    const QList<QByteArray> request = socket->readLine().split(' ');
                    (void) socket->readAll();
                    const QByteArray body =
                        QJsonDocument(_answer(QUrl(QString::fromLatin1(request.value(1))))).toJson();
                    socket->write((failing ? "HTTP/1.1 500 Error" : "HTTP/1.1 200 OK") +
                                  QByteArray("\r\nConnection: close\r\nContent-Length: ") +
                                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

    AirspaceCore::Fingerprint fingerprint() const
    {
        const AirspaceCore::LayerFingerprint layer{zoneCount, 1000, (zoneCount * (zoneCount + 1)) / 2};
        return {layer, layer};
    }

private:
    QJsonObject _answer(const QUrl& url)
    {
        const QUrlQuery query(url);
        if (query.hasQueryItem(QStringLiteral("outStatistics"))) {
            const AirspaceCore::LayerFingerprint layer = fingerprint().red;
            const QJsonObject attributes{{QStringLiteral("n"), layer.count},
                                         {QStringLiteral("m"), layer.lastEdited},
                                         {QStringLiteral("s"), layer.idSum}};
            return {{QStringLiteral("features"), QJsonArray{QJsonObject{{QStringLiteral("attributes"), attributes}}}}};
        }
        if (query.hasQueryItem(QStringLiteral("returnIdsOnly"))) {
            QJsonArray ids;
            for (int id = 1; id <= zoneCount; ++id) {
                ids.append(id);
            }
            return {{QStringLiteral("objectIds"), ids}};
        }
        ++pageRequests;
        QStringList ids =
            query.queryItemValue(QStringLiteral("objectIds"), QUrl::FullyDecoded).split(u',', Qt::SkipEmptyParts);
        if (shortPages) {
            ids.removeLast();
        }
        QJsonArray features;
        for (const QString& id : std::as_const(ids)) {
            const double west = 120. + (id.toInt() * 0.001);
            const QJsonArray ring{QJsonArray{west, 24.}, QJsonArray{west + 0.001, 24.}, QJsonArray{west, 24.001},
                                  QJsonArray{west, 24.}};
            const QJsonObject geometry{{QStringLiteral("type"), QStringLiteral("Polygon")},
                                       {QStringLiteral("coordinates"), QJsonArray{ring}}};
            features.append(
                QJsonObject{{QStringLiteral("type"), QStringLiteral("Feature")},
                            {QStringLiteral("properties"), QJsonObject{{QStringLiteral("objectid"), id.toInt()}}},
                            {QStringLiteral("geometry"), geometry}});
        }
        return {{QStringLiteral("type"), QStringLiteral("FeatureCollection")}, {QStringLiteral("features"), features}};
    }
};

void removeUpdateFolders()
{
    for (const QString& suffix : {QString(), QStringLiteral(".staging"), QStringLiteral(".previous")}) {
        QDir(AirspaceMonitor::updateFolder() + suffix).removeRecursively();
    }
}

}  // namespace

void AirspaceUpdaterTest::init()
{
    UnitTest::init();
    QStandardPaths::setTestModeEnabled(true);
    removeUpdateFolders();
}

void AirspaceUpdaterTest::cleanup()
{
    removeUpdateFolders();
    QStandardPaths::setTestModeEnabled(false);
    UnitTest::cleanup();
}

void AirspaceUpdaterTest::_testBundledDataLoads()
{
    const QString folder = QStringLiteral(":/airspace");
    const auto installed = AirspaceCore::readInstalled(folder);
    QVERIFY(installed.fingerprint.has_value());

    const auto catalog = AirspaceCore::Catalog::load({folder});
    QVERIFY(catalog);
    QCOMPARE(catalog->red.size(), installed.fingerprint->red.count);
    QCOMPARE(catalog->yellow.size(), installed.fingerprint->yellow.count);
    // The middle of the runway of Taipei Songshan Airport
    QVERIFY(!AirspaceCore::Catalog::hits(catalog->red, QPointF(121.5525, 25.0697)).isEmpty());
}

void AirspaceUpdaterTest::_testDownloadsNewData()
{
    GisServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    AirspaceUpdater updater;
    updater._fetcher.setServiceUrl(server.url());
    QSignalSpy updated(&updater, &AirspaceUpdater::updated);

    updater.check();
    QVERIFY(updater.busy());
    QTRY_COMPARE_WITH_TIMEOUT(updated.count(), 1, kUpdaterTimeoutMs);
    QVERIFY(!updater.busy());
    // Two pages for each layer
    QCOMPARE(server.pageRequests, 4);

    const auto installed = AirspaceCore::readInstalled(AirspaceMonitor::updateFolder());
    QVERIFY(installed.fingerprint.has_value());
    QVERIFY(*installed.fingerprint == server.fingerprint());
    AirspaceMonitor monitor;
    QTRY_VERIFY_WITH_TIMEOUT(monitor.dataAvailable(), kUpdaterTimeoutMs);
    QCOMPARE(QDir(monitor.dataSource()), QDir(AirspaceMonitor::updateFolder()));
}

void AirspaceUpdaterTest::_testUpToDateDownloadsNothing()
{
    GisServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    AirspaceUpdater updater;
    updater._fetcher.setServiceUrl(server.url());
    updater.setCurrentFolder(AirspaceMonitor::updateFolder());
    QSignalSpy updated(&updater, &AirspaceUpdater::updated);
    updater.check();
    QTRY_COMPARE_WITH_TIMEOUT(updated.count(), 1, kUpdaterTimeoutMs);
    server.pageRequests = 0;

    updater.check();
    QTRY_VERIFY_WITH_TIMEOUT(!updater.busy(), kUpdaterTimeoutMs);
    QCOMPARE(server.pageRequests, 0);
    QCOMPARE(updated.count(), 1);
}

void AirspaceUpdaterTest::_testFailureKeepsData_data()
{
    QTest::addColumn<QString>("failure");
    QTest::newRow("server error") << QStringLiteral("error");
    QTest::newRow("page with a missing zone") << QStringLiteral("short");
    QTest::newRow("most zones gone") << QStringLiteral("shrunk");
}

void AirspaceUpdaterTest::_testFailureKeepsData()
{
    QFETCH(QString, failure);
    GisServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    AirspaceUpdater updater;
    updater._fetcher.setServiceUrl(server.url());
    updater.setCurrentFolder(AirspaceMonitor::updateFolder());
    QSignalSpy updated(&updater, &AirspaceUpdater::updated);
    updater.check();
    QTRY_COMPARE_WITH_TIMEOUT(updated.count(), 1, kUpdaterTimeoutMs);
    const auto before = AirspaceCore::readInstalled(AirspaceMonitor::updateFolder());

    server.failing = failure == QStringLiteral("error");
    server.shortPages = failure == QStringLiteral("short");
    server.zoneCount = failure == QStringLiteral("shrunk") ? 20 : 160;
    ignoreLogMessage("qgc.airspace.data", QtWarningMsg, QRegularExpression(QStringLiteral("Could not update")));
    updater.check();
    QTRY_VERIFY_WITH_TIMEOUT(!updater.busy(), kUpdaterTimeoutMs);

    QCOMPARE(updated.count(), 1);
    const auto after = AirspaceCore::readInstalled(AirspaceMonitor::updateFolder());
    QCOMPARE(after.retrievedAt, before.retrievedAt);
    QVERIFY(after.fingerprint == before.fingerprint);
}

void AirspaceUpdaterTest::_testPausedInFlight()
{
    GisServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    AirspaceUpdater updater;
    updater._fetcher.setServiceUrl(server.url());
    QSignalSpy updated(&updater, &AirspaceUpdater::updated);

    updater.check();
    updater.setPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(!updater.busy(), kUpdaterTimeoutMs);
    updater.check();
    QVERIFY(!updater.busy());
    QCOMPARE(updated.count(), 0);

    // The check that was given up is made up for as soon as the flight is over
    updater.setAutomatic(true);
    updater.setPaused(false);
    updater._checkIfDue();
    QTRY_COMPARE_WITH_TIMEOUT(updated.count(), 1, kUpdaterTimeoutMs);
}

#include "AirspaceFetcher.h"

#include <algorithm>
#include <functional>

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QDir>
#include <QtCore/QFutureWatcher>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include "AirspaceCatalog.h"

using namespace AirspaceCore;

namespace {

const QString kServiceUrl =
    QStringLiteral("https://dronegis.caa.gov.tw/server/rest/services/Hosted/UAV_fs/FeatureServer");
constexpr int kLayerNumbers[2] = {1, 2};
constexpr qsizetype kPageSize = 100;
constexpr int kTransferTimeoutMs = 30000;

struct Answer
{
    AirspaceFetcher::Code code = AirspaceFetcher::Code::Ok;
    QString detail;
    QJsonObject object;
};

/// Runs a GET request and hands over the parsed JSON, or the reason it failed.
void getJson(QNetworkAccessManager* network, const QUrl& url, QObject* context, std::function<void(Answer)> handler)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(kTransferTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("TTGCS-AirspaceUpdater"));
    QNetworkReply* reply = network->get(request);
    QObject::connect(reply, &QNetworkReply::finished, context, [reply, handler]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            handler({AirspaceFetcher::Code::NetworkError, reply->errorString(), {}});
            return;
        }
        QJsonParseError parseError;
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll(), &parseError).object();
        if (parseError.error != QJsonParseError::NoError || object.isEmpty() ||
            object.contains(QStringLiteral("error"))) {
            handler({AirspaceFetcher::Code::BadAnswer, {}, {}});
            return;
        }
        handler({AirspaceFetcher::Code::Ok, {}, object});
    });
}

QUrl layerQueryUrl(int layer, const QList<QPair<QString, QString>>& items)
{
    // The statistics parameter is JSON, so every key and value is encoded in full.
    QStringList parts;
    for (const auto& item : items) {
        parts.append(QString::fromLatin1(QUrl::toPercentEncoding(item.first)) + u'=' +
                     QString::fromLatin1(QUrl::toPercentEncoding(item.second)));
    }
    QUrl url(QStringLiteral("%1/%2/query").arg(kServiceUrl).arg(layer));
    url.setQuery(parts.join(u'&'), QUrl::StrictMode);
    return url;
}

QUrl fingerprintUrl(int layer)
{
    const QString statistics =
        QStringLiteral(R"([{"statisticType":"count","onStatisticField":"objectid","outStatisticFieldName":"n"},)"
                       R"({"statisticType":"max","onStatisticField":"last_edited_date","outStatisticFieldName":"m"},)"
                       R"({"statisticType":"sum","onStatisticField":"objectid","outStatisticFieldName":"s"}])");
    return layerQueryUrl(layer, {{QStringLiteral("where"), QStringLiteral("1=1")},
                                 {QStringLiteral("outStatistics"), statistics},
                                 {QStringLiteral("f"), QStringLiteral("json")}});
}

}  // namespace

struct AirspaceFetcher::Job
{
    QString stagingDirectory;
    Fingerprint before;
    QList<qint64> ids[2];
    QList<QJsonObject> pages[2];
    qsizetype total = 0;
    qsizetype done = 0;
};

AirspaceFetcher::AirspaceFetcher(QObject* parent)
    : QObject(parent)
    , _network(new QNetworkAccessManager(this))
{}

void AirspaceFetcher::_fingerprint(const FingerprintHandler& handler)
{
    getJson(_network, fingerprintUrl(kLayerNumbers[0]), this, [this, handler](const Answer& red) {
        if (red.code != Code::Ok) {
            handler(red.code, red.detail, {});
            return;
        }
        getJson(_network, fingerprintUrl(kLayerNumbers[1]), this, [handler, red](const Answer& yellow) {
            if (yellow.code != Code::Ok) {
                handler(yellow.code, yellow.detail, {});
                return;
            }
            const auto redPrint = layerFingerprintFromStatistics(red.object);
            const auto yellowPrint = layerFingerprintFromStatistics(yellow.object);
            if (!redPrint || !yellowPrint) {
                handler(Code::BadAnswer, {}, {});
                return;
            }
            handler(Code::Ok, {}, Fingerprint{*redPrint, *yellowPrint});
        });
    });
}

void AirspaceFetcher::checkRemote()
{
    if (_busy) {
        return;
    }
    _busy = true;
    _fingerprint([this](Code code, const QString& detail, const Fingerprint& fingerprint) {
        _busy = false;
        emit remoteChecked(code, detail, fingerprint);
    });
}

void AirspaceFetcher::download(const QString& stagingDirectory)
{
    if (_busy) {
        return;
    }
    _busy = true;
    auto job = std::make_shared<Job>();
    job->stagingDirectory = stagingDirectory;
    _fingerprint([this, job](Code code, const QString& detail, const Fingerprint& fingerprint) {
        if (code != Code::Ok) {
            _fail(job, code, detail);
            return;
        }
        job->before = fingerprint;
        _requestIds(job, 0);
    });
}

void AirspaceFetcher::_fail(const std::shared_ptr<Job>& job, Code code, const QString& detail)
{
    Q_UNUSED(job)
    _busy = false;
    Outcome outcome;
    outcome.code = code;
    outcome.detail = detail;
    emit downloadFinished(outcome);
}

void AirspaceFetcher::_requestIds(const std::shared_ptr<Job>& job, int layerIndex)
{
    const QUrl url =
        layerQueryUrl(kLayerNumbers[layerIndex], {{QStringLiteral("where"), QStringLiteral("1=1")},
                                                  {QStringLiteral("returnIdsOnly"), QStringLiteral("true")},
                                                  {QStringLiteral("f"), QStringLiteral("json")}});
    getJson(_network, url, this, [this, job, layerIndex](const Answer& answer) {
        if (answer.code != Code::Ok) {
            _fail(job, answer.code, answer.detail);
            return;
        }
        QList<qint64> ids;
        for (const QJsonValue& value : answer.object.value(QStringLiteral("objectIds")).toArray()) {
            ids.append(value.toVariant().toLongLong());
        }
        std::sort(ids.begin(), ids.end());
        if (ids.isEmpty()) {
            _fail(job, Code::NoData, {});
            return;
        }
        job->ids[layerIndex] = ids;
        job->total += ids.size();
        if (layerIndex == 0) {
            _requestIds(job, 1);
        } else {
            _requestPages(job, 0, 0);
        }
    });
}

void AirspaceFetcher::_requestPages(const std::shared_ptr<Job>& job, int layerIndex, qsizetype offset)
{
    const QList<qint64>& ids = job->ids[layerIndex];
    if (offset >= ids.size()) {
        if (layerIndex == 0) {
            _requestPages(job, 1, 0);
        } else {
            // The layers can change while pages are being read. Ask again and compare before using them.
            _fingerprint([this, job](Code code, const QString& detail, const Fingerprint& fingerprint) {
                if (code != Code::Ok) {
                    _fail(job, code, detail);
                } else if (!(fingerprint == job->before)) {
                    _fail(job, Code::Changed, {});
                } else {
                    _finishDownload(job);
                }
            });
        }
        return;
    }

    QStringList chunk;
    for (qsizetype i = offset; i < std::min(offset + kPageSize, ids.size()); ++i) {
        chunk.append(QString::number(ids[i]));
    }
    const QUrl url =
        layerQueryUrl(kLayerNumbers[layerIndex], {{QStringLiteral("objectIds"), chunk.join(u',')},
                                                  {QStringLiteral("outFields"), QStringLiteral("*")},
                                                  {QStringLiteral("outSR"), QStringLiteral("4326")},
                                                  {QStringLiteral("returnGeometry"), QStringLiteral("true")},
                                                  {QStringLiteral("f"), QStringLiteral("geojson")}});
    const qsizetype count = chunk.size();
    getJson(_network, url, this, [this, job, layerIndex, offset, count](const Answer& answer) {
        if (answer.code != Code::Ok) {
            _fail(job, answer.code, answer.detail);
            return;
        }
        job->pages[layerIndex].append(answer.object);
        job->done += count;
        emit progress(static_cast<int>(job->done * 100 / job->total));
        _requestPages(job, layerIndex, offset + count);
    });
}

void AirspaceFetcher::_finishDownload(const std::shared_ptr<Job>& job)
{
    auto* watcher = new QFutureWatcher<Outcome>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]() {
        const Outcome outcome = watcher->result();
        watcher->deleteLater();
        _busy = false;
        emit downloadFinished(outcome);
    });
    watcher->setFuture(QtConcurrent::run([job]() {
        Outcome outcome;
        int droppedRed = 0;
        int droppedYellow = 0;
        const QJsonObject red = buildCollection(job->pages[0], kLayerNumbers[0], &droppedRed);
        const QJsonObject yellow = buildCollection(job->pages[1], kLayerNumbers[1], &droppedYellow);
        outcome.redCount = static_cast<int>(red.value(QStringLiteral("features")).toArray().size());
        outcome.yellowCount = static_cast<int>(yellow.value(QStringLiteral("features")).toArray().size());
        outcome.dropped = droppedRed + droppedYellow;
        outcome.fingerprint = job->before;
        outcome.retrievedAt = nowWithOffset();
        if (outcome.redCount == 0 || outcome.yellowCount == 0) {
            outcome.code = Code::NoUsableZones;
            return outcome;
        }
        QDir(job->stagingDirectory).removeRecursively();
        outcome.stage = writeDataset(job->stagingDirectory, red, yellow,
                                     buildManifest(outcome.retrievedAt, outcome.redCount, outcome.yellowCount,
                                                   outcome.dropped, outcome.fingerprint));
        if (outcome.stage.ok()) {
            outcome.stage = validateStaged(job->stagingDirectory);
        }
        if (!outcome.stage.ok()) {
            outcome.code = Code::StageFailed;
        }
        return outcome;
    }));
}

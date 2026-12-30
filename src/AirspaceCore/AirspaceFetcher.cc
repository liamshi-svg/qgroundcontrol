#include "AirspaceFetcher.h"

#include <algorithm>

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QDir>
#include <QtCore/QFutureWatcher>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace {

constexpr int kAirspaceLayers[2] = {1, 2};
constexpr qsizetype kAirspacePageSize = 100;
constexpr int kAirspaceTransferTimeoutMs = 30000;

}  // namespace

struct AirspaceFetcher::Answer
{
    Code code = Code::Ok;
    QString detail;
    QJsonObject object;
};

struct AirspaceFetcher::Job
{
    QString stagingDirectory;
    AirspaceCore::Fingerprint before;
    QList<qint64> ids[2];
    QList<QJsonObject> pages[2];
    qsizetype total = 0;
    qsizetype done = 0;
};

AirspaceFetcher::AirspaceFetcher(QObject* parent)
    : QObject(parent)
    , _network(new QNetworkAccessManager(this))
    , _serviceUrl(AirspaceCore::kServiceUrl)
{}

void AirspaceFetcher::_query(int layer, const QList<QPair<QString, QString>>& items, const AnswerHandler& handler)
{
    if (_cancelled) {
        handler({Code::Cancelled, {}, {}});
        return;
    }
    // The statistics parameter is JSON, so every key and value is encoded in full.
    QStringList parts;
    for (const auto& item : items) {
        parts.append(QString::fromLatin1(QUrl::toPercentEncoding(item.first)) + u'=' +
                     QString::fromLatin1(QUrl::toPercentEncoding(item.second)));
    }
    QUrl url(QStringLiteral("%1/%2/query").arg(_serviceUrl).arg(layer));
    url.setQuery(parts.join(u'&'), QUrl::StrictMode);

    QNetworkRequest request(url);
    request.setTransferTimeout(kAirspaceTransferTimeoutMs);
    QNetworkReply* const reply = _network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, handler]() {
        reply->deleteLater();
        if (_cancelled) {
            handler({Code::Cancelled, {}, {}});
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            handler({Code::NetworkError, reply->errorString(), {}});
            return;
        }
        QJsonParseError parseError;
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll(), &parseError).object();
        if (parseError.error != QJsonParseError::NoError || object.isEmpty() ||
            object.contains(QStringLiteral("error"))) {
            handler({Code::BadAnswer, {}, {}});
            return;
        }
        handler({Code::Ok, {}, object});
    });
}

void AirspaceFetcher::_fingerprint(const FingerprintHandler& handler)
{
    const QString statistics =
        QStringLiteral(R"([{"statisticType":"count","onStatisticField":"objectid","outStatisticFieldName":"n"},)"
                       R"({"statisticType":"max","onStatisticField":"last_edited_date","outStatisticFieldName":"m"},)"
                       R"({"statisticType":"sum","onStatisticField":"objectid","outStatisticFieldName":"s"}])");
    const QList<QPair<QString, QString>> items{{QStringLiteral("where"), QStringLiteral("1=1")},
                                               {QStringLiteral("outStatistics"), statistics},
                                               {QStringLiteral("f"), QStringLiteral("json")}};
    _query(kAirspaceLayers[0], items, [this, handler, items](const Answer& red) {
        if (red.code != Code::Ok) {
            handler(red.code, red.detail, {});
            return;
        }
        _query(kAirspaceLayers[1], items, [handler, red](const Answer& yellow) {
            if (yellow.code != Code::Ok) {
                handler(yellow.code, yellow.detail, {});
                return;
            }
            const auto redPrint = AirspaceCore::layerFingerprintFromStatistics(red.object);
            const auto yellowPrint = AirspaceCore::layerFingerprintFromStatistics(yellow.object);
            if (!redPrint || !yellowPrint) {
                handler(Code::BadAnswer, {}, {});
                return;
            }
            handler(Code::Ok, {}, AirspaceCore::Fingerprint{*redPrint, *yellowPrint});
        });
    });
}

void AirspaceFetcher::checkRemote()
{
    if (_busy) {
        return;
    }
    _busy = true;
    _cancelled = false;
    _fingerprint([this](Code code, const QString& detail, const AirspaceCore::Fingerprint& fingerprint) {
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
    _cancelled = false;
    auto job = std::make_shared<Job>();
    job->stagingDirectory = stagingDirectory;
    _fingerprint([this, job](Code code, const QString& detail, const AirspaceCore::Fingerprint& fingerprint) {
        if (code != Code::Ok) {
            _finish({.code = code, .detail = detail});
            return;
        }
        job->before = fingerprint;
        _requestIds(job, 0);
    });
}

void AirspaceFetcher::_finish(const Outcome& outcome)
{
    _busy = false;
    emit downloadFinished(outcome);
}

void AirspaceFetcher::_requestIds(const std::shared_ptr<Job>& job, int layerIndex)
{
    _query(kAirspaceLayers[layerIndex],
           {{QStringLiteral("where"), QStringLiteral("1=1")},
            {QStringLiteral("returnIdsOnly"), QStringLiteral("true")},
            {QStringLiteral("f"), QStringLiteral("json")}},
           [this, job, layerIndex](const Answer& answer) {
               if (answer.code != Code::Ok) {
                   _finish({.code = answer.code, .detail = answer.detail});
                   return;
               }
               QList<qint64> ids;
               for (const QJsonValue& value : answer.object.value(QStringLiteral("objectIds")).toArray()) {
                   ids.append(value.toVariant().toLongLong());
               }
               std::sort(ids.begin(), ids.end());
               if (ids.isEmpty()) {
                   _finish({.code = Code::NoUsableZones});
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
            return;
        }
        _fingerprint([this, job](Code code, const QString& detail, const AirspaceCore::Fingerprint& fingerprint) {
            if (code != Code::Ok) {
                _finish({.code = code, .detail = detail});
            } else if (!(fingerprint == job->before)) {
                _finish({.code = Code::Changed});
            } else {
                _finishDownload(job);
            }
        });
        return;
    }

    QStringList chunk;
    for (qsizetype i = offset; i < std::min(offset + kAirspacePageSize, ids.size()); ++i) {
        chunk.append(QString::number(ids[i]));
    }
    const qsizetype count = chunk.size();
    // Only the fields the catalog reads: the others hold the names and phone numbers of officials.
    _query(kAirspaceLayers[layerIndex],
           {{QStringLiteral("objectIds"), chunk.join(u',')},
            {QStringLiteral("outFields"), QStringLiteral("objectid,空域名稱,空域說明,主管機關名稱")},
            {QStringLiteral("outSR"), QStringLiteral("4326")},
            {QStringLiteral("returnGeometry"), QStringLiteral("true")},
            {QStringLiteral("f"), QStringLiteral("geojson")}},
           [this, job, layerIndex, offset, count](const Answer& answer) {
               if (answer.code != Code::Ok) {
                   _finish({.code = answer.code, .detail = answer.detail});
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
    auto* const watcher = new QFutureWatcher<Outcome>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]() {
        const Outcome outcome = watcher->result();
        watcher->deleteLater();
        _finish(_cancelled ? Outcome{.code = Code::Cancelled} : outcome);
    });
    watcher->setFuture(QtConcurrent::run([job]() {
        Outcome outcome;
        int droppedRed = 0;
        int droppedYellow = 0;
        const QJsonObject red = AirspaceCore::buildCollection(job->pages[0], kAirspaceLayers[0], &droppedRed);
        const QJsonObject yellow = AirspaceCore::buildCollection(job->pages[1], kAirspaceLayers[1], &droppedYellow);
        outcome.redCount = static_cast<int>(red.value(QStringLiteral("features")).toArray().size());
        outcome.yellowCount = static_cast<int>(yellow.value(QStringLiteral("features")).toArray().size());
        outcome.retrievedAt = AirspaceCore::nowWithOffset();
        // A page can come back short without an error, and a missing zone would never be warned about.
        if (outcome.redCount + droppedRed != job->ids[0].size() ||
            outcome.yellowCount + droppedYellow != job->ids[1].size()) {
            outcome.code = Code::BadAnswer;
            return outcome;
        }
        if (outcome.redCount == 0 || outcome.yellowCount == 0) {
            outcome.code = Code::NoUsableZones;
            return outcome;
        }
        QDir(job->stagingDirectory).removeRecursively();
        AirspaceCore::StageResult stage = AirspaceCore::writeDataset(
            job->stagingDirectory, red, yellow,
            AirspaceCore::buildManifest(outcome.retrievedAt, outcome.redCount, outcome.yellowCount,
                                        droppedRed + droppedYellow, job->before));
        if (stage.ok()) {
            stage = AirspaceCore::validateStaged(job->stagingDirectory);
        }
        if (!stage.ok()) {
            outcome.code = Code::StageFailed;
            outcome.detail = stage.detail;
        }
        return outcome;
    }));
}

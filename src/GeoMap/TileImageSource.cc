/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "TileImageSource.h"

#include <QtCore/QFile>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

#include <memory>

#include "MapProvider.h"
#include "QGCCacheTile.h"
#include "QGCLoggingCategory.h"
#include "QGCMapEngine.h"
#include "QGCMapTasks.h"
#include "QGCMapUrlEngine.h"
#include "QGeoFileTileCacheQGC.h"
#include "QGeoTileFetcherQGC.h"

QGC_LOGGING_CATEGORY(GeoMapTileImageSourceLog, "GeoMap.TileImageSource")
QGC_LOGGING_CATEGORY(GeoMapTileImageSourceVerboseLog, "GeoMap.TileImageSource.Verbose")

namespace {

// Bing serves a placeholder image instead of an HTTP error where it has no
// imagery; delivering or caching it as a tile would drape it onto patches
bool isBingEmptyTile(int mapId, const QByteArray& data)
{
    static const QByteArray bingNoTileImage = [] {
        QFile file(QStringLiteral(":/res/BingNoTileBytes.dat"));
        return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray();
    }();

    if (bingNoTileImage.isEmpty() || (data != bingNoTileImage)) {
        return false;
    }
    const SharedMapProvider provider = UrlFactory::getMapProviderFromQtMapId(mapId);
    return provider && provider->isBingProvider();
}

TileMath::TileKey ancestorOf(const TileMath::TileKey& key, int levelsUp)
{
    return {key.x >> levelsUp, key.y >> levelsUp, key.zoom - levelsUp};
}

}  // namespace

TileImageSource::TileImageSource(const QString& mapType, QObject* parent, QNetworkAccessManager* networkManager)
    : QObject(parent),
      _mapType(mapType),
      _mapId(UrlFactory::getQtMapIdFromProviderType(mapType)),
      _networkManager(networkManager ? networkManager : new QNetworkAccessManager(this))
{
    // Only a QtLocation map initializes the shared tile cache on its own
    getQGCMapEngine()->ensureInitialized();

    if (_mapId < 0) {
        qCWarning(GeoMapTileImageSourceLog) << "unknown map type" << _mapType << "- all tile requests will fail";
    }
}

int TileImageSource::requestTileImage(const TileMath::TileKey& key)
{
    const int requestId = ++_requestIdCounter;
    _pending.insert(requestId);

    if (_mapId < 0) {
        _failAsync(requestId);  // unknown provider: don't spam the cache/URL factory per request
        return requestId;
    }
    qCDebug(GeoMapTileImageSourceVerboseLog) << "requestTileImage: key" << key << "requestId" << requestId;

    const int levelsUp = _nextLevelUp(key, 0);
    if (levelsUp < 0) {
        _failAsync(requestId);
    } else {
        _lookUpTile(requestId, key, levelsUp);
    }
    return requestId;
}

int TileImageSource::_nextLevelUp(const TileMath::TileKey& key, int levelsUp) const
{
    for (; (levelsUp <= kMaxLevelsUp) && ((key.zoom - levelsUp) >= TileMath::kMinZoom); levelsUp++) {
        if (!_tilesWithoutImagery.contains(ancestorOf(key, levelsUp))) {
            return levelsUp;
        }
    }
    return -1;
}

void TileImageSource::_lookUpTile(int requestId, const TileMath::TileKey& key, int levelsUp)
{
    const TileMath::TileKey source = ancestorOf(key, levelsUp);
    QGCFetchTileTask* const task =
        QGeoFileTileCacheQGC::createFetchTileTask(_mapType, source.x, source.y, source.zoom);
    connect(task, &QGCFetchTileTask::tileFetched, this, [this, requestId, key, levelsUp](QGCCacheTile* tile) {
        const std::unique_ptr<QGCCacheTile> guard(tile);  // caller-owned per task contract
        if (!_pending.contains(requestId)) {
            return;                                       // cancelled while the lookup was in flight
        }
        if (!tile || tile->img.isEmpty()) {
            qCDebug(GeoMapTileImageSourceLog) << "tile" << key << "cache returned empty tile, fetching from network";
            _fetchFromNetwork(requestId, key, levelsUp);
            return;
        }
        _deliver(requestId, key, levelsUp, tile->img);
    });
    connect(task, &QGCMapTask::error, this, [this, requestId, key, levelsUp](QGCMapTask::TaskType, const QString&) {
        if (!_pending.contains(requestId)) {
            return;
        }
        qCDebug(GeoMapTileImageSourceVerboseLog) << "tile" << key << "not cached, fetching from network";
        _fetchFromNetwork(requestId, key, levelsUp);
    });

    if (!getQGCMapEngine()->addTask(task)) {
        qCDebug(GeoMapTileImageSourceLog) << "could not queue cache lookup for" << key;
        task->deleteLater();  // never enqueued: the worker will not clean it up
        _failAsync(requestId);
    }
}

void TileImageSource::_failAsync(int requestId)
{
    // Deliver asynchronously so callers see one consistent flow
    QMetaObject::invokeMethod(
        this,
        [this, requestId] {
            if (_pending.contains(requestId)) {
                _finishFailed(requestId);
            }
        },
        Qt::QueuedConnection);
}

void TileImageSource::cancelRequest(int requestId)
{
    if (!_pending.remove(requestId)) {
        return;
    }
    QNetworkReply* const reply = _activeReplies.take(requestId);
    if (reply) {
        reply->abort();  // finished handler is a no-op once the id is not pending
    }
}

void TileImageSource::_fetchFromNetwork(int requestId, const TileMath::TileKey& key, int levelsUp)
{
    const TileMath::TileKey source = ancestorOf(key, levelsUp);
    const QNetworkRequest request = QGeoTileFetcherQGC::getNetworkRequest(_mapId, source.x, source.y, source.zoom);
    QNetworkReply* const reply = _networkManager->get(request);
    _activeReplies.insert(requestId, reply);

    connect(reply, &QNetworkReply::finished, this, [this, requestId, key, levelsUp, source, reply] {
        reply->deleteLater();
        _activeReplies.remove(requestId);
        if (!_pending.contains(requestId)) {
            return;  // cancelled (abort also lands here)
        }
        if (reply->error() != QNetworkReply::NoError) {
            _warnFailure(source, QStringLiteral("network error: %1 (http %2)")
                                     .arg(reply->errorString())
                                     .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()));
            _finishFailed(requestId);
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.isEmpty()) {
            _warnFailure(source, QStringLiteral("network fetch returned empty body"));
            _finishFailed(requestId);
            return;
        }
        if (isBingEmptyTile(_mapId, data)) {
            _tilesWithoutImagery.insert(source);
            const int nextLevelUp = _nextLevelUp(key, levelsUp);
            if (nextLevelUp < 0) {
                _warnFailure(key, QStringLiteral("network fetch returned Bing no-tile placeholder at every zoom"));
                _finishFailed(requestId);
                return;
            }
            qCDebug(GeoMapTileImageSourceLog) << "no imagery for" << source << "- using a lower zoom for" << key;
            _lookUpTile(requestId, key, nextLevelUp);
            return;
        }
        QImage image;
        if (!image.loadFromData(data)) {
            _warnFailure(source, QStringLiteral("network body failed to decode, %1 bytes").arg(data.size()));
            _finishFailed(requestId);  // never cache undecodable bodies (e.g. HTTP-200 error pages)
            return;
        }
        // Store back so the shared cache serves this tile from now on
        const QString format = UrlFactory::getImageFormat(_mapType, data);
        if (format.isEmpty()) {
            // Decodable, but of no format the cache would be read back with
            qCDebug(GeoMapTileImageSourceLog) << "tile" << source << "of an unknown image format, not cached";
        } else {
            qCDebug(GeoMapTileImageSourceVerboseLog) << "tile" << source << "fetched from network, caching";
            QGeoFileTileCacheQGC::cacheTile(_mapType, source.x, source.y, source.zoom, data, format);
        }
        _finishSucceeded(requestId, key, levelsUp, image);
    });
}

void TileImageSource::_deliver(int requestId, const TileMath::TileKey& key, int levelsUp, const QByteArray& data)
{
    QImage image;
    if (isBingEmptyTile(_mapId, data) || !image.loadFromData(data)) {
        // An unusable cached body (placeholder or corrupt) is a miss, not a
        // failure: failing here would re-read the same bytes on every paced
        // retry, blocking the network fallback until cache eviction
        qCDebug(GeoMapTileImageSourceLog) << "tile" << key << "cached entry unusable, fetching from network";
        _fetchFromNetwork(requestId, key, levelsUp);
        return;
    }
    qCDebug(GeoMapTileImageSourceVerboseLog) << "tile" << key << "served from cache";
    _finishSucceeded(requestId, key, levelsUp, image);
}

void TileImageSource::_finishSucceeded(int requestId, const TileMath::TileKey& key, int levelsUp, const QImage& image)
{
    _pending.remove(requestId);
    if (levelsUp == 0) {
        emit tileImageReady(requestId, image);
        return;
    }
    const int split = 1 << levelsUp;
    const QRect part((key.x % split) * image.width() / split, (key.y % split) * image.height() / split,
                     qMax(1, image.width() / split), qMax(1, image.height() / split));
    emit tileImageReady(requestId, image.copy(part));
}

void TileImageSource::_finishFailed(int requestId)
{
    _pending.remove(requestId);
    emit tileImageFailed(requestId);
}

void TileImageSource::_warnFailure(const TileMath::TileKey& key, const QString& reason)
{
    // Fetch failures must be visible without logging configuration (matches
    // the map tile / terrain query convention), but repeats are throttled so
    // an outage doesn't flood the log
    if (!_failureWarnTimer.isValid() || (_failureWarnTimer.elapsed() >= kFailureWarnIntervalMs)) {
        _failureWarnTimer.restart();
        qCWarning(GeoMapTileImageSourceLog) << "tile" << key << "failed:" << reason;
    } else {
        qCDebug(GeoMapTileImageSourceLog) << "tile" << key << "failed:" << reason << "(warning suppressed)";
    }
}

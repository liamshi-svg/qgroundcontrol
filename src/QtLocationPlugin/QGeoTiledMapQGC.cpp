#include "QGeoTiledMapQGC.h"

#include <QtGui/QPainter>
#include <QtLocation/private/qgeocameratiles_p.h>
#include <QtLocation/private/qgeotiledmap_p_p.h>
#include <QtLocation/private/qgeotiledmapscene_p.h>
#include <QtQuick/QSGNode>

#include "MapProvider.h"
#include "QGCLoggingCategory.h"
#include "QGCMapUrlEngine.h"
#include "QGeoTiledMappingManagerEngineQGC.h"

QGC_LOGGING_CATEGORY(QGeoTiledMapQGCLog, "QtLocationPlugin.QGeoTiledMapQGC")

namespace {

class QGeoTiledMapQGCPrivate final : public QGeoTiledMapPrivate
{
public:
    explicit QGeoTiledMapQGCPrivate(QGeoTiledMappingManagerEngineQGC *engine)
        : QGeoTiledMapPrivate(engine)
    {
    }

    QGeoTiledMapScene fallbackScene;

protected:
    void changeCameraData(const QGeoCameraData &cameraData) override
    {
        QGeoTiledMapPrivate::changeCameraData(cameraData);
        _updateFallback();
    }

    void changeViewportSize(const QSize &size) override
    {
        QGeoTiledMapPrivate::changeViewportSize(size);
        _updateFallback();
    }

    void setVisibleArea(const QRectF &area) override
    {
        QGeoTiledMapPrivate::setVisibleArea(area);
        _updateFallback();
    }

private:
    void _updateFallback()
    {
        const auto &visible = m_mapScene->visibleTiles();
        if (visible.isEmpty()) {
            fallbackScene.setVisibleTiles({});
            return;
        }

        const auto provider = UrlFactory::getMapProviderFromQtMapId(visible.cbegin()->mapId());
        if (!provider || !provider->isBingProvider()) {
            fallbackScene.setVisibleTiles({});
            return;
        }

        const int tileSize = m_visibleTiles->tileSize();
        fallbackScene.setTileSize(tileSize);
        fallbackScene.setScreenSize(m_viewportSize);
        fallbackScene.setVisibleArea(m_visibleArea);
        fallbackScene.setCameraData(m_visibleTiles->cameraData());

        // Keep placeholders in a separate scene so Qt still requests and caches the actual tiles. The scene lists
        // only the tiles that have a placeholder: Qt warns about every listed tile that has no texture.
        const auto missing = visible - m_mapScene->texturedTiles();
        QSet<QGeoTileSpec> placeholderTiles;
        QHash<QGeoTileSpec, QSharedPointer<QGeoTileTexture>> newPlaceholders;
        for (const auto &target : missing) {
            if (fallbackScene.texturedTiles().contains(target)) {
                placeholderTiles.insert(target);
                continue;
            }

            auto parent = target;
            qreal divisions = 1;
            while (parent.zoom() > m_minZoomLevel) {
                parent.setZoom(parent.zoom() - 1);
                parent.setX(parent.x() / 2);
                parent.setY(parent.y() / 2);
                divisions *= 2;

                const auto texture = m_cache->get(parent);
                if (!texture || texture->image.isNull()) {
                    continue;
                }

                const qreal width = texture->image.width() / divisions;
                const qreal height = texture->image.height() / divisions;
                const QRectF source((target.x() - parent.x() * divisions) * width,
                                    (target.y() - parent.y() * divisions) * height,
                                    width, height);
                auto fallback = QSharedPointer<QGeoTileTexture>::create();
                fallback->spec = target;
                fallback->image = QImage(tileSize, tileSize, QImage::Format_ARGB32_Premultiplied);
                fallback->image.fill(Qt::transparent);
                {
                    QPainter painter(&fallback->image);
                    painter.setRenderHint(QPainter::SmoothPixmapTransform);
                    painter.drawImage(QRectF(fallback->image.rect()), texture->image, source);
                }
                placeholderTiles.insert(target);
                newPlaceholders.insert(target, fallback);
                qCDebug(QGeoTiledMapQGCLog) << "Bing fallback tile" << target.zoom() << "from" << parent.zoom();
                break;
            }
        }

        fallbackScene.setVisibleTiles(placeholderTiles);
        for (auto it = newPlaceholders.cbegin(); it != newPlaceholders.cend(); ++it) {
            fallbackScene.addTile(it.key(), it.value());
        }
    }
};

} // namespace

QGeoTiledMapQGC::QGeoTiledMapQGC(QGeoTiledMappingManagerEngineQGC *engine, QObject *parent)
    : QGeoTiledMap(*new QGeoTiledMapQGCPrivate(engine), engine, parent)
{
    qCDebug(QGeoTiledMapQGCLog) << this;
}

QGeoTiledMapQGC::~QGeoTiledMapQGC()
{
    qCDebug(QGeoTiledMapQGCLog) << this;
}

QSGNode *QGeoTiledMapQGC::updateSceneGraph(QSGNode *node, QQuickWindow *window)
{
    if (!node) {
        node = new QSGNode;
        node->appendChildNode(new QSGNode);
        node->appendChildNode(new QSGNode);
    }

    auto *const background = node->firstChild();
    auto *const foreground = node->lastChild();
    auto *const d = static_cast<QGeoTiledMapQGCPrivate *>(QObject::d_ptr.data());
    if (auto *scene = d->fallbackScene.updateSceneGraph(background->firstChild(), window);
        scene && !scene->parent()) {
        background->appendChildNode(scene);
    }
    if (auto *scene = QGeoTiledMap::updateSceneGraph(foreground->firstChild(), window);
        scene && !scene->parent()) {
        foreground->appendChildNode(scene);
    }
    return node;
}

QGeoMap::Capabilities QGeoTiledMapQGC::capabilities() const
{
    return Capabilities(SupportsVisibleRegion
                        | SupportsAnchoringCoordinate
                        | SupportsVisibleArea);
}

/*void QGeoTiledMapQGC::evaluateCopyrights(const QSet<QGeoTileSpec> &visibleTiles)
{
    if (visibleTiles.isEmpty()) {
        return;
    }

    const QGeoTileSpec tile = *(visibleTiles.constBegin());

    const MapProvider* const provider = getProviderFromQtMapId(tile.mapId());

    if (provider) {
        emit copyrightsChanged(provider->copyright());
    }
}*/

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/map/map_item.hpp"

#include <QMapLibre/Map>
#include <QMapLibre/Settings>

#ifdef HERMES_METAL
#include <texture_node_metal_p.hpp>
#else
#include <texture_node_opengl_p.hpp>
#endif

#include <QDir>
#include <QQuickWindow>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <optional>

namespace hermes::map {

namespace {

#ifdef HERMES_METAL
using TextureNode = QMapLibre::TextureNodeMetal;
#else
using TextureNode = QMapLibre::TextureNodeOpenGL;
#endif

constexpr int MIN_SIDE = 64;
constexpr unsigned CACHE_BYTES = 100u << 20;

QMapLibre::Settings settings() {
    QMapLibre::Settings s;
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(folder);
    s.setCacheDatabasePath(folder + QStringLiteral("/map.db"));
    s.setCacheDatabaseMaximumSize(CACHE_BYTES);
    s.setClientName(QStringLiteral("HermesProof"));
    s.setClientVersion(QStringLiteral("0.1"));
    return s;
}

}  // namespace

struct MapItem::Private {
    struct Camera {
        double lat = 0, lon = 0, zoom = 1;
    };
    // The paint node holds it too, on the render thread.
    std::shared_ptr<QMapLibre::Map> map;
    MapStyle style = MapStyle::Day;
    bool styleLoaded = false;
    Camera first;
    QMapLibre::Coordinates route;
    QPointF lastMouse;
};

MapItem::MapItem(QQuickItem* parent) : QQuickItem(parent), d_(std::make_unique<Private>()) {
    setFlag(ItemHasContents);
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

MapItem::~MapItem() = default;

/// The library fixes the pixel ratio when the map is made, so it waits for a window and a size.
void MapItem::open() {
    if (d_->map || !window() || width() < 1 || height() < 1) return;
    d_->map = std::make_shared<QMapLibre::Map>(nullptr, settings(), size().toSize().expandedTo({MIN_SIDE, MIN_SIDE}),
                                               std::min(2.0, window()->effectiveDevicePixelRatio()));
    connect(d_->map.get(), &QMapLibre::Map::needsRendering, this, &QQuickItem::update);
    connect(d_->map.get(), &QMapLibre::Map::mapChanged, this, [this](QMapLibre::Map::MapChange change) {
        if (change == QMapLibre::Map::MapChangeDidFinishLoadingStyle) {
            d_->styleLoaded = true;
            drawRoute();
        }
    });
    d_->map->setConnectionEstablished();
    d_->map->setCoordinateZoom({d_->first.lat, d_->first.lon}, d_->first.zoom);
    d_->map->setStyleJson(QString::fromUtf8(styleJson(d_->style)));
}

void MapItem::setStyle(MapStyle style) {
    if (d_->style == style) return;
    d_->style = style;
    if (!d_->map) return;
    d_->styleLoaded = false;
    d_->map->setStyleJson(QString::fromUtf8(styleJson(style)));
}

void MapItem::setRoute(std::span<const Fix> fixes) {
    d_->route.clear();
    d_->route.reserve(static_cast<qsizetype>(fixes.size()));
    for (const Fix& fix : fixes) d_->route.push_back({fix.lat, fix.lon});
    drawRoute();
}

/// A new style drops every source and layer added to the old one, so this runs again after each load.
void MapItem::drawRoute() {
    if (!d_->map || !d_->styleLoaded || d_->route.size() < 2) return;
    const QMapLibre::Feature line(QMapLibre::Feature::LineStringType, {{d_->route}});
    d_->map->updateSource(QStringLiteral("route"), {{QStringLiteral("type"), QStringLiteral("geojson")},
                                                    {QStringLiteral("data"), QVariant::fromValue(line)}});
    const auto add = [this](const QString& id, const QColor& color, double width) {
        if (d_->map->layerExists(id)) return;
        d_->map->addLayer(id, {{QStringLiteral("type"), QStringLiteral("line")},
                               {QStringLiteral("source"), QStringLiteral("route")}});
        d_->map->setLayoutProperty(id, QStringLiteral("line-cap"), QStringLiteral("round"));
        d_->map->setLayoutProperty(id, QStringLiteral("line-join"), QStringLiteral("round"));
        d_->map->setPaintProperty(id, QStringLiteral("line-color"), color);
        d_->map->setPaintProperty(id, QStringLiteral("line-width"), width);
    };
    const RouteColors colors = routeColors(d_->style);
    add(QStringLiteral("route-casing"), colors.casing, 9);
    add(QStringLiteral("route-line"), colors.line, 5);
}

void MapItem::centerOn(double lat, double lon, double zoom) {
    d_->first = {lat, lon, zoom};
    if (d_->map) d_->map->setCoordinateZoom({lat, lon}, zoom);
}

void MapItem::panBy(QPointF px) {
    if (d_->map) d_->map->moveBy(px);
}

void MapItem::zoomBy(double factor, QPointF at) {
    if (d_->map) d_->map->scaleBy(factor, at);
}

QSGNode* MapItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (!d_->map) {
        delete old;
        return nullptr;
    }
    auto* node = static_cast<TextureNode*>(old);
    const QSize wanted = size().toSize().expandedTo({MIN_SIDE, MIN_SIDE});
    const double ratio = std::min(2.0, window()->effectiveDevicePixelRatio());
    if (!node) node = new TextureNode(d_->map, wanted, ratio);
    node->resize(wanted, ratio, window());
    node->render(window());
    return node;
}

void MapItem::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    open();
    update();
}

void MapItem::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange) open();
}

void MapItem::touchEvent(QTouchEvent* event) {
    event->accept();
    std::vector<const QEventPoint*> down;
    for (const QEventPoint& point : event->points())
        if (point.state() != QEventPoint::Released && point.state() != QEventPoint::Pressed) down.push_back(&point);
    // With a finger landing or lifting, the next event has clean previous positions again.
    if (down.size() != static_cast<std::size_t>(event->points().size())) return;
    if (down.size() == 1) {
        panBy(down[0]->position() - mapFromScene(down[0]->sceneLastPosition()));
    } else if (down.size() == 2) {
        const QPointF a = down[0]->position(), b = down[1]->position();
        const QPointF a0 = mapFromScene(down[0]->sceneLastPosition()), b0 = mapFromScene(down[1]->sceneLastPosition());
        const double before = std::hypot(b0.x() - a0.x(), b0.y() - a0.y());
        panBy((a + b) / 2 - (a0 + b0) / 2);
        if (before > 1) zoomBy(std::hypot(b.x() - a.x(), b.y() - a.y()) / before, (a + b) / 2);
    }
}

void MapItem::mousePressEvent(QMouseEvent* event) { d_->lastMouse = event->position(); }

void MapItem::mouseMoveEvent(QMouseEvent* event) {
    panBy(event->position() - d_->lastMouse);
    d_->lastMouse = event->position();
}

void MapItem::wheelEvent(QWheelEvent* event) { zoomBy(std::exp2(event->angleDelta().y() / 480.0), event->position()); }

}  // namespace hermes::map

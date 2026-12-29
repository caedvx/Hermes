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
#include <numbers>
#include <optional>

namespace hermes::map {

namespace {

#ifdef HERMES_METAL
using TextureNode = QMapLibre::TextureNodeMetal;
#else
using TextureNode = QMapLibre::TextureNodeOpenGL;
#endif

/// Holds the map's picture and takes the renderer with it. The scene drops its nodes on the render thread, when the app
/// is put away too; the item may outlive them and has no graphics context to free it in.
class MapNode : public QSGNode {
public:
    MapNode(std::shared_ptr<QMapLibre::Map> map, const QSize& size, double ratio)
        : map_(std::move(map)), picture(new TextureNode(map_, size, ratio)) {
        appendChildNode(picture);
        // A renderer made anew knows nothing of the map until it is told.
        QMetaObject::invokeMethod(map_.get(), [at = map_.get()] { at->triggerRepaint(); }, Qt::QueuedConnection);
    }
    ~MapNode() override { map_->destroyRenderer(); }

private:
    std::shared_ptr<QMapLibre::Map> map_;

public:
    TextureNode* picture;
};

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
    QMapLibre::CoordinatesCollection route;
    std::optional<Fix> here;
    std::optional<QMarginsF> margins;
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
            drawHere();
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
    setLines({std::vector<Fix>(fixes.begin(), fixes.end())});
}

void MapItem::setLines(const std::vector<std::vector<Fix>>& lines) {
    d_->route.clear();
    for (const std::vector<Fix>& line : lines) {
        if (line.size() < 2) continue;
        QMapLibre::Coordinates& points = d_->route.emplace_back();
        points.reserve(static_cast<qsizetype>(line.size()));
        for (const Fix& fix : line) points.push_back({fix.lat, fix.lon});
    }
    drawRoute();
    applyFit();
}

void MapItem::setHere(const std::optional<Fix>& here) {
    d_->here = here;
    drawHere();
}

void MapItem::fit(const QMarginsF& margins) {
    d_->margins = margins;
    applyFit();
}

void MapItem::applyFit() {
    if (!d_->margins || d_->route.isEmpty() || width() < 1 || height() < 1) return;
    // The whole world is one unit wide and 512 pixels at zoom 0.
    constexpr double PI = std::numbers::pi;
    double west = 1, east = 0, north = 1, south = 0;
    for (const QMapLibre::Coordinates& line : d_->route)
        for (const auto& [lat, lon] : line) {
            const double x = (lon + 180) / 360;
            const double y = 0.5 - std::asinh(std::tan(lat * PI / 180)) / (2 * PI);
            west = std::min(west, x);
            east = std::max(east, x);
            north = std::min(north, y);
            south = std::max(south, y);
        }
    const QMarginsF& m = *d_->margins;
    const double wide = std::max(40.0, width() - m.left() - m.right());
    const double high = std::max(40.0, height() - m.top() - m.bottom());
    constexpr double CLOSEST = 16.5;
    const double pixels = std::min({wide / std::max(east - west, 1e-9), high / std::max(south - north, 1e-9), 512 * std::exp2(CLOSEST)});
    const double x = (west + east) / 2 + (m.right() - m.left()) / 2 / pixels;
    const double y = (north + south) / 2 + (m.bottom() - m.top()) / 2 / pixels;
    aim(std::atan(std::sinh(PI * (1 - 2 * y))) * 180 / PI, x * 360 - 180, std::log2(pixels / 512));
}

void MapItem::drawHere() {
    if (!d_->map || !d_->styleLoaded) return;
    if (!d_->here) {
        for (const auto& id : {QStringLiteral("here-dot"), QStringLiteral("here-rim")})
            if (d_->map->layerExists(id)) d_->map->removeLayer(id);
        return;
    }
    const QMapLibre::Feature point(QMapLibre::Feature::PointType, {{{{d_->here->lat, d_->here->lon}}}});
    d_->map->updateSource(QStringLiteral("here"), {{QStringLiteral("type"), QStringLiteral("geojson")},
                                                   {QStringLiteral("data"), QVariant::fromValue(point)}});
    const auto add = [this](const QString& id, const QColor& color, double radius) {
        if (d_->map->layerExists(id)) return;
        d_->map->addLayer(id, {{QStringLiteral("type"), QStringLiteral("circle")},
                               {QStringLiteral("source"), QStringLiteral("here")}});
        d_->map->setPaintProperty(id, QStringLiteral("circle-color"), color);
        d_->map->setPaintProperty(id, QStringLiteral("circle-radius"), radius);
    };
    add(QStringLiteral("here-rim"), Qt::white, 10);
    add(QStringLiteral("here-dot"), routeColors(d_->style).line, 6.5);
}

/// A new style drops every source and layer added to the old one, so this runs again after each load.
void MapItem::drawRoute() {
    if (!d_->map || !d_->styleLoaded) return;
    if (d_->route.isEmpty()) {
        for (const auto& id : {QStringLiteral("route-line"), QStringLiteral("route-casing")})
            if (d_->map->layerExists(id)) d_->map->removeLayer(id);
        return;
    }
    const QMapLibre::Feature line(QMapLibre::Feature::LineStringType, {d_->route});
    d_->map->updateSource(QStringLiteral("route"), {{QStringLiteral("type"), QStringLiteral("geojson")},
                                                    {QStringLiteral("data"), QVariant::fromValue(line)}});
    const auto add = [this](const QString& id, const QColor& color, double width) {
        if (d_->map->layerExists(id)) return;
        // Under the dot, which may be there already.
        const auto dot = QStringLiteral("here-rim");
        d_->map->addLayer(id, {{QStringLiteral("type"), QStringLiteral("line")},
                               {QStringLiteral("source"), QStringLiteral("route")}},
                          d_->map->layerExists(dot) ? dot : QString());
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
    d_->margins.reset();
    aim(lat, lon, zoom);
}

void MapItem::aim(double lat, double lon, double zoom) {
    d_->first = {lat, lon, zoom};
    if (d_->map) d_->map->setCoordinateZoom({lat, lon}, zoom);
}

void MapItem::lookAt(double lat, double lon) {
    d_->margins.reset();
    d_->first.lat = lat;
    d_->first.lon = lon;
    if (d_->map) d_->map->setCoordinate({lat, lon});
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
    auto* node = static_cast<MapNode*>(old);
    const QSize wanted = size().toSize().expandedTo({MIN_SIDE, MIN_SIDE});
    const double ratio = std::min(2.0, window()->effectiveDevicePixelRatio());
    if (!node) node = new MapNode(d_->map, wanted, ratio);
    node->picture->resize(wanted, ratio, window());
    node->picture->render(window());
    return node;
}

void MapItem::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    applyFit();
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
        touched();
    } else if (down.size() == 2) {
        const QPointF a = down[0]->position(), b = down[1]->position();
        const QPointF a0 = mapFromScene(down[0]->sceneLastPosition()), b0 = mapFromScene(down[1]->sceneLastPosition());
        const double before = std::hypot(b0.x() - a0.x(), b0.y() - a0.y());
        panBy((a + b) / 2 - (a0 + b0) / 2);
        if (before > 1) zoomBy(std::hypot(b.x() - a.x(), b.y() - a.y()) / before, (a + b) / 2);
        touched();
    }
}

void MapItem::touched() {
    d_->margins.reset();
    emit moved();
}

void MapItem::mousePressEvent(QMouseEvent* event) { d_->lastMouse = event->position(); }

void MapItem::mouseMoveEvent(QMouseEvent* event) {
    panBy(event->position() - d_->lastMouse);
    d_->lastMouse = event->position();
    touched();
}

void MapItem::wheelEvent(QWheelEvent* event) {
    zoomBy(std::exp2(event->angleDelta().y() / 480.0), event->position());
    touched();
}

}  // namespace hermes::map

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/map/map_style.hpp"
#include "hermes/track.hpp"

#include <QQuickItem>

#include <QMarginsF>

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace hermes::map {

/// A street map with a route on it. One finger pans, two zoom around the point between them, the wheel zooms.
class MapItem : public QQuickItem {
    Q_OBJECT
public:
    explicit MapItem(QQuickItem* parent = nullptr);
    ~MapItem() override;

    void setStyle(MapStyle style);
    void setRoute(std::span<const Fix> fixes);
    /// The same for a route in several pieces.
    void setLines(const std::vector<std::vector<Fix>>& lines);
    /// A dot where the runner is, or none.
    void setHere(const std::optional<Fix>& here);
    /// Shows the whole route inside these margins, also after a change of size, until the camera is moved.
    void fit(const QMarginsF& margins);
    void centerOn(double lat, double lon, double zoom);
    /// The same place on the screen, without a change of zoom.
    void lookAt(double lat, double lon);
    void panBy(QPointF px);
    void zoomBy(double factor, QPointF at);

signals:
    /// A finger moved the map.
    void moved();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void touchEvent(QTouchEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    struct Private;
    void open();
    void drawRoute();
    void drawHere();
    void applyFit();
    void aim(double lat, double lon, double zoom);
    void touched();

    std::unique_ptr<Private> d_;
};

}  // namespace hermes::map

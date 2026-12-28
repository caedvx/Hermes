// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "frame_meter.hpp"

#include <QQuickItem>
#include <QStringList>
#include <QVariantAnimation>

#include <functional>
#include <memory>
#include <vector>

namespace hermes::map {
class MapItem;
enum class MapStyle;
}

namespace hermes::ui {
class Button;
class Text;
}  // namespace hermes::ui

namespace hermes::proof {

class Sheet;

/// A 10,000-point route on the street map, with a sheet to drag over it and a frame-time test.
class MapScreen : public QQuickItem {
    Q_OBJECT
public:
    explicit MapScreen(QQuickItem* parent = nullptr);
    void showStreets();
    void setStyle(map::MapStyle style);
    /// Pans, zooms and drags the sheet by script for 20 seconds, then shows the frame times.
    void measure();

signals:
    void measured(hermes::proof::FrameStats stats);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void script(double seconds);
    void endPart(const char* name);
    void finishMeasuring();
    void place();

    map::MapItem* map_;
    ui::Text* credit_;
    Sheet* sheet_;
    ui::Text* title_;
    ui::Text* result_;
    ui::Text* parts_;
    ui::Button* streets_;
    ui::Button* measure_;
    std::unique_ptr<FrameMeter> meter_;
    QVariantAnimation run_;
    double lastSeconds_ = 0;
    std::vector<double> frames_;
    QStringList partTexts_;
};

}  // namespace hermes::proof

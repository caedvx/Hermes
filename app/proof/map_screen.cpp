// SPDX-License-Identifier: AGPL-3.0-or-later
#include "map_screen.hpp"

#include "hermes/map/map_item.hpp"
#include "hermes/track.hpp"
#include "hermes/ui/anim/spring.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/scene/touch_drag.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QStyleHints>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hermes::proof {

using namespace hermes::ui;

namespace {
constexpr double SHEET_LOW = 176;
constexpr double SHEET_HIGH = 440;
constexpr int MEASURE_S = 20;
}  // namespace

/// Rests low or high; a finger drags it anywhere between, also when it starts on a button.
class Sheet : public QQuickItem {
public:
    explicit Sheet(QQuickItem* parent)
        : QQuickItem(parent),
          ground_(new RoundedRect(this)),
          handle_(new RoundedRect(this)),
          settle_(new Spring(SHEET_LOW, springs::SETTLE, [this](double h) { raise(h); }, this)) {
        setAcceptedMouseButtons(Qt::LeftButton);
        setFiltersChildMouseEvents(true);
        ground_->setColor(colors::Panel);
        ground_->setRadius(24);
        ground_->setBorder(colors::Edge, 1);
        handle_->setColor(colors::white(0.22));
        handle_->setRadius(2);
        handle_->setSize(QSizeF(40, 4));
    }
    double raised() const { return raised_; }
    void jump(double raised) { settle_->jump(std::clamp(raised, SHEET_LOW, SHEET_HIGH)); raise(settle_->value()); }
    std::function<void()> moved;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        ground_->setPosition(QPointF(-1, 0));
        ground_->setSize(next.size() + QSizeF(2, 0));
        handle_->setPosition(QPointF((next.width() - 40) / 2, 10));
    }
    void mousePressEvent(QMouseEvent* event) override { press(event); }
    void mouseMoveEvent(QMouseEvent* event) override { move(event); }
    void mouseReleaseEvent(QMouseEvent* event) override { release(event); }
    void mouseUngrabEvent() override {
        if (drag_.dragging()) land(0);
        drag_.reset();
    }
    bool childMouseEventFilter(QQuickItem*, QEvent* event) override {
        auto* mouse = static_cast<QMouseEvent*>(event);
        switch (event->type()) {
            case QEvent::MouseButtonPress: press(mouse); return false;
            case QEvent::MouseMove: return move(mouse);
            case QEvent::MouseButtonRelease: {
                const bool dragged = drag_.dragging();
                release(mouse);
                return dragged;
            }
            default: return false;
        }
    }

private:
    void press(const QMouseEvent* event) {
        settle_->jump(raised_);
        drag_.press(event);
    }
    bool move(QMouseEvent* event) {
        if (!drag_.dragging()) {
            if (!drag_.passedSlop(event)) return false;
            drag_.begin(event, this);
        }
        jump(raised_ - drag_.moveBy(event));
        return true;
    }
    void release(const QMouseEvent* event) {
        if (drag_.dragging()) land(drag_.releaseSpeed(event));
        else land(0);
        drag_.reset();
    }
    void land(double speed) {
        // Where it would coast to in a tenth of a second decides which end it takes.
        settle_->to(raised_ - speed * 0.1 > (SHEET_LOW + SHEET_HIGH) / 2 ? SHEET_HIGH : SHEET_LOW);
    }
    void raise(double raised) {
        raised_ = raised;
        if (moved) moved();
    }

    RoundedRect* ground_;
    RoundedRect* handle_;
    Spring* settle_;
    VerticalDrag drag_;
    double raised_ = SHEET_LOW;
};

MapScreen::MapScreen(QQuickItem* parent)
    : QQuickItem(parent),
      map_(new map::MapItem(this)),
      credit_(new Text(QStringLiteral("© OpenStreetMap"), type::text(12), colors::Ink2, this)),
      sheet_(new Sheet(this)),
      title_(new Text({}, type::text(20, QFont::Bold), colors::Ink, sheet_)),
      result_(new Text(QStringLiteral("Drag the map, pinch it, drag this sheet"), type::text(15), colors::Ink2, sheet_)),
      parts_(new Text(QString(), type::text(13), colors::Ink3, sheet_)),
      streets_(new Button(QStringLiteral("Copenhagen"), Button::Kind::Neutral, sheet_)),
      measure_(new Button(QStringLiteral("Measure"), Button::Kind::Primary, sheet_)) {
    setClip(true);
    const std::vector<Fix> route = syntheticTrack(10'000, 1000);
    title_->setText(QStringLiteral("%1 km, %2 points").arg(report(route).meters / 1000, 0, 'f', 1).arg(route.size()));
    map_->setRoute(route);
    const auto [south, north] = std::ranges::minmax(route, {}, &Fix::lat);
    const auto [west, east] = std::ranges::minmax(route, {}, &Fix::lon);
    map_->centerOn((south.lat + north.lat) / 2, (west.lon + east.lon) / 2, 10.6);

    QStyleHints* hints = QGuiApplication::styleHints();
    const auto follow = [this](Qt::ColorScheme scheme) { setStyle(map::styleFor(scheme)); };
    follow(hints->colorScheme());
    connect(hints, &QStyleHints::colorSchemeChanged, this, follow);
    connect(streets_, &Pressable::clicked, this, &MapScreen::showStreets);
    connect(measure_, &Pressable::clicked, this, &MapScreen::measure);
    sheet_->moved = [this] { place(); };

    run_.setStartValue(0.0);
    run_.setEndValue(static_cast<double>(MEASURE_S));
    run_.setDuration(MEASURE_S * 1000);
    connect(&run_, &QVariantAnimation::valueChanged, this, [this](const QVariant& at) { script(at.toDouble()); });
    connect(&run_, &QVariantAnimation::finished, this, &MapScreen::finishMeasuring);
}

void MapScreen::setStyle(map::MapStyle style) {
    map_->setStyle(style);
    credit_->setColor(style == map::MapStyle::Night ? colors::Ink2 : QColor(0x3C, 0x43, 0x47));
}

void MapScreen::showStreets() { map_->centerOn(55.6867, 12.5633, 14.4); }

void MapScreen::measure() {
    if (!window() || run_.state() == QAbstractAnimation::Running) return;
    if (!meter_) meter_ = std::make_unique<FrameMeter>(*window());
    lastSeconds_ = 0;
    frames_.clear();
    partTexts_.clear();
    parts_->setText({});
    result_->setText(QStringLiteral("Measuring for %1 seconds").arg(MEASURE_S));
    measure_->setEnabled(false);
    meter_->start();
    run_.start();
}

void MapScreen::script(double seconds) {
    if (lastSeconds_ < 8 && seconds >= 8) endPart("pan");
    if (lastSeconds_ < 14 && seconds >= 14) endPart("zoom");
    const double step = seconds - lastSeconds_;
    lastSeconds_ = seconds;
    constexpr double TURN = 2 * std::numbers::pi;
    const QPointF middle(width() / 2, height() / 3);
    if (seconds < 8) {
        map_->panBy(QPointF(std::cos(seconds * TURN / 4), std::sin(seconds * TURN / 4)) * 500 * step);
    } else if (seconds < 14) {
        map_->zoomBy(std::exp2(1.6 * std::sin((seconds - 8) * TURN / 3) * step), middle);
    } else {
        const double half = (SHEET_HIGH - SHEET_LOW) / 2;
        sheet_->jump(SHEET_LOW + half - half * std::cos((seconds - 14) * TURN / 2));
    }
}

void MapScreen::endPart(const char* name) {
    const std::vector<double> part = meter_->take();
    partTexts_.append(QStringLiteral("%1 %2 ms").arg(QLatin1StringView(name)).arg(statsOf(part).p95Ms, 0, 'f', 1));
    frames_.insert(frames_.end(), part.begin(), part.end());
}

void MapScreen::finishMeasuring() {
    endPart("sheet");
    meter_->stop();
    const FrameStats stats = statsOf(frames_);
    const auto ms = [](double value) { return QString::number(value, 'f', 1); };
    result_->setText(QStringLiteral("95% within %1 ms, usual %2, worst %3")
                         .arg(ms(stats.p95Ms), ms(stats.medianMs), ms(stats.worstMs)));
    parts_->setText(QStringLiteral("%1 frames; 95%: %2").arg(stats.frames).arg(partTexts_.join(QStringLiteral(", "))));
    measure_->setEnabled(true);
    emit measured(stats);
}

void MapScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void MapScreen::place() {
    map_->setSize(size());
    const double top = height() - sheet_->raised();
    // Longer than it shows, so its lower corners stay out of sight.
    sheet_->setPosition(QPointF(0, top));
    sheet_->setSize(QSizeF(width(), SHEET_HIGH + 30));
    credit_->setPosition(QPointF(width() - credit_->implicitWidth() - 12, top - credit_->implicitHeight() - 8));
    const double wide = width() - 2 * touch::GUTTER;
    title_->setPosition(QPointF(touch::GUTTER, 26));
    result_->setPosition(QPointF(touch::GUTTER, 56));
    result_->setWidth(wide);
    parts_->setPosition(QPointF(touch::GUTTER, 77));
    parts_->setWidth(wide);
    double x = touch::GUTTER;
    for (Button* button : {streets_, measure_}) {
        button->setPosition(QPointF(x, 100));
        button->setSize(QSizeF((wide - 12) / 2, 52));
        x += (wide - 12) / 2 + 12;
    }
}

}  // namespace hermes::proof

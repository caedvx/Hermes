// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/chart.hpp"

#include "hermes/run/format.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

namespace hermes::run {

using namespace ui;

namespace {

/// Room for the words at its left.
double side() { return 42 * type::sized(13) / 13; }
constexpr double PLOT = 144;
constexpr double PEN = 2;
constexpr double DOT = 12;
/// A flat round must not look like mountains, nor an even pace like a fight.
constexpr double LEAST_HILL = 25;
constexpr double LEAST_PACE = 40'000;
constexpr double LEAST_SPEED = 5;
constexpr int SETTLE_MS = 90;
constexpr int LINGER_MS = 1200;

struct Corner {
    QPointF at;
    double alpha;
};

/// Triangles in one colour whose corners fade by themselves, which keeps every edge smooth without multisampling.
class Mesh {
public:
    explicit Mesh(const QColor& color) : color_(color) {}
    void quad(const Corner& a, const Corner& b, const Corner& c, const Corner& d) {
        for (const Corner& each : {a, b, c, b, d, c}) {
            const auto part = [&](double value) { return static_cast<uchar>(std::lround(value * each.alpha * color_.alphaF() * 255)); };
            QSGGeometry::ColoredPoint2D& v = points_.emplace_back();
            v.set(static_cast<float>(each.at.x()), static_cast<float>(each.at.y()), part(color_.redF()), part(color_.greenF()),
                  part(color_.blueF()), part(1));
        }
    }
    void into(QSGGeometryNode* node) const {
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), static_cast<int>(points_.size()));
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        std::ranges::copy(points_, geometry->vertexDataAsColoredPoint2D());
        node->setGeometry(geometry);
        node->markDirty(QSGNode::DirtyGeometry);
    }

private:
    QColor color_;
    std::vector<QSGGeometry::ColoredPoint2D> points_;
};

QSGGeometryNode* blankNode() {
    auto* node = new QSGGeometryNode;
    auto* material = new QSGVertexColorMaterial;
    material->setFlag(QSGMaterial::Blending);
    node->setMaterial(material);
    node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    return node;
}

/// Every stretch by itself and a round joint between two, so a sharp turn is as thick as the rest.
void stroke(Mesh& mesh, const std::vector<QPointF>& points, double wide, double soft) {
    if (points.size() < 2) return;
    const double core = (wide - soft) / 2, rim = (wide + soft) / 2;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const QPointF way = points[i + 1] - points[i];
        const QPointF side = QPointF(-way.y(), way.x()) / std::max(1e-6, std::hypot(way.x(), way.y()));
        const auto corner = [&](std::size_t at, double out, double alpha) { return Corner{points[at] + side * out, alpha}; };
        mesh.quad(corner(i, -rim, 0), corner(i + 1, -rim, 0), corner(i, -core, 1), corner(i + 1, -core, 1));
        mesh.quad(corner(i, -core, 1), corner(i + 1, -core, 1), corner(i, core, 1), corner(i + 1, core, 1));
        mesh.quad(corner(i, core, 1), corner(i + 1, core, 1), corner(i, rim, 0), corner(i + 1, rim, 0));
    }
    constexpr int SIDES = 8;
    for (const QPointF& at : points)
        for (int i = 0; i < SIDES; ++i) {
            const double from = 2 * std::numbers::pi * i / SIDES, to = 2 * std::numbers::pi * (i + 1) / SIDES;
            const QPointF a(std::cos(from), std::sin(from)), b(std::cos(to), std::sin(to));
            mesh.quad({at, 1}, {at, 1}, {at + a * core, 1}, {at + b * core, 1});
            mesh.quad({at + a * core, 1}, {at + b * core, 1}, {at + a * rim, 0}, {at + b * rim, 0});
        }
}

}  // namespace

std::optional<double> valueAt(const std::vector<Sample>& samples, double meters) {
    if (samples.empty()) return std::nullopt;
    const auto after = std::ranges::lower_bound(samples, meters, {}, &Sample::meters);
    if (after == samples.end()) return samples.back().value;
    if (after == samples.begin()) return after->value;
    const Sample& before = *(after - 1);
    const double gap = after->meters - before.meters;
    return gap <= 0 ? after->value : std::lerp(before.value, after->value, (meters - before.meters) / gap);
}

std::vector<double> ticks(double least, double most, const std::vector<double>& steps, std::size_t count) {
    for (const double step : steps) {
        const double first = std::ceil(least / step - 1e-9), last = std::floor(most / step + 1e-9);
        if (last - first + 1 > static_cast<double>(count)) continue;
        std::vector<double> all;
        for (double at = first; at <= last; ++at) all.push_back(at * step);
        return all;
    }
    return {};
}

Chart::Chart(std::vector<Sample> rate, std::vector<Sample> ground, double meters, bool speed, QQuickItem* parent)
    : QQuickItem(parent),
      rate_(std::move(rate)),
      ground_(std::move(ground)),
      meters_(std::max(1.0, meters)),
      speed_(speed),
      cursor_(new RoundedRect(this)),
      dot_(new RoundedRect(this)) {
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::LeftButton);
    if (speed_)
        for (Sample& each : rate_) each.value = 3'600'000 / std::max(1.0, each.value);

    std::vector<double> sorted;
    for (const Sample& each : rate_) sorted.push_back(each.value);
    std::ranges::sort(sorted);
    if (!sorted.empty()) {
        // A stop at a crossing may leave the chart, or the rest of it would be a flat line.
        const auto at = [&](double part) { return sorted[static_cast<std::size_t>(std::lround(part * static_cast<double>(sorted.size() - 1)))]; };
        double least = at(0.02), most = at(0.96);
        const double more = std::max((most - least) * 0.12, ((speed_ ? LEAST_SPEED : LEAST_PACE) - (most - least)) / 2);
        least = std::max(0.0, least - more);
        most += more;
        slow_ = speed_ ? least : most;
        fast_ = speed_ ? most : least;
    }
    if (!ground_.empty()) {
        const auto [low, high] = std::ranges::minmax(ground_ | std::views::transform(&Sample::value));
        low_ = low;
        high_ = std::max(high, low + LEAST_HILL);
    }

    const std::vector<double> rates = speed_ ? std::vector<double>{1, 2, 5, 10, 20, 50}
                                             : std::vector<double>{10e3, 15e3, 30e3, 60e3, 120e3, 300e3, 600e3, 1800e3};
    for (const double at : ticks(std::min(slow_, fast_), std::max(slow_, fast_), rates, 3)) {
        auto* line = new RoundedRect(this);
        line->setColor(colors::Line);
        across_.push_back({at, line, new Text(speed_ ? QString::number(at) : timeText(std::llround(at)), type::text(13), colors::Ink3, this)});
    }
    for (const double at : ticks(1, meters_, {200, 500, 1000, 2000, 5000, 10e3, 20e3, 50e3, 100e3, 500e3}, 5))
        along_.push_back({at, nullptr, new Text(QStringLiteral("%1 km").arg(at / 1000), type::text(13), colors::Ink3, this)});

    cursor_->setColor(colors::Ink3);
    cursor_->setZ(1);
    dot_->setZ(1);
    dot_->setColor(colors::AccentMark);
    dot_->setBorder(colors::Ground, 2);
    dot_->setRadius(DOT / 2);
    dot_->setSize(QSizeF(DOT, DOT));
    cursor_->setVisible(false);
    dot_->setVisible(false);
    settle_.setSingleShot(true);
    settle_.setInterval(SETTLE_MS);
    connect(&settle_, &QTimer::timeout, this, [this] { readAt(pressed_.x()); });
    linger_.setSingleShot(true);
    linger_.setInterval(LINGER_MS);
    connect(&linger_, &QTimer::timeout, this, &Chart::leave);
    if (rate_.empty()) return;
    const auto [least, most] = std::ranges::minmax(rate_ | std::views::transform(&Sample::value));
    const QString words = QStringLiteral("%1 from %2 to %3 over %4 km")
                              .arg(speed_ ? QStringLiteral("Speed") : QStringLiteral("Pace"), rateWords(speed_ ? least : most),
                                   speed_ ? rateWords(most) : QStringLiteral("%1 per km").arg(rateWords(least)), kmText(meters_));
    speak(this, [words] { return Speech{.name = words, .role = QAccessible::Graphic}; });
}

double Chart::high() { return PLOT + 8 + 20 * type::sized(13) / 13; }

double Chart::xOf(double meters) const { return side() + (width() - side()) * std::clamp(meters / meters_, 0.0, 1.0); }

double Chart::yOf(double rate) const {
    return PEN + (PLOT - 2 * PEN) * std::clamp((rate - fast_) / (slow_ - fast_), 0.0, 1.0);
}

QString Chart::rateWords(double rate) const { return speed_ ? QStringLiteral("%1 km/h").arg(rate, 0, 'f', 1) : timeText(std::llround(rate)); }

void Chart::read(double meters) {
    const auto rate = valueAt(rate_, meters);
    if (!rate) return;
    linger_.stop();
    meters = std::clamp(meters, 0.0, meters_);
    const double x = std::round(xOf(meters));
    cursor_->setPosition(QPointF(x, 0));
    cursor_->setSize(QSizeF(1, PLOT));
    dot_->setPosition(QPointF(x + 0.5 - DOT / 2, yOf(*rate) - DOT / 2));
    cursor_->setVisible(true);
    dot_->setVisible(true);
    QString words = QStringLiteral("%1 km, %2").arg(kmText(meters), rateWords(*rate));
    if (const auto high = valueAt(ground_, meters)) words += QStringLiteral(", %1").arg(heightText(*high));
    emit reading(meters, words);
}

void Chart::readAt(double x) { read((x - side()) / std::max(1.0, width() - side()) * meters_); }

void Chart::leave() {
    settle_.stop();
    linger_.stop();
    if (!cursor_->isVisible()) return;
    cursor_->setVisible(false);
    dot_->setVisible(false);
    emit left();
}

void Chart::mousePressEvent(QMouseEvent* event) {
    pressed_ = event->position();
    held_ = true;
    settle_.start();
}

void Chart::mouseMoveEvent(QMouseEvent* event) {
    const QPointF by = event->position() - pressed_;
    if (!keepMouseGrab() && settle_.isActive() && (std::abs(by.x()) < 6 || std::abs(by.x()) < std::abs(by.y()))) return;
    settle_.stop();
    if (std::abs(by.x()) > 6 && std::abs(by.x()) > std::abs(by.y())) setKeepMouseGrab(true);
    readAt(event->position().x());
}

void Chart::mouseReleaseEvent(QMouseEvent* event) {
    held_ = false;
    setKeepMouseGrab(false);
    settle_.stop();
    readAt(event->position().x());
    linger_.start();
}

void Chart::mouseUngrabEvent() {
    setKeepMouseGrab(false);
    if (std::exchange(held_, false)) leave();
}

void Chart::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    leave();
    for (const Tick& each : across_) {
        const double y = std::round(yOf(each.at));
        each.line->setPosition(QPointF(side(), y));
        each.line->setSize(QSizeF(std::max(0.0, next.width() - side()), 1));
        each.label->setPosition(QPointF(0, y - each.label->implicitHeight() / 2));
    }
    double taken = next.width() + 10;
    for (const Tick& each : along_ | std::views::reverse) {
        const double wide = each.label->implicitWidth();
        const double x = std::min(xOf(each.at) - wide / 2, next.width() - wide);
        each.label->setPosition(QPointF(x, PLOT + 8));
        const bool room = x + wide + 10 <= taken;
        each.label->setVisible(room);
        if (room) taken = x;
    }
    update();
}

QSGNode* Chart::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (!old) {
        old = new QSGNode;
        old->appendChildNode(blankNode());
        old->appendChildNode(blankNode());
    }
    const double soft = 1 / std::max(1.0, window()->effectiveDevicePixelRatio());

    Mesh hill(colors::Tile);
    const auto top = [&](const Sample& at) { return PLOT - 6 - (PLOT * 0.5) * (at.value - low_) / (high_ - low_); };
    for (std::size_t i = 0; i + 1 < ground_.size(); ++i) {
        const Sample &a = ground_[i], &b = ground_[i + 1];
        const QPointF left(xOf(a.meters), top(a)), right(xOf(b.meters), top(b)), up(0, -soft);
        hill.quad({left + up, 0}, {right + up, 0}, {left, 1}, {right, 1});
        hill.quad({left, 1}, {right, 1}, {{left.x(), PLOT}, 1}, {{right.x(), PLOT}, 1});
    }
    hill.into(static_cast<QSGGeometryNode*>(old->firstChild()));

    Mesh line(colors::Ink);
    std::vector<QPointF> points;
    for (const Sample& each : rate_) {
        const QPointF at(xOf(each.meters), yOf(each.value));
        if (points.empty() || at.x() - points.back().x() > 0.5) points.push_back(at);
    }
    stroke(line, points, PEN, soft);
    line.into(static_cast<QSGGeometryNode*>(old->lastChild()));
    return old;
}

}  // namespace hermes::run

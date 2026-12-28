// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/parts.hpp"

#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>
#include <QTextLayout>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double STROKE = 2.2;
constexpr int HOLD_FIRST = 380;
constexpr int HOLD_NEXT = 80;
}  // namespace

Glyph::Glyph(Sign sign, double side, const QColor& color, QQuickItem* parent) : QQuickItem(parent) {
    setSize(QSizeF(side, side));
    // A bar through (x, y), both as parts of the side, `length` long and turned by `angle`.
    const auto bar = [&](double x, double y, double length, double angle) {
        auto* rect = new RoundedRect(this);
        rect->setColor(color);
        rect->setRadius(STROKE / 2);
        rect->setSize(QSizeF(length * side, STROKE));
        rect->setPosition(QPointF(x * side - rect->width() / 2, y * side - STROKE / 2));
        rect->setTransformOrigin(QQuickItem::Center);
        rect->setRotation(angle);
    };
    constexpr double ARM = 0.5;
    constexpr double OFF = 0.155;
    switch (sign) {
        case Sign::Left: bar(0.5, 0.5 - OFF, ARM, -45); bar(0.5, 0.5 + OFF, ARM, 45); break;
        case Sign::Right: bar(0.5, 0.5 - OFF, ARM, 45); bar(0.5, 0.5 + OFF, ARM, -45); break;
        case Sign::Up: bar(0.5 - OFF, 0.5, ARM, -45); bar(0.5 + OFF, 0.5, ARM, 45); break;
        case Sign::Down: bar(0.5 - OFF, 0.5, ARM, 45); bar(0.5 + OFF, 0.5, ARM, -45); break;
        case Sign::Plus: bar(0.5, 0.5, 0.8, 0); bar(0.5, 0.5, 0.8, 90); break;
        case Sign::Minus: bar(0.5, 0.5, 0.8, 0); break;
        case Sign::Cross: bar(0.5, 0.5, 0.9, 45); bar(0.5, 0.5, 0.9, -45); break;
        case Sign::Check: bar(0.27, 0.62, 0.38, 45); bar(0.62, 0.48, 0.72, -50); break;
    }
}

Key::Key(Sign sign, bool repeats, QQuickItem* parent)
    : Pressable(parent), ground_(new RoundedRect(this)), glyph_(new Glyph(sign, 18, colors::Ink, this)) {
    ground_->setRadius(12);
    ground_->setColor(colors::Raised);
    ground_->setBorder(colors::Edge, 1);
    if (repeats) {
        repeat_ = new QTimer(this);
        connect(repeat_, &QTimer::timeout, this, [this] {
            repeated_ = true;
            repeat_->setInterval(HOLD_NEXT);
            emit struck();
        });
    }
    connect(this, &Pressable::pressedChanged, this, [this](bool pressed) {
        colour(pressed);
        if (!repeat_) return;
        if (pressed) {
            repeated_ = false;
            repeat_->start(HOLD_FIRST);
        } else {
            repeat_->stop();
        }
    });
    connect(this, &Pressable::clicked, this, [this] {
        if (!std::exchange(repeated_, false)) emit struck();
    });
}

void Key::setBare() {
    bare_ = true;
    ground_->setBorder(QColor(Qt::transparent), 0);
    glyph_->setOpacity(0.75);
    colour(false);
}

void Key::setDead() {
    glyph_->setOpacity(0.2);
    setEnabled(false);
}

void Key::colour(bool pressed) {
    if (bare_) return ground_->setColor(pressed ? colors::white(0.1) : QColor(Qt::transparent));
    ground_->setColor(pressed ? colors::Raised.lighter(135) : colors::Raised);
}

void Key::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    ground_->setSize(next.size());
    glyph_->setPosition(QPointF((next.width() - glyph_->width()) / 2, (next.height() - glyph_->height()) / 2));
}

Row::Row(const QString& title, const QString& detail, const QString& right, QQuickItem* parent)
    : Pressable(parent),
      ground_(new RoundedRect(this)),
      line_(new RoundedRect(this)),
      title_(new Text(title, type::text(17, QFont::DemiBold), colors::Ink, this)),
      detail_(new Text(detail, type::text(14), colors::Ink3, this)),
      right_(new Text(right, type::text(15), colors::Ink3, this)) {
    ground_->setRadius(10);
    line_->setColor(colors::Line);
    detail_->setVisible(!detail.isEmpty());
    connect(this, &Pressable::pressedChanged, this,
            [this](bool pressed) { ground_->setColor(pressed ? colors::white(0.06) : QColor(Qt::transparent)); });
}

void Row::setHairline(bool shown) { line_->setVisible(shown); }

void Row::setChevron() {
    delete mark_;
    mark_ = new Glyph(Sign::Right, 14, colors::Ink3, this);
    place();
}

void Row::setChecked(bool checked) {
    delete mark_;
    mark_ = checked ? new Glyph(Sign::Check, 18, colors::Ink, this) : nullptr;
    title_->setColor(checked ? colors::Ink : colors::Ink2);
    place();
}

void Row::setInset(double left, double right) {
    insetLeft_ = left;
    insetRight_ = right;
    place();
}

void Row::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void Row::place() {
    ground_->setPosition(QPointF(insetLeft_ / 2, 2));
    ground_->setSize(QSizeF(std::max(0.0, width() - insetLeft_), std::max(0.0, height() - 4)));
    line_->setPosition(QPointF(insetLeft_, height() - 1));
    line_->setSize(QSizeF(std::max(0.0, width() - 2 * insetLeft_), 1));
    double edge = width() - insetLeft_ - insetRight_;
    if (mark_) {
        edge -= mark_->width();
        mark_->setPosition(QPointF(edge, (height() - mark_->height()) / 2));
        edge -= 10;
    }
    right_->setPosition(QPointF(edge - right_->implicitWidth(), (height() - right_->implicitHeight()) / 2));
    if (!right_->text().isEmpty()) edge -= right_->implicitWidth() + 12;
    const double wide = std::max(1.0, edge - insetLeft_);
    const double tall = title_->implicitHeight() + (detail_->isVisible() ? detail_->implicitHeight() + 1 : 0);
    title_->setPosition(QPointF(insetLeft_, (height() - tall) / 2));
    title_->setWidth(wide);
    detail_->setPosition(QPointF(insetLeft_, title_->y() + title_->implicitHeight() + 1));
    detail_->setWidth(wide);
}

Chip::Chip(const QString& label, QQuickItem* parent)
    : Pressable(parent),
      ground_(new RoundedRect(this)),
      label_(new Text(label, type::text(14, QFont::DemiBold), colors::Ink2, this)) {
    ground_->setRadius(12);
    setSize(QSizeF(label_->implicitWidth() + 26, 40));
    setOn(false);
}

void Chip::setOn(bool on) {
    on_ = on;
    ground_->setColor(on ? colors::Raised : QColor(Qt::transparent));
    ground_->setBorder(on ? colors::white(0.22) : colors::Line, 1);
    label_->setColor(on ? colors::Ink : colors::Ink3);
}

void Chip::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    ground_->setSize(next.size());
    label_->setPosition(QPointF((next.width() - label_->implicitWidth()) / 2, (next.height() - label_->implicitHeight()) / 2));
}

double flow(const std::vector<Chip*>& chips, double y, double width) {
    double x = 0;
    double at = y;
    for (Chip* chip : chips) {
        if (x > 0 && x + chip->width() > width) {
            x = 0;
            at += chip->height() + 8;
        }
        chip->setPosition(QPointF(x, at));
        x += chip->width() + 8;
    }
    return chips.empty() ? 0 : at + chips.back()->height() - y;
}

Paragraph::Paragraph(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent)
    : QQuickItem(parent), text_(text), font_(font), color_(color) {}

double Paragraph::wrap(double width) {
    if (width == wrapped_) return height();
    wrapped_ = width;
    qDeleteAll(childItems());
    double y = 0;
    for (const QString& part : text_.split(QLatin1Char('\n'))) {
        if (part.trimmed().isEmpty()) {
            y += 8;
            continue;
        }
        QTextLayout layout(part, font_);
        layout.beginLayout();
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(width);
            auto* text = new Text(part.mid(line.textStart(), line.textLength()).trimmed(), font_, color_, this);
            text->setY(y);
            y += text->implicitHeight() + 3;
        }
        layout.endLayout();
    }
    setSize(QSizeF(width, y));
    return y;
}

double fitted(const QString& text, double width, double most, double least) {
    double size = most;
    while (size > least && QFontMetricsF(type::text(size, QFont::Bold)).horizontalAdvance(text) > width) --size;
    return size;
}

}  // namespace hermes::gym

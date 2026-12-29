// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/parts.hpp"

#include "hermes/ui/scene/spoken.hpp"

#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>
#include <QTextLayout>
#include <QMouseEvent>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double STROKE = 2;
constexpr double THIN = 1.8;
constexpr int HOLD_FIRST = 380;
constexpr int HOLD_NEXT = 80;

QString spokenName(Sign sign) {
    switch (sign) {
        case Sign::Plus: return QStringLiteral("More");
        case Sign::Minus: return QStringLiteral("Less");
        case Sign::Cross: return QStringLiteral("Remove");
        case Sign::Sliders: return QStringLiteral("Settings");
        case Sign::Aim: return QStringLiteral("Follow me on the map");
        case Sign::Friends: return QStringLiteral("Your code and friends");
        default: return {};
    }
}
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
        filled_.push_back(rect);
    };
    const auto ring = [&](double x, double y, double wide, double high, double radius) {
        auto* rect = new RoundedRect(this);
        rect->setBorder(color, THIN);
        rect->setColor(QColor(Qt::transparent));
        rect->setRadius(radius * side);
        rect->setSize(QSizeF(wide * side, high * side));
        rect->setPosition(QPointF((x - wide / 2) * side, (y - high / 2) * side));
        ringed_.push_back(rect);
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
        case Sign::Grip: bar(0.5, 0.37, 0.8, 0); bar(0.5, 0.63, 0.8, 0); break;
        case Sign::Sliders:
            bar(0.29, 0.3, 0.42, 0); ring(0.65, 0.3, 0.28, 0.28, 0.14); bar(0.89, 0.3, 0.16, 0);
            bar(0.11, 0.72, 0.16, 0); ring(0.35, 0.72, 0.28, 0.28, 0.14); bar(0.71, 0.72, 0.42, 0);
            break;
        case Sign::Day: ring(0.5, 0.54, 0.78, 0.74, 0.16); bar(0.5, 0.4, 0.72, 0); bar(0.32, 0.14, 0.2, 90); bar(0.68, 0.14, 0.2, 90); break;
        case Sign::Lines: bar(0.5, 0.24, 0.76, 0); bar(0.5, 0.5, 0.76, 0); bar(0.34, 0.76, 0.44, 0); break;
        case Sign::Route: ring(0.22, 0.78, 0.3, 0.3, 0.15); ring(0.78, 0.22, 0.3, 0.3, 0.15); bar(0.5, 0.5, 0.5, -45); break;
        case Sign::Aim: ring(0.5, 0.5, 0.62, 0.62, 0.31); bar(0.5, 0.08, 0.2, 90); bar(0.5, 0.92, 0.2, 90); bar(0.08, 0.5, 0.2, 0); bar(0.92, 0.5, 0.2, 0); break;
        case Sign::Friends: ring(0.36, 0.3, 0.32, 0.32, 0.16); ring(0.36, 0.76, 0.6, 0.34, 0.17); ring(0.76, 0.36, 0.24, 0.24, 0.12); bar(0.86, 0.68, 0.22, 0); bar(0.88, 0.9, 0.18, 0); break;
        case Sign::Clap: ring(0.62, 0.64, 0.56, 0.5, 0.14); bar(0.52, 0.26, 0.36, -65); bar(0.16, 0.64, 0.5, 90); break;
        case Sign::Chat: ring(0.5, 0.43, 0.86, 0.66, 0.2); bar(0.32, 0.86, 0.24, -50); break;
        case Sign::Share: bar(0.5, 0.36, 0.62, 90); bar(0.39, 0.17, 0.32, -45); bar(0.61, 0.17, 0.32, 45); bar(0.14, 0.72, 0.32, 90); bar(0.86, 0.72, 0.32, 90); bar(0.5, 0.9, 0.76, 0); break;
        case Sign::Pencil: bar(0.56, 0.4, 0.8, -45); bar(0.5, 0.9, 0.76, 0); break;
        case Sign::Bin: ring(0.5, 0.6, 0.58, 0.68, 0.12); bar(0.5, 0.22, 0.84, 0); bar(0.5, 0.08, 0.28, 0); break;
        case Sign::More: bar(0.16, 0.5, 0.12, 0); bar(0.5, 0.5, 0.12, 0); bar(0.84, 0.5, 0.12, 0); break;
        case Sign::Trophy: ring(0.5, 0.34, 0.54, 0.56, 0.2); bar(0.5, 0.74, 0.22, 90); bar(0.5, 0.9, 0.5, 0); break;
        case Sign::Streets: ring(0.5, 0.5, 0.82, 0.82, 0.16); bar(0.5, 0.5, 0.78, 90); bar(0.29, 0.42, 0.36, 0); bar(0.71, 0.64, 0.36, 0); break;
    }
}

void Glyph::setColor(const QColor& color) {
    for (RoundedRect* rect : filled_) rect->setColor(color);
    for (RoundedRect* rect : ringed_) rect->setBorder(color, THIN);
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
    speakAs(this, spokenName(sign));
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
    ground_->setColor(pressed ? colors::pressed(colors::Raised) : colors::Raised);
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
            [this](bool pressed) { if (!lifted_) ground_->setColor(pressed ? colors::white(0.06) : QColor(Qt::transparent)); });
}

void Row::setTitle(const QString& title) {
    title_->setText(title);
    place();
}

void Row::setDetail(const QString& detail) {
    detail_->setText(detail);
    detail_->setVisible(!detail.isEmpty());
    place();
}

void Row::setPicture(const QImage& image, double side) {
    if (!picture_) {
        picture_ = new Picture(this);
        frame_ = new RoundedRect(this);
        frame_->setBorder(colors::Edge, 1);
        frame_->setRadius(12);
    }
    picture_->setImage(image);
    picture_->setSize(QSizeF(side, side));
    frame_->setSize(QSizeF(side, side));
    place();
}

void Row::setRightDetail(const QString& detail) {
    below_ = new Text(detail, type::text(14), colors::Ink3, this);
    place();
}

void Row::setHairline(bool shown) { line_->setVisible(shown); }

void Row::setSign(Sign sign) {
    delete mark_;
    mark_ = new Glyph(sign, sign == Sign::Right ? 14 : 18, sign == Sign::Right ? colors::Ink3 : colors::Ink2, this);
    place();
}

void Row::setRightStrong() {
    right_->setFont(type::text(15, QFont::DemiBold));
    right_->setColor(colors::Ink);
}

void Row::setRightLow() {
    low_ = true;
    place();
}

void Row::setLifted(bool lifted) {
    lifted_ = lifted;
    ground_->setColor(lifted ? colors::Lifted : QColor(Qt::transparent));
    ground_->setBorder(lifted ? colors::Edge : QColor(Qt::transparent), 1);
    line_->setOpacity(lifted ? 0 : 1);
}

void Row::setChecked(bool checked) {
    delete mark_;
    mark_ = checked ? new Glyph(Sign::Check, 18, colors::Ink, this) : nullptr;
    title_->setColor(checked ? colors::Ink : colors::Ink2);
    place();
    speak(this, [this, checked] {
        return Speech{.name = wordsOn(this), .role = QAccessible::CheckBox, .on = checked, .press = [this] { emit clicked(); }};
    });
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
    // A row without an inset of its own still gets a ground wider than its words.
    const double out = insetLeft_ > 0 ? -insetLeft_ / 2 : 10;
    ground_->setPosition(QPointF(-out, 2));
    ground_->setSize(QSizeF(std::max(0.0, width() + 2 * out), std::max(0.0, height() - 4)));
    line_->setPosition(QPointF(insetLeft_, height() - 1));
    line_->setSize(QSizeF(std::max(0.0, width() - 2 * insetLeft_), 1));
    const double off = (height() - arrange(width())) / 2;
    for (Text* text : {title_, detail_, right_, below_})
        if (text) text->setY(text->y() + off);
    if (mark_) mark_->setPosition(QPointF(width() - insetLeft_ - insetRight_ - mark_->width(), (height() - mark_->height()) / 2));
    if (!picture_) return;
    picture_->setPosition(QPointF(insetLeft_, (height() - picture_->height()) / 2));
    frame_->setPosition(picture_->position());
}

double Row::arrange(double width) {
    double edge = width - insetLeft_ - insetRight_;
    if (mark_) edge -= mark_->width() + 10;
    const double left = insetLeft_ + (picture_ ? picture_->width() + 14 : 0);
    const double whole = std::max(1.0, edge - left);
    const bool detailed = detail_->isVisible();
    const double beside = right_->text().isEmpty() ? 0 : std::max(right_->implicitWidth(), below_ ? below_->implicitWidth() : 0) + 12;
    // Enlarged words that leave each other no room stand below each other.
    const double least = std::max(low_ ? 0 : title_->implicitWidth(), detailed ? detail_->implicitWidth() : 0);
    const bool stacked = type::scale() > 1 && beside > 0 && std::min(least, whole * 0.6) > whole - beside;
    const double wide = stacked ? whole : std::max(1.0, whole - beside);

    title_->setPosition(QPointF(left, 0));
    right_->fit(0, 1);
    double y = title_->fit(low_ ? whole : wide);
    detail_->setPosition(QPointF(left, y + 1));
    if (const double more = detail_->fit(wide); detailed) y += more + 1;
    if (stacked) {
        right_->setPosition(QPointF(left, y + 1));
        y += right_->fit(whole) + 1;
        if (!below_) return y;
        below_->setPosition(QPointF(left + right_->implicitWidth() + 12, right_->y()));
        if (below_->x() + below_->implicitWidth() <= edge) return y;
        below_->setPosition(QPointF(left, y));
        return y + below_->implicitHeight();
    }
    const double both = right_->implicitHeight() + (below_ ? below_->implicitHeight() + 1 : 0);
    const double top = low_ ? detail_->y() + (detail_->implicitHeight() - right_->implicitHeight()) / 2 : (y - both) / 2;
    right_->setPosition(QPointF(edge - right_->implicitWidth(), top));
    if (below_) below_->setPosition(QPointF(edge - below_->implicitWidth(), top + right_->implicitHeight() + 1));
    return y;
}

double Row::tall(double width, double least) {
    if (type::scale() <= 1) return least;
    const double needs = arrange(width) + (detail_->isVisible() ? 20 : 24);
    place();
    return std::max(least, needs);
}

Chip::Chip(const QString& label, QQuickItem* parent)
    : Pressable(parent),
      ground_(new RoundedRect(this)),
      label_(new Text(label, type::text(14, QFont::DemiBold), colors::Ink2, this)) {
    ground_->setRadius(12);
    setSize(QSizeF(label_->implicitWidth() + 26, type::high(40)));
    setOn(false);
    speak(this, [this] {
        // In a row of its own kind only one can be on.
        return Speech{.name = label_->text(), .role = quiet_ ? QAccessible::RadioButton : QAccessible::CheckBox, .on = on_, .press = [this] { emit clicked(); }};
    });
}

void Chip::setQuiet() {
    quiet_ = true;
    setOn(on_);
}

void Chip::setOn(bool on) {
    on_ = on;
    ground_->setColor(on ? colors::Raised : QColor(Qt::transparent));
    ground_->setBorder(!on && quiet_ ? QColor(Qt::transparent) : colors::Edge, 1);
    label_->setColor(on ? colors::Ink : colors::Ink3);
}

void Chip::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    ground_->setSize(next.size());
    label_->setPosition(QPointF((next.width() - label_->implicitWidth()) / 2, (next.height() - label_->implicitHeight()) / 2));
}

Segments::Segments(const QStringList& labels, QQuickItem* parent)
    : QQuickItem(parent), ground_(new RoundedRect(this)), window_(new QQuickItem(this)), strip_(new QQuickItem(window_)) {
    ground_->setColor(colors::Ground);
    ground_->setBorder(colors::Line, 1);
    ground_->setRadius(14);
    window_->setClip(true);
    for (RoundedRect*& fade : fades_) {
        // A gradient runs downwards, so these lie on their side.
        fade = new RoundedRect(window_);
        fade->setZ(1);
        fade->setGradient(QColor(colors::Ground.red(), colors::Ground.green(), colors::Ground.blue(), 0), colors::Ground);
        fade->setTransformOrigin(QQuickItem::TopLeft);
    }
    fades_[0]->setRotation(90);
    fades_[1]->setRotation(-90);
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
    for (const QString& label : labels) {
        auto* chip = new Chip(label, strip_);
        chip->setQuiet();
        connect(chip, &Pressable::clicked, this, [this, index = static_cast<int>(chips_.size())] {
            select(index);
            emit chosen(index);
        });
        chips_.push_back(chip);
    }
    speak(this, [this] {
        Speech pane{.role = QAccessible::Pane, .reveal = [this](const QQuickItem* item) {
            const auto chip = std::ranges::find(chips_, item);
            if (chip != chips_.end()) reveal(**chip);
        }};
        if (most_ > 0) pane.step = [this](int by) { slideTo(offset_ + by * window_->width() * 0.8); };
        return pane;
    });
}

void Segments::select(int index) {
    selected_ = index;
    for (std::size_t i = 0; i < chips_.size(); ++i) chips_[i]->setOn(static_cast<int>(i) == index);
    place();
    if (index < 0 || index >= std::ssize(chips_)) return;
    reveal(*chips_[static_cast<std::size_t>(index)]);
}

/// Whole on screen, with a bit of its neighbour.
void Segments::reveal(const Chip& chip) {
    if (chip.x() - 24 < offset_) slideTo(chip.x() - 24);
    if (chip.x() + chip.width() + 24 > offset_ + window_->width()) slideTo(chip.x() + chip.width() + 24 - window_->width());
}

void Segments::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    ground_->setSize(next.size());
    window_->setPosition(QPointF(3, 3));
    window_->setSize(QSizeF(std::max(0.0, next.width() - 6), std::max(0.0, next.height() - 6)));
    select(selected_);
}

void Segments::place() {
    if (chips_.empty()) return;
    constexpr double PAD = 28;
    const double even = window_->width() / static_cast<double>(chips_.size());
    double needed = 0;
    double widest = 0;
    for (const Chip* chip : chips_) {
        needed += chip->textWidth() + PAD;
        widest = std::max(widest, chip->textWidth() + PAD);
    }
    const double spare = std::max(0.0, window_->width() - needed) / static_cast<double>(chips_.size());
    double x = 0;
    for (Chip* chip : chips_) {
        chip->setPosition(QPointF(x, 0));
        chip->setSize(QSizeF(widest <= even ? even : chip->textWidth() + PAD + spare, window_->height()));
        x += chip->width();
    }
    most_ = std::max(0.0, x - window_->width());
    slideTo(offset_);
}

void Segments::slideTo(double offset) {
    offset_ = std::clamp(offset, 0.0, most_);
    strip_->setX(-offset_);
    constexpr double FADE = 34;
    for (RoundedRect* fade : fades_) fade->setSize(QSizeF(window_->height(), FADE));
    fades_[0]->setPosition(QPointF(FADE, 0));
    fades_[1]->setPosition(QPointF(window_->width() - FADE, window_->height()));
    fades_[0]->setVisible(offset_ > 1);
    fades_[1]->setVisible(offset_ < most_ - 1);
}

bool Segments::childMouseEventFilter(QQuickItem*, QEvent* event) {
    auto* mouse = static_cast<QMouseEvent*>(event);
    if (event->type() == QEvent::MouseButtonPress) {
        pressX_ = mouse->scenePosition().x();
        pressOffset_ = offset_;
        sliding_ = false;
    } else if (event->type() == QEvent::MouseMove && most_ > 0 && !sliding_ && std::abs(mouse->scenePosition().x() - pressX_) > 10) {
        sliding_ = true;
        grabMouse();
        setKeepMouseGrab(true);
        return true;
    }
    return false;
}

void Segments::mouseMoveEvent(QMouseEvent* event) {
    if (sliding_) slideTo(pressOffset_ - (event->scenePosition().x() - pressX_));
}

void Segments::mouseReleaseEvent(QMouseEvent*) { mouseUngrabEvent(); }

void Segments::mouseUngrabEvent() {
    sliding_ = false;
    setKeepMouseGrab(false);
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
    : QQuickItem(parent), text_(text), font_(font), color_(color) {
    speak(this, [this] { return Speech{.name = text_}; });
}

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
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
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
    double size = type::sized(most);
    while (size > least && QFontMetricsF(type::exact(size, QFont::Bold)).horizontalAdvance(text) > width) --size;
    return size;
}

}  // namespace hermes::gym

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/text.hpp"

#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

namespace hermes::ui {

Text::Text(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

Text::Text(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent) : Text(parent) {
    text_ = text;
    font_ = font;
    color_ = color;
    measure();
}

void Text::setText(const QString& text) {
    text_ = text;
    measure();
    update();
}

void Text::setFont(const QFont& font) {
    font_ = font;
    measure();
    update();
}

void Text::setColor(const QColor& color) {
    color_ = color;
    update();
}

namespace {
double wideOf(const QFont& font, const QString& text) { return std::ceil(QFontMetricsF(font).horizontalAdvance(text)); }

QStringList brokenAt(const QFont& font, const QString& text, double width, int most) {
    if (width <= 0 || most == 1 || QFontMetricsF(font).horizontalAdvance(text) <= width) return {text};
    QStringList lines;
    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WordWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        const bool last = lines.size() + 1 == most;
        lines << (last ? text.mid(line.textStart()) : text.mid(line.textStart(), line.textLength())).trimmed();
        if (last) break;
    }
    layout.endLayout();
    return lines;
}
}  // namespace

Text::Lines Text::broken(double width) const {
    const double least = font_.pixelSize() / type::scale();
    QFont font = font_;
    while (true) {
        const QStringList lines = brokenAt(font, text_, width, most_);
        const auto wide = [&](const QString& each) { return wideOf(font, each) > width; };
        if (width <= 0 || font.pixelSize() - 1 < least || std::ranges::none_of(lines, wide)) return {font, lines};
        font.setPixelSize(font.pixelSize() - 1);
    }
}

void Text::measure() {
    const double wide = std::ceil(QFontMetricsF(font_).horizontalAdvance(text_));
    if (most_ <= 1) return setImplicitSize(wide, std::ceil(QFontMetricsF(font_).height()));
    const auto [font, lines] = broken(width());
    setImplicitSize(wide, std::ceil(QFontMetricsF(font).height() * static_cast<double>(lines.size())));
}

double Text::fit(double width, int most) {
    most_ = type::scale() > 1 ? most : 1;
    setWidth(width);
    measure();
    update();
    return implicitHeight();
}

bool Text::cut() const {
    if (width() <= 0) return false;
    const auto [font, lines] = broken(width());
    return std::ranges::any_of(lines, [&](const QString& each) { return wideOf(font, each) > width() + 1; });
}

void Text::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() == previous.width()) return;
    if (most_ > 1) measure();
    update();
}

QSGNode* Text::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGTextNode*>(old);
    if (!node) node = window()->createTextNode();
    node->clear();
    node->setColor(color_);
    node->setRenderType(QSGTextNode::QtRendering);
    const auto [font, lines] = broken(width());
    const QFontMetricsF metrics(font);
    // A single line made smaller stays in the middle of its own height.
    double y = most_ > 1 ? 0 : (QFontMetricsF(font_).height() - metrics.height()) / 2;
    for (const QString& each : lines) {
        const bool elide = width() > 0 && metrics.horizontalAdvance(each) > width();
        QTextLayout layout(elide ? metrics.elidedText(each, Qt::ElideRight, width()) : each, font);
        layout.beginLayout();
        QTextLine line = layout.createLine();
        line.setLineWidth(1e6);
        layout.endLayout();
        node->addTextLayout(QPointF(0, y), &layout);
        y += metrics.height();
    }
    return node;
}

}  // namespace hermes::ui

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double HEADER = 52;
constexpr double TOP = 12;
}  // namespace

Page::Page(QQuickItem* parent) : QQuickItem(parent), view_(new ScrollView(this)) { view_->setGutter(touch::GUTTER); }

void Page::setBack(const QString& label) {
    if (!back_) {
        back_ = new Button(label, Button::Kind::Plain, this);
        chevron_ = new Glyph(Sign::Left, 16, colors::Ink2, this);
        connect(back_, &Pressable::clicked, this, &Page::back);
    }
    back_->setLabel(label);
}

void Page::setAction(const QString& label) {
    if (!action_) {
        action_ = new Button(label, Button::Kind::Plain, this);
        connect(action_, &Pressable::clicked, this, &Page::action);
    }
    action_->setLabel(label);
}

QQuickItem* Page::column() const { return view_->content(); }
double Page::columnWidth() const { return std::max(0.0, width() - 2 * touch::GUTTER); }

void Page::setCovered(double height) {
    covered_ = height;
    // Nothing slides under what covers the foot.
    const double top = view_->y();
    view_->setSize(QSizeF(width(), std::max(0.0, footTop() - top)));
    view_->setPadding(0, 16);
    placeFoot();
}

void Page::setPinned(double height) { pinned_ = height; }

void Page::clear() {
    for (QQuickItem* child : column()->childItems()) {
        child->disconnect(this);
        child->setVisible(false);
        child->setParentItem(nullptr);
        child->deleteLater();
    }
}

void Page::scrollToTop() { view_->scrollTo(0); }

void Page::scrollToEnd() { view_->scrollTo(view_->maxOffset(), true); }

void Page::relay() {
    if (width() <= 0) return;
    view_->setContentHeight(lay(columnWidth()));
}

void Page::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    const double top = back_ || action_ ? HEADER : TOP;
    if (back_) {
        chevron_->setPosition(QPointF(touch::GUTTER - 4, (HEADER - chevron_->height()) / 2));
        const double room = width() - (action_ ? action_->implicitWidth() : 0) - 2 * touch::GUTTER - 20;
        back_->setPosition(QPointF(touch::GUTTER + 4, 2));
        back_->setSize(QSizeF(std::min(back_->implicitWidth(), room), touch::TARGET));
    }
    if (action_) {
        action_->setSize(QSizeF(action_->implicitWidth(), touch::TARGET));
        action_->setPosition(QPointF(width() - touch::GUTTER - action_->width() + 12, 2));
    }
    view_->setPosition(QPointF(0, top + pinned_));
    setCovered(covered_);
    relay();
}

namespace {
template <typename Visit>
void walk(const QQuickItem* item, Visit visit) {
    for (QQuickItem* child : item->childItems()) {
        if (child->opacity() <= 0 || !child->isVisible()) continue;
        visit(child);
        walk(child, visit);
    }
}
}  // namespace

QStringList Page::texts() const {
    QStringList all;
    walk(column(), [&](QQuickItem* item) {
        if (const auto* text = qobject_cast<Text*>(item); text && !text->text().isEmpty()) all << text->text();
    });
    return all;
}

void Page::press(const QString& label) {
    Pressable* found = nullptr;
    walk(this, [&](QQuickItem* item) {
        const auto* text = qobject_cast<Text*>(item);
        if (!found && text && text->text() == label) found = qobject_cast<Pressable*>(item->parentItem());
    });
    if (!found) qFatal("nothing to press named %s", qPrintable(label));
    emit found->clicked();
}

}  // namespace hermes::gym

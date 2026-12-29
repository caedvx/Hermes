// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double HEADER = 52;
constexpr double TOP = 12;
constexpr double END = 14;
}  // namespace

Page::Page(QQuickItem* parent) : QQuickItem(parent), view_(new ScrollView(this)) { view_->setGutter(touch::GUTTER); }

void Page::setBack(const QString& label) {
    if (!back_) {
        back_ = new Button(label, Button::Kind::Plain, this);
        chevron_ = new Glyph(Sign::Left, 16, colors::Ink2, this);
        connect(back_, &Pressable::clicked, this, &Page::back);
    }
    back_->setLabel(label);
    const QString back = QStringLiteral("Back");
    speakAs(back_, label == back ? back : QStringLiteral("%1, %2").arg(back, label));
}

void Page::setAction(const QString& label) {
    if (!action_) {
        action_ = new Button(label, Button::Kind::Plain, this);
        connect(action_, &Pressable::clicked, this, &Page::action);
    }
    action_->setLabel(label);
}

void Page::setNote(const QString& note) {
    if (!note_) note_ = new Text(QString(), type::text(15), colors::Ink2, this);
    if (note_->text() == note) return;
    note_->setText(note);
    placeHeader();
}

QQuickItem* Page::column() const { return view_->content(); }
double Page::columnWidth() const { return std::max(0.0, width() - 2 * touch::GUTTER); }
double Page::viewHeight() const { return std::max(0.0, footTop() - view_->y() - END); }

void Page::setCovered(double height) {
    covered_ = height;
    // Nothing slides under what covers the foot.
    const double top = view_->y();
    view_->setSize(QSizeF(width(), std::max(0.0, footTop() - top)));
    view_->setPadding(0, END);
    placeFoot();
    relay();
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

void Page::placeHeader() {
    double right = width() - touch::GUTTER;
    if (action_) {
        action_->setSize(QSizeF(action_->implicitWidth(), touch::TARGET));
        action_->setPosition(QPointF(right + 12 - action_->width(), 2));
        right -= action_->implicitWidth();
    }
    if (note_) {
        // The name matters more than the note.
        note_->setVisible(!back_ || back_->implicitWidth() + touch::GUTTER + 12 <= right - note_->implicitWidth());
    }
    if (note_ && note_->isVisible()) {
        note_->setPosition(QPointF(right - note_->implicitWidth(), (HEADER - note_->implicitHeight()) / 2));
        right -= note_->implicitWidth();
    }
    if (!back_) return;
    chevron_->setPosition(QPointF(touch::GUTTER - 4, (HEADER - chevron_->height()) / 2));
    back_->setPosition(QPointF(touch::GUTTER + 4, 2));
    back_->setSize(QSizeF(std::min(back_->implicitWidth(), std::max(0.0, right - touch::GUTTER - 12)), touch::TARGET));
}

void Page::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    placeHeader();
    view_->setPosition(QPointF(0, (back_ || action_ ? HEADER : TOP) + pinned_));
    setCovered(covered_);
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
        if (const auto* whole = dynamic_cast<Paragraph*>(item)) all << whole->text();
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

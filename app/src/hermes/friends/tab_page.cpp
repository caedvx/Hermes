// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/tab_page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QTimer>

#include <algorithm>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {
constexpr double TOP = 12;
constexpr double TABS = 64;
constexpr double TAB = 54;
constexpr double PULL = 48;
constexpr int LATE_MS = 500;
}  // namespace

TabPage::TabPage(Tab tab, QQuickItem* parent)
    : StackPage(parent),
      title_(new Text(QStringLiteral("Friends"), type::text(29, QFont::Bold), colors::Ink, this)),
      news_(new Text(QStringLiteral("Updating"), type::text(14), colors::Ink3, this)),
      people_(new gym::Key(gym::Sign::Friends, false, this)),
      tabs_(new gym::Segments({QStringLiteral("Feed"), QStringLiteral("7 days"), QStringLiteral("Plans")}, this)),
      late_(new QTimer(this)) {
    speakAsHeading(title_);
    people_->setBare();
    connect(people_, &gym::Key::struck, this, &TabPage::openPeople);
    tabs_->select(static_cast<int>(tab));
    connect(tabs_, &gym::Segments::chosen, this, [this, tab](int index) {
        if (index != static_cast<int>(tab)) emit chose(static_cast<Tab>(index));
    });
    news_->setVisible(false);
    late_->setSingleShot(true);
    connect(late_, &QTimer::timeout, news_, [this] { news_->setVisible(true); });
    connect(column(), &QQuickItem::yChanged, this, &TabPage::moved);
}

void TabPage::setBusy(bool busy) {
    if (!busy) {
        late_->stop();
        news_->setVisible(false);
    } else if (!late_->isActive() && !news_->isVisible()) {
        late_->start(LATE_MS);
    }
}

double TabPage::offset() const {
    const auto* view = qobject_cast<ScrollView*>(column()->parentItem());
    return view ? view->offset() : 0;
}

void TabPage::scrollBack(double offset) {
    if (auto* view = qobject_cast<ScrollView*>(column()->parentItem())) view->scrollTo(offset);
}

void TabPage::moved() {
    const auto* view = qobject_cast<ScrollView*>(column()->parentItem());
    if (!view) return;
    if (view->overscroll() > -1) pulled_ = false;
    if (view->dragging() && view->overscroll() < -PULL && !std::exchange(pulled_, true)) emit pulled();
    if (high_ > 0 && high_ - view->offset() < 2 * view->height()) emit nearEnd();
}

double TabPage::lay(double width) {
    high_ = StackPage::lay(width);
    // A short column never scrolls, so it asks from here.
    QMetaObject::invokeMethod(this, &TabPage::moved, Qt::QueuedConnection);
    return high_;
}

void TabPage::geometryChange(const QRectF& next, const QRectF& previous) {
    title_->setPosition(QPointF(touch::GUTTER, TOP));
    const double tabs = type::scale() <= 1 ? TABS : std::max(TABS, TOP + title_->implicitHeight() + 6);
    people_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    // The sign, not the key around it, ends with the column.
    people_->setPosition(QPointF(next.width() - touch::GUTTER - touch::TARGET + 15, TOP + (title_->implicitHeight() - touch::TARGET) / 2));
    if (type::scale() > 1) news_->setWidth(std::min(news_->implicitWidth(), std::max(1.0, people_->x() - title_->x() - title_->implicitWidth() - 14)));
    news_->setPosition(QPointF(people_->x() - (news_->width() > 0 ? news_->width() : news_->implicitWidth()) - 4, TOP + (title_->implicitHeight() - news_->implicitHeight()) / 2 + 1));
    tabs_->setPosition(QPointF(touch::GUTTER, tabs));
    tabs_->setSize(QSizeF(std::max(0.0, next.width() - 2 * touch::GUTTER), TAB));
    setPinned(tabs + TAB + 8 - TOP);
    StackPage::geometryChange(next, previous);
}

}  // namespace hermes::friends

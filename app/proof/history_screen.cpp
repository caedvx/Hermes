// SPDX-License-Identifier: AGPL-3.0-or-later
#include "history_screen.hpp"

#include "sets_screen.hpp"

#include "hermes/gym_store.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDate>
#include <QLocale>

namespace hermes::proof {

using namespace hermes::ui;

namespace {
constexpr int DAYS = 200;
constexpr std::size_t PER_LINE = 3;
constexpr double HEAD = 104;

QString dayText(const QString& day) {
    return QLocale(QLocale::English).toString(QDate::fromString(day, Qt::ISODate), QStringLiteral("ddd d MMMM yyyy"));
}
}  // namespace

HistoryScreen::HistoryScreen(GymStore& store, QQuickItem* parent)
    : QQuickItem(parent),
      store_(store),
      view_(new ScrollView(this)),
      save_(new Button(QStringLiteral("Back up now"), Button::Kind::Neutral, this)),
      restore_(new Button(QStringLiteral("Restore"), Button::Kind::Neutral, this)),
      notice_(new Text(QString(), type::text(14), colors::Ink3, this)) {
    view_->setGutter(touch::GUTTER);
    connect(save_, &Pressable::clicked, this, &HistoryScreen::backUp);
    connect(restore_, &Pressable::clicked, this, &HistoryScreen::restore);
    rebuild();
}

void HistoryScreen::setNotice(const QString& text) { notice_->setText(text); }

void HistoryScreen::rebuild() {
    for (Text* line : lines_) delete line;
    lines_.clear();
    double y = 0;
    const auto line = [&](const QString& text, const QFont& font, const QColor& color, double gap) {
        auto* item = new Text(text, font, color, view_->content());
        item->setY(y);
        y += item->implicitHeight() + gap;
        lines_.push_back(item);
    };
    for (const GymDay& day : store_.history(DAYS)) {
        line(dayText(day.day), type::text(20, QFont::Bold), colors::Ink, 10);
        for (const GymDay::Entry& entry : day.entries) {
            line(entry.name, type::text(16, QFont::DemiBold), colors::Ink2, 2);
            for (std::size_t from = 0; from < entry.sets.size(); from += PER_LINE) {
                QStringList some;
                for (std::size_t i = from; i < std::min(entry.sets.size(), from + PER_LINE); ++i)
                    some << setText(entry.sets[i]);
                line(some.join(QStringLiteral(",  ")), type::text(16), colors::Ink3, 2);
            }
            y += 10;
        }
        y += 18;
    }
    if (lines_.empty()) line(QStringLiteral("Sets you log show up here."), type::text(16), colors::Ink3, 0);
    view_->setContentHeight(y);
    place();
}

QStringList HistoryScreen::lines() const {
    QStringList all;
    for (const Text* line : lines_) all << line->text();
    return all;
}

void HistoryScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void HistoryScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue) rebuild();
}

void HistoryScreen::place() {
    const double wide = width() - 2 * touch::GUTTER;
    save_->setPosition(QPointF(touch::GUTTER, 8));
    save_->setSize(QSizeF((wide - 8) / 2, touch::TARGET));
    restore_->setPosition(QPointF(touch::GUTTER + (wide + 8) / 2, 8));
    restore_->setSize(save_->size());
    notice_->setPosition(QPointF(touch::GUTTER, 66));
    notice_->setWidth(wide);
    view_->setPosition(QPointF(0, HEAD));
    view_->setSize(QSizeF(width(), std::max(0.0, height() - HEAD)));
    view_->setPadding(0, 12);
    for (Text* line : lines_) line->setWidth(wide);
}

}  // namespace hermes::proof

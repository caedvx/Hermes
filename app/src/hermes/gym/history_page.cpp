// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/history_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr int DAYS = 200;

/// "3 × 8 at 80 kg" when all sets were alike, else each set.
QString summary(const std::vector<GymSet>& sets) {
    const GymSet& first = sets.front();
    if (sets.size() > 1 && first.grams && first.reps && std::ranges::all_of(sets, [&](const GymSet& set) { return set == first; }))
        return QStringLiteral("%1 × %2 at %3 kg").arg(sets.size()).arg(*first.reps).arg(kilos(*first.grams));
    QStringList each;
    for (const GymSet& set : sets) each << setText(set);
    return each.join(QStringLiteral(", "));
}
}  // namespace

HistoryPage::HistoryPage(GymStore& store, QQuickItem* parent) : Page(parent), store_(store) { rebuild(); }

void HistoryPage::setNotice(const QString& text) {
    said_ = text;
    notice_->setText(text);
    relay();
}

void HistoryPage::rebuild() {
    clear();
    lines_.clear();
    QQuickItem* in = column();
    title_ = new Text(QStringLiteral("History"), type::text(30, QFont::Bold), colors::Ink, in);
    save_ = new Button(QStringLiteral("Back up"), Button::Kind::Plain, in);
    restore_ = new Button(QStringLiteral("Restore"), Button::Kind::Plain, in);
    notice_ = new Text(said_, type::text(14), colors::Ink3, in);
    connect(save_, &Pressable::clicked, this, &HistoryPage::backUp);
    connect(restore_, &Pressable::clicked, this, &HistoryPage::restore);
    const QString today = gymDay(QDateTime::currentDateTime());
    for (const GymDay& day : store_.history(DAYS)) {
        std::size_t sets = 0;
        for (const GymDay::Entry& entry : day.entries) sets += entry.sets.size();
        lines_.push_back({new Text(dayText(day.day, today), type::text(20, QFont::Bold), colors::Ink, in),
                          new Text(sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(sets), type::text(15),
                                   colors::Ink3, in),
                          26});
        for (const GymDay::Entry& entry : day.entries) {
            lines_.push_back({new Text(entry.name, type::text(16, QFont::DemiBold), colors::Ink, in), nullptr, 12});
            lines_.push_back({new Text(summary(entry.sets), type::text(15), colors::Ink2, in), nullptr, 1});
        }
    }
    if (lines_.empty())
        lines_.push_back({new Text(QStringLiteral("Sets you finish show up here."), type::text(16), colors::Ink3, in), nullptr, 20});
    relay();
}

double HistoryPage::lay(double width) {
    double y = 0;
    double x = width + 12;
    for (Button* button : {restore_, save_}) {
        x -= button->implicitWidth();
        button->setPosition(QPointF(x, (title_->implicitHeight() - touch::TARGET) / 2));
        button->setSize(QSizeF(button->implicitWidth(), touch::TARGET));
    }
    y += title_->implicitHeight();
    if (!said_.isEmpty()) {
        notice_->setPosition(QPointF(0, y + 6));
        notice_->setWidth(width);
        y += 6 + notice_->implicitHeight();
    }
    for (const Line& line : lines_) {
        y += line.before;
        const double right = line.right ? line.right->implicitWidth() + 12 : 0;
        line.left->setPosition(QPointF(0, y));
        line.left->setWidth(width - right);
        if (line.right) line.right->setPosition(QPointF(width - right + 12, y + line.left->implicitHeight() - line.right->implicitHeight() - 2));
        y += line.left->implicitHeight();
    }
    return y;
}

void HistoryPage::itemChange(ItemChange change, const ItemChangeData& data) {
    Page::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue) rebuild();
}

}  // namespace hermes::gym

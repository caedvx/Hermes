// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/summary_page.hpp"

#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QLocale>

#include <cmath>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double STAGE = 330;
}

SummaryPage::SummaryPage(const GymStore& store, const QString& day, const QString& title,
                         const std::vector<GymExercise>& exercises, const QString& from, QQuickItem* parent)
    : Page(parent) {
    QQuickItem* in = column();
    glow_ = new Picture(in);
    glow_->setImage(stageLight());
    figure_ = new Figure(in);
    title_ = new Text(title, type::text(29, QFont::Bold), colors::Ink, in);

    FigureColours colours{{}, {}, figureLook(store)};
    int sets = 0;
    double lifted = 0;
    double balance = 0;
    for (const GymExercise& each : exercises) {
        const GymSets now = store.sets(day, each.id);
        if (now.empty()) continue;
        sets += static_cast<int>(now.size());
        for (const auto& [number, set] : now) lifted += static_cast<double>(set.grams.value_or(0)) / 1000 * set.reps.value_or(0);
        for (const Muscle muscle : store.muscles(each.id)) {
            colours.sets[muscle] += static_cast<double>(now.size());
            colours.aimed.insert(muscle);
            balance += (seenFromBehind(muscle) ? 1 : -1) * static_cast<double>(now.size());
        }
        const QString gain = gainText(now, store.lastBefore(day, each.id));
        if (!gain.isEmpty() && !against_)
            against_ = new Text(QStringLiteral("Compared with last time"), type::text(15), colors::Ink3, in);
        auto* row = new Row(each.name, setsText(now), gain, in);
        row->setRightStrong();
        row->setRightLow();
        row->setAcceptedMouseButtons(Qt::NoButton);
        rows_.push_back(row);
    }
    if (!rows_.empty()) rows_.back()->setHairline(false);
    figure_->setColours(colours);
    figure_->showBack(balance > 0, false);

    const auto fact = [&](const QString& number, const QString& unit) {
        facts_.push_back({new Text(number, type::text(30, QFont::Bold), colors::Ink, in),
                          new Text(unit, type::text(15), colors::Ink3, in)});
    };
    const std::int64_t minutes = (store.endedMs(day) - store.startedMs(day)) / 60'000;
    if (store.startedMs(day) > 0 && minutes > 0 && minutes < 360) fact(QString::number(minutes), QStringLiteral("min"));
    fact(QString::number(sets), sets == 1 ? QStringLiteral("set") : QStringLiteral("sets"));
    if (lifted > 0) fact(QLocale(QLocale::English).toString(std::llround(lifted)), QStringLiteral("kg lifted"));

    if (!from.isEmpty()) {
        setBack(from);
        return;
    }
    done_ = new Button(QStringLiteral("Done"), Button::Kind::Primary, this);
    connect(done_, &Pressable::clicked, this, &Page::back);
    setFoot(76);
}

double SummaryPage::lay(double width) {
    glow_->setPosition(QPointF(-touch::GUTTER - width * 0.22, -12));
    glow_->setSize(QSizeF(width + 2 * touch::GUTTER, STAGE + 12));
    const double tall = STAGE - 16;
    figure_->setSize(QSizeF(FIGURE_WIDE * tall / FIGURE_HIGH, tall));
    figure_->setPosition(QPointF(width * 0.23 - figure_->width() / 2, 6));
    const double left = width * 0.5;
    title_->setFont(type::text(fitted(title_->text(), width - left, 29, 19), QFont::Bold));
    title_->setWidth(width - left);
    double y = 34;
    title_->setPosition(QPointF(left, y));
    y += title_->implicitHeight() + 14;
    for (const auto& [number, unit] : facts_) {
        number->setPosition(QPointF(left, y));
        unit->setPosition(QPointF(left, y + number->implicitHeight() - 5));
        y += number->implicitHeight() + unit->implicitHeight() + 6;
    }
    y = STAGE + 6;
    if (against_) {
        against_->setPosition(QPointF(0, y));
        y += against_->implicitHeight() + 4;
    }
    for (Row* row : rows_) {
        row->setPosition(QPointF(0, y));
        row->setSize(QSizeF(width, 66));
        y += 66;
    }
    return y;
}

void SummaryPage::placeFoot() {
    if (!done_) return;
    done_->setPosition(QPointF(touch::GUTTER, footTop() + 6));
    done_->setSize(QSizeF(columnWidth(), 58));
}

}  // namespace hermes::gym

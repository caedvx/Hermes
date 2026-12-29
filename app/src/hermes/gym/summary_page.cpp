// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/summary_page.hpp"

#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double STAGE = 330;
constexpr double TITLE = 29;
constexpr double SMALLEST = 19;
}  // namespace

SessionHead::SessionHead(const GymStore& store, const QString& day, const QString& title, const QString& under,
                         const std::vector<GymExercise>& exercises, QQuickItem* parent)
    : QQuickItem(parent),
      glow_(new Picture(this)),
      figure_(new Figure(this)),
      title_(title),
      under_(new Text(under, type::text(15), colors::Ink2, this)) {
    glow_->setImage(stageLight());
    FigureColours colours{{}, figureLook(store)};
    int sets = 0;
    double lifted = 0;
    double balance = 0;
    for (const GymExercise& each : exercises) {
        const GymSets counted = working(store.sets(day, each.id));
        const auto count = static_cast<double>(counted.size());
        sets += static_cast<int>(counted.size());
        for (const auto& [number, set] : counted) lifted += static_cast<double>(set.grams.value_or(0)) * set.reps.value_or(0);
        for (const Muscle muscle : store.muscles(each.id)) {
            colours.sets[muscle] += count;
            balance += (seenFromBehind(muscle) ? 1 : -1) * count;
        }
    }
    figure_->setColours(colours);
    figure_->showBack(balance > 0, false);

    const auto fact = [&](const QString& number, const QString& unit) {
        facts_.push_back({new Text(number, type::text(30, QFont::Bold), colors::Ink, this),
                          new Text(unit, type::text(15), colors::Ink3, this)});
    };
    const std::int64_t minutes = (store.endedMs(day) - store.startedMs(day)) / 60'000;
    if (store.startedMs(day) > 0 && minutes > 0 && minutes < 360) fact(QString::number(minutes), QStringLiteral("min"));
    fact(QString::number(sets), sets == 1 ? QStringLiteral("set") : QStringLiteral("sets"));
    if (lifted > 0) fact(wholeWeight(lifted), QStringLiteral("%1 lifted").arg(unitName()));
}

double SessionHead::lay(double width) {
    glow_->setPosition(QPointF(-touch::GUTTER - width * 0.22, -12));
    glow_->setSize(QSizeF(width + 2 * touch::GUTTER, STAGE + 12));
    const double tall = STAGE - 16;
    figure_->setSize(QSizeF(FIGURE_WIDE * tall / FIGURE_HIGH, tall));
    figure_->setPosition(QPointF(width * 0.23 - figure_->width() / 2, 6));
    const double left = width * 0.5;
    const double wide = width - left;
    delete titled_;
    const double size = fitted(title_, wide, TITLE, SMALLEST);
    const QFont font = type::text(size, QFont::Bold);
    if (QFontMetricsF(font).horizontalAdvance(title_) <= wide) {
        titled_ = new Text(title_, font, colors::Ink, this);
        titled_->setHeight(titled_->implicitHeight());
    } else {
        auto* lines = new Paragraph(title_, font, colors::Ink, this);
        lines->wrap(wide);
        titled_ = lines;
    }
    double y = 34;
    titled_->setPosition(QPointF(left, y));
    y += titled_->height();
    if (!under_->text().isEmpty()) {
        under_->setPosition(QPointF(left, y));
        under_->setWidth(wide);
        y += under_->implicitHeight();
    }
    y += 14;
    for (const auto& [number, unit] : facts_) {
        number->setPosition(QPointF(left, y));
        unit->setPosition(QPointF(left, y + number->implicitHeight() - 5));
        y += number->implicitHeight() + unit->implicitHeight() + 6;
    }
    setSize(QSizeF(width, std::max(STAGE, y)));
    return height();
}

SummaryPage::SummaryPage(const GymStore& store, const QString& day, const QString& title,
                         const std::vector<GymExercise>& exercises, const QString& from, QQuickItem* parent,
                         const std::pair<std::int64_t, QString>& best)
    : Page(parent) {
    QQuickItem* in = column();
    head_ = new SessionHead(store, day, title, QString(), exercises, in);
    for (const GymExercise& each : exercises) {
        const GymSets now = store.sets(day, each.id);
        if (now.empty()) continue;
        const bool beaten = each.id == best.first && !best.second.isEmpty();
        const QString gain = beaten ? best.second : gainText(now, store.lastBefore(day, each.id));
        if (!gain.isEmpty() && !beaten && !against_)
            against_ = new Text(QStringLiteral("Compared with last time"), type::text(15), colors::Ink3, in);
        auto* row = new Row(each.name, setsText(now), gain, in);
        row->setRightStrong();
        row->setRightLow();
        row->setAcceptedMouseButtons(Qt::NoButton);
        rows_.push_back(row);
    }
    if (!rows_.empty()) rows_.back()->setHairline(false);

    if (!from.isEmpty()) {
        setBack(from);
        return;
    }
    done_ = new Button(QStringLiteral("Done"), Button::Kind::Primary, this);
    connect(done_, &Pressable::clicked, this, &Page::back);
    setFoot(76);
}

void SummaryPage::setShareRow(QQuickItem* row, double high) {
    share_ = row;
    shareHigh_ = high;
    if (!share_) return;
    share_->setParentItem(column());
    if (!rows_.empty()) rows_.back()->setHairline(true);
    relay();
}

double SummaryPage::lay(double width) {
    double y = head_->lay(width) + 6;
    if (against_) {
        against_->setPosition(QPointF(0, y));
        y += against_->implicitHeight() + 4;
    }
    for (Row* row : rows_) {
        row->setPosition(QPointF(0, y));
        row->setSize(QSizeF(width, 66));
        y += 66;
    }
    if (share_) {
        share_->setPosition(QPointF(0, y));
        share_->setSize(QSizeF(width, shareHigh_));
        y += shareHigh_;
    }
    return y;
}

void SummaryPage::placeFoot() {
    if (!done_) return;
    done_->setPosition(QPointF(touch::GUTTER, footTop() + 6));
    done_->setSize(QSizeF(columnWidth(), 58));
}

}  // namespace hermes::gym

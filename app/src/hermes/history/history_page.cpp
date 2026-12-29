// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/history_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/summary_page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QDate>
#include <QLocale>
#include <QPointer>
#include <QThreadPool>

#include <algorithm>
#include <array>
#include <cmath>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr int DAYS = 200;
constexpr int WEEKS = 8;
constexpr double BARS = 84;
constexpr double ROW = 76;
constexpr double THUMB = 52;

QString setCount(int sets) { return sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(sets); }

/// Shows the thumb for these muscles in `row` as soon as it is painted; each kind is painted once.
void showThumb(Row* row, const FigureColours& colours) {
    using Key = std::pair<std::map<Muscle, double>, FigureLook>;
    static std::map<Key, QImage> painted;
    static std::map<Key, std::vector<QPointer<Row>>> waiting;
    const Key key(colours.sets, colours.look);
    if (const auto found = painted.find(key); found != painted.end()) return row->setPicture(found->second, THUMB);
    row->setPicture({}, THUMB);
    std::vector<QPointer<Row>>& rows = waiting[key];
    rows.push_back(row);
    if (rows.size() > 1) return;
    QThreadPool::globalInstance()->start([key, colours] {
        QImage image = figureThumb(colours, static_cast<int>(THUMB) * 3);
        QMetaObject::invokeMethod(qApp, [key, image = std::move(image)] {
            painted[key] = image;
            for (const QPointer<Row>& each : waiting[key])
                if (each) each->setPicture(image, THUMB);
            waiting.erase(key);
        }, Qt::QueuedConnection);
    });
}

}  // namespace

HistoryPage::HistoryPage(const GymStore& store, const HistoryEntries& others, QQuickItem* parent) : Page(parent) {
    QQuickItem* in = column();
    title_ = new Text(QStringLiteral("History"), type::text(29, QFont::Bold), colors::Ink, in);
    total_ = new Text(QStringLiteral("Sets per week"), type::text(15), colors::Ink2, in);
    const std::vector<GymDay> days = store.history(DAYS);
    total_->setVisible(!days.empty());
    if (days.empty() && others.empty()) {
        empty_ = new Text(QStringLiteral("Workouts and runs you finish show up here."), type::text(16), colors::Ink3, in);
        return;
    }
    const QString today = gymDay(QDateTime::currentDateTime());
    const QDate now = QDate::fromString(today, Qt::ISODate);
    const QDate monday = now.addDays(1 - now.dayOfWeek());
    std::array<int, WEEKS> weeks{};
    auto other = others.begin();
    const auto addOthers = [&](const QString& until) {
        for (; other != others.end() && other->day >= until; ++other) {
            auto* row = new Row(dayText(other->day, today), other->detail, other->right, in);
            row->setRightStrong();
            row->setRightDetail(other->rightDetail);
            row->setPicture(other->picture, THUMB);
            connect(row, &Pressable::clicked, this, [this, entry = *other] { emit openEntry(entry); });
            rows_.push_back(row);
        }
    };
    for (const GymDay& day : days) {
        addOthers(day.day);
        int sets = 0;
        double lifted = 0;
        FigureColours colours{{}, figureLook(store)};
        for (const GymDay::Entry& entry : day.entries) {
            sets += static_cast<int>(entry.sets.size());
            for (const GymSet& set : entry.sets) lifted += static_cast<double>(set.grams.value_or(0)) / 1000 * set.reps.value_or(0);
            for (const Muscle muscle : store.muscles(store.exercise(entry.name))) colours.sets[muscle] = 10;
        }
        const QDate date = QDate::fromString(day.day, Qt::ISODate);
        const auto ago = (date.addDays(1 - date.dayOfWeek()).daysTo(monday)) / 7;
        if (ago >= 0 && ago < WEEKS) weeks[static_cast<std::size_t>(WEEKS - 1 - ago)] += sets;
        const auto more = day.entries.size() - 1;
        auto* row = new Row(dayText(day.day, today),
                            more ? QStringLiteral("%1 +%2").arg(day.entries.front().name).arg(more) : day.entries.front().name,
                            setCount(sets), in);
        row->setRightStrong();
        if (lifted > 0) row->setRightDetail(QStringLiteral("%1 kg").arg(QLocale(QLocale::English).toString(std::llround(lifted))));
        showThumb(row, colours);
        connect(row, &Pressable::clicked, this, [this, day = day.day] { emit openDay(day); });
        rows_.push_back(row);
    }
    addOthers(QString());
    rows_.back()->setHairline(false);
    if (days.empty()) return;
    for (int i = 0; i < WEEKS; ++i) {
        const QDate start = monday.addDays(-7 * (WEEKS - 1 - i));
        const QString name = i == WEEKS - 1                     ? QStringLiteral("Now")
                             : i == 0 || start.day() <= 7 ? QLocale(QLocale::English).toString(start, QStringLiteral("d MMM"))
                                                          : QString::number(start.day());
        const int sets = weeks[static_cast<std::size_t>(i)];
        const bool current = i == WEEKS - 1;
        auto* bar = new RoundedRect(in);
        bar->setRadius(sets ? 5 : 1);
        bar->setColor(current && sets ? colors::Ink : QColor(0x3A, 0x41, 0x45));
        weeks_.push_back({bar, new Text(sets ? QString::number(sets) : QString(), type::text(13, QFont::DemiBold), current ? colors::Ink : colors::Ink2, in),
                          new Text(name, type::text(12), current ? colors::Ink : colors::Ink3, in), sets});
    }
}

double HistoryPage::lay(double width) {
    double y = title_->implicitHeight();
    total_->setPosition(QPointF(width - total_->implicitWidth(), y - total_->implicitHeight() - 5));
    if (empty_) {
        empty_->setPosition(QPointF(0, y + 16));
        return y + 40;
    }
    y += 16;
    if (weeks_.empty()) y -= 20 + BARS + 24 + 14;
    int most = 1;
    for (const Week& each : weeks_) most = std::max(most, each.sets);
    constexpr double GAP = 7;
    const double wide = (width - GAP * (WEEKS - 1)) / WEEKS;
    double x = 0;
    for (const Week& each : weeks_) {
        const double tall = each.sets ? std::max(10.0, BARS * each.sets / most) : 2;
        const double top = y + 20 + BARS - tall;
        each.bar->setPosition(QPointF(x, top));
        each.bar->setSize(QSizeF(wide, tall));
        each.count->setPosition(QPointF(x + (wide - each.count->implicitWidth()) / 2, top - 20));
        each.label->setPosition(QPointF(x + (wide - each.label->implicitWidth()) / 2, y + 20 + BARS + 6));
        x += wide + GAP;
    }
    y += 20 + BARS + 24 + 14;
    for (Row* row : rows_) {
        row->setPosition(QPointF(0, y));
        row->setSize(QSizeF(width, ROW));
        y += ROW;
    }
    return y;
}

HistoryScreen::HistoryScreen(const GymStore& store, std::function<HistoryEntries()> others, QQuickItem* parent)
    : QQuickItem(parent), store_(store), others_(std::move(others)), enter_(new Tween(1, [this](double at) {
          if (!page_) return;
          page_->setOpacity(at);
          page_->setX(from_ * (1 - at));
      }, this)) {
    rebuild();
}

void HistoryScreen::show(Page* page, bool day) {
    if (page_) {
        page_->disconnect(this);
        page_->setVisible(false);
        page_->deleteLater();
    }
    page_ = page;
    page_->setSize(size());
    from_ = day == inDay_ ? 0 : day ? 26 : -26;
    if (day != inDay_) enter_->jump(0);
    enter_->to(1, motion::QUICK + 60);
    inDay_ = day;
}

void HistoryScreen::rebuild() {
    auto* page = new HistoryPage(store_, others_ ? others_() : HistoryEntries(), this);
    connect(page, &HistoryPage::openDay, this, &HistoryScreen::showDay);
    connect(page, &HistoryPage::openEntry, this, &HistoryScreen::showEntry);
    show(page, false);
}

void HistoryScreen::showEntry(const HistoryEntry& entry) {
    Page* page = entry.open(this);
    connect(page, &Page::back, this, &HistoryScreen::rebuild);
    show(page, true);
}

void HistoryScreen::showDay(const QString& day) {
    std::vector<GymExercise> exercises;
    for (const GymDay& each : store_.history(DAYS)) {
        if (each.day != day) continue;
        for (const GymDay::Entry& entry : each.entries) exercises.push_back({store_.exercise(entry.name), entry.name});
    }
    auto* page = new SummaryPage(store_, day, dayText(day, gymDay(QDateTime::currentDateTime())), exercises,
                                 QStringLiteral("History"), this);
    connect(page, &Page::back, this, &HistoryScreen::rebuild);
    show(page, true);
}

void HistoryScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (page_) page_->setSize(next.size());
}

void HistoryScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue) rebuild();
}

}  // namespace hermes::gym

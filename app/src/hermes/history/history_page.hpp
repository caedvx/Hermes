// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/figure.hpp"
#include "hermes/gym/history_entry.hpp"
#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/history/records_page.hpp"
#include "hermes/history/sessions.hpp"

#include <QDateTime>

#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace hermes::ui {
class Button;
class RoundedRect;
class ScrollView;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

class Row;
class Segments;

/// The last weeks as bars, and every gym day and other entry by month, newest first. The bars stay put while the list
/// scrolls, and only the rows near the screen exist.
class HistoryPage : public Page {
    Q_OBJECT
public:
    /// `today` as gymDay() writes it.
    HistoryPage(const GymStore& store, const HistoryEntries& others, const QString& today, QQuickItem* parent);
    void setFilter(HistoryFilter filter);
    HistoryFilter filter() const { return filter_; }
    /// The week that many before this one, or none for the last seven days. The list goes to it.
    void selectWeek(std::optional<int> ago);
    std::optional<int> week() const { return week_; }
    /// What stands above the list, for tests.
    QStringList head() const;
    /// Rows that exist now.
    std::size_t made() const { return made_.size(); }

signals:
    void openDay(const QString& day);
    void openEntry(const hermes::gym::HistoryEntry& entry);
    void openRecords();
    /// The filter or the week was changed by a tap.
    void chose();

protected:
    double lay(double width) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    class Bar;
    /// A month's name, or the session at `session`.
    struct Line {
        double y = 0;
        double height = 0;
        std::optional<std::size_t> session;
        QString month;
    };
    void fill();
    void showWeek();
    void placeHead();
    void makeNear();
    QQuickItem* make(std::size_t line);
    Row* rowOf(const HistorySession& session) const;
    double highOf(std::size_t session) const;
    const std::vector<Muscle>& musclesOf(const QString& exercise);

    const GymStore& store_;
    HistoryEntries others_;
    std::vector<GymDay> days_;
    std::vector<HistorySession> sessions_;
    QString today_;
    HistoryFilter filter_ = HistoryFilter::All;
    std::optional<int> week_;
    std::array<HistoryTotal, HISTORY_WEEKS> totals_;
    std::map<QString, std::vector<Muscle>> muscles_;

    ui::ScrollView* view_;
    ui::Text* title_;
    ui::Button* records_;
    Segments* filters_;
    ui::Text* total_;
    ui::Text* span_;
    std::vector<Bar*> bars_;
    ui::RoundedRect* edge_;
    ui::Text* empty_;
    std::vector<Line> lines_;
    std::map<std::size_t, QQuickItem*> made_;
};

/// The history, its records, and what is opened from either.
class HistoryScreen : public QQuickItem {
    Q_OBJECT
public:
    /// `others` is asked for the entries that are no gym days, newest first, each time the list is built.
    explicit HistoryScreen(GymStore& store, std::function<HistoryEntries()> others = {}, QQuickItem* parent = nullptr);
    /// Asked for the best runs each time the records are built.
    void setCardioRecords(std::function<CardioRecords()> records) { cardio_ = std::move(records); }
    /// The time of day, for tests.
    void setClock(std::function<QDateTime()> now);
    Page* page() const { return levels_.empty() ? nullptr : levels_.back().page; }
    /// Back to the list, made anew where it was scrolled to.
    void rebuild();
    /// Makes what is open anew, for when something it shows has changed.
    void refresh();
    void showRecords();
    void showExercise(std::int64_t exercise);
    void showDay(const QString& day);
    void showEntry(const HistoryEntry& entry);
    bool canGoBack() const { return levels_.size() > 1; }
    void goBack();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    struct Level {
        Page* page;
        std::function<Page*()> make;
        /// Keeps its own page up to date.
        bool own = false;
        bool stale = false;
        bool changed = false;
    };
    QString today() const;
    Page* makeList();
    void push(std::function<Page*()> make, bool own);
    void watch(Page* page);
    void remake(Level& level);
    void retire(Level& level);
    void enter(double from);

    GymStore& store_;
    std::function<HistoryEntries()> others_;
    std::function<CardioRecords()> cardio_;
    std::function<QDateTime()> now_ = [] { return QDateTime::currentDateTime(); };
    std::vector<Level> levels_;
    HistoryFilter filter_ = HistoryFilter::All;
    std::optional<int> week_;
    ui::Tween* enter_;
    double from_ = 0;

private slots:
    void pageChanged();
};

}  // namespace hermes::gym

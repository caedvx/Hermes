// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"
#include "hermes/friends/tab_page.hpp"
#include "hermes/gym/figure.hpp"

#include <QDateTime>

namespace hermes::gym {
class Key;
class Row;
class Toggle;
}  // namespace hermes::gym

namespace hermes::friends {

/// Sessions to do together, and workouts to copy.
class PlansPage : public TabPage {
    Q_OBJECT
public:
    PlansPage(const std::vector<Plan>& plans, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent);
    void show(const std::vector<Plan>& plans, std::int64_t nowMs);

signals:
    void newPlan();
    void open(qint64 plan);
    void joined(qint64 plan, bool on);

private:
    gym::FigureLook look_;
    std::vector<Plan> plans_;
    std::int64_t nowMs_ = 0;
    bool laid_ = false;
};

/// One plan: what it holds, when, and who is going.
class PlanPage : public StackPage {
    Q_OBJECT
public:
    PlanPage(const Plan& plan, std::int64_t nowMs, QQuickItem* parent);
    void show(const Plan& plan, std::int64_t nowMs);

signals:
    void joined(bool on);
    void copied();
    void removed();

private:
    Plan plan_;
    std::int64_t nowMs_ = 0;
    bool laid_ = false;
};

/// Makes a plan from a workout or a distance.
class PlanForm : public StackPage {
    Q_OBJECT
public:
    struct Workout {
        QString name;
        std::vector<PlannedExercise> exercises;
    };
    PlanForm(const std::vector<Workout>& workouts, const QDateTime& now, QQuickItem* parent);
    ui::TextField* field() const { return title_; }
    void setBusy(bool busy);

signals:
    void made(const hermes::Plan& plan);

private:
    void rebuild();
    void step(int quarters);
    void farther(int by);
    void changed();
    QString name() const;
    QDateTime at() const;
    bool timed() const { return cardio_ || dated_; }

    std::vector<Workout> workouts_;
    QDateTime now_;
    bool cardio_ = false;
    bool dated_ = true;
    bool busy_ = false;
    std::size_t workout_ = 0;
    int kilometres_ = 5;
    /// Quarters of an hour since midnight.
    int quarter_ = 72;
    ui::TextField* title_;
    gym::Segments* kind_;
    gym::Segments* sport_;
    gym::Segments* day_;
    gym::Toggle* dateSwitch_;
    QQuickItem* distance_;
    QQuickItem* time_;
    ui::Text* distanceText_;
    ui::Text* timeText_;
    ui::Text* hint_;
    ui::Button* make_;
};

}  // namespace hermes::friends

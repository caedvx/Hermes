// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

#include <set>

namespace hermes::ui {
class Picture;
class RoundedRect;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

class Figure;
class Key;
class Row;
class Segments;

/// The workout whose turn it is: the one under way today, else the one longest ago.
std::int64_t nextWorkout(const GymStore& store, const QString& day);

/// The muscles of the workout's exercises that have sets left today.
std::set<Muscle> targets(const GymStore& store, const QString& day, std::int64_t workout);

/// The start: the figure with the last seven days' sets, and the workout to do.
class HomePage : public Page {
    Q_OBJECT
public:
    /// `chosen` 0 leaves the choice to nextWorkout().
    HomePage(GymStore& store, const QString& day, std::int64_t chosen, QQuickItem* parent);

signals:
    void chose(qint64 workout);
    void openWorkout(qint64 workout);
    void openExercise(qint64 workout, qint64 exercise);
    void addExercises(qint64 workout);
    void openSummary(qint64 workout);
    void newWorkout();
    void openSettings();
    void ask();

protected:
    double lay(double width) override;

private:
    struct Callout {
        Muscle muscle;
        QPointF at;
        bool left;
        int row;
        ui::Text* count;
        ui::Text* name;
        ui::RoundedRect* line;
        ui::RoundedRect* dot;
    };
    void choose(int index);
    void rebuildCallouts();
    void start();
    /// The exercises by name, as many as fit in one line.
    QString planText(double width) const;
    double planHeight(double width);

    GymStore& store_;
    QString day_;
    std::vector<GymWorkout> workouts_;
    std::vector<GymExercise> exercises_;
    std::map<Muscle, double> week_;
    /// What the chosen workout trains; their numbers stand out.
    std::set<Muscle> aimed_;
    int index_ = -1;
    /// The exercise under way, once the session began.
    QString under_;

    ui::Picture* glow_;
    ui::Text* title_;
    ui::Text* detail_;
    /// What the colours stand for, from no sets to plenty.
    std::vector<ui::RoundedRect*> scale_;
    ui::Text* least_;
    ui::Text* most_;
    ui::RoundedRect* target_;
    ui::Text* targetName_;
    Key* settings_;
    Figure* figure_;
    QQuickItem* labels_;
    ui::Tween* fade_;
    std::vector<Callout> callouts_;
    Segments* names_;
    Key* new_;
    Row* plan_ = nullptr;
    ui::Button* start_;
    ui::Button* ask_;
    /// The two buttons stay put while the rest scrolls.
    bool fixed_ = false;
};

}  // namespace hermes::gym

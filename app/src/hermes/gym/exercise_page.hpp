// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

namespace hermes {
class RestTimer;
}

namespace hermes::ui {
class Pressable;
class RoundedRect;
class TextField;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

class Key;
class Row;

/// One exercise during a session: the set being done, filled in with last time's numbers, above all its sets.
class ExercisePage : public Page {
    Q_OBJECT
public:
    ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout, std::int64_t exercise,
                 QQuickItem* parent);

    /// The set the numbers are for; 0 once all are done.
    int current() const { return current_; }
    GymSet entry() const { return entry_; }
    ui::TextField* weightField() const { return weight_.field; }
    ui::TextField* repsField() const { return reps_.field; }
    void select(int number);
    void finishSet();
    void addSet();
    /// The last set, when it has no numbers.
    void removeSet();
    /// Takes back the numbers of the selected set.
    void clearSet();
    void change(std::int64_t grams, int reps);

signals:
    void openExercise(qint64 exercise);
    void workoutDone();

protected:
    double lay(double width) override;

private:
    struct Entry {
        ui::RoundedRect* panel;
        ui::TextField* field;
        ui::Text* unit;
        ui::RoundedRect* across;
        ui::RoundedRect* between;
        Key* less;
        Key* more;
    };
    struct Line {
        ui::Pressable* tap;
        ui::Text* number;
        ui::Text* last;
        ui::Text* today;
        ui::Text* change;
    };
    Entry makeEntry(const QString& unit);
    void placeEntry(const Entry& entry, double x, double y, double width);
    void rebuildLines();
    void refresh();
    void showEntry();
    void readFields();
    void advance();

    GymStore& store_;
    RestTimer& rest_;
    QString day_;
    GymWorkout workout_;
    GymExercise exercise_;
    std::vector<GymExercise> all_;
    GymSets now_;
    GymSets before_;
    GymSet entry_;
    int current_ = 0;
    int count_ = 0;

    ui::Text* title_;
    ui::Text* place_;
    Key* left_;
    Key* right_;
    Entry weight_;
    Entry reps_;
    ui::Text* platesLabel_;
    ui::Text* plates_;
    ui::Button* finish_;
    std::vector<ui::Text*> heads_;
    ui::RoundedRect* highlight_;
    ui::Tween* slide_;
    std::vector<Line> lines_;
    ui::Text* aheadLabel_;
    ui::Text* ahead_;
    ui::Button* less_;
    ui::Button* more_;
    Row* next_ = nullptr;
    double linesTop_ = 0;
};

}  // namespace hermes::gym

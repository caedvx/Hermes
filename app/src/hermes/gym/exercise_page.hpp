// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

class QTimer;

namespace hermes {
class RestTimer;
}

namespace hermes::ui {
class RoundedRect;
class Pressable;
class TextField;
}  // namespace hermes::ui

namespace hermes::gym {

class Glyph;
class Pip;
class Row;
class Ruler;

/// One exercise during a session: the set being done as one weight and one number of reps, filled in with last time's.
/// While a rest runs the page is the rest, a level that sinks until it is over.
class ExercisePage : public Page {
    Q_OBJECT
public:
    ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout, std::int64_t exercise,
                 QQuickItem* parent);

    /// The set the numbers are for.
    int current() const { return current_; }
    GymSet entry() const { return entry_; }
    ui::TextField* weightField() const { return weight_.field; }
    ui::TextField* repsField() const { return reps_.field; }
    Ruler* weightRuler() const { return weight_.ruler; }
    Ruler* repsRuler() const { return reps_.ruler; }
    /// The rest fills the page.
    bool resting() const;
    /// By hand; a set picked during a rest shows its numbers while the rest goes on.
    void select(int number);
    void finishSet();
    void addSet();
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
        ui::TextField* field;
        ui::Text* unit;
        Ruler* ruler;
    };
    Entry makeEntry(const QString& unit, Ruler* ruler);
    double placeEntry(const Entry& entry, double y, double size, double width);
    bool typing() const;
    /// The first set without numbers; 0 when all have them.
    int open() const;
    /// The next exercise with sets left, this one last; 0 when there is none.
    std::int64_t nextExercise() const;
    void load(int number);
    void rebuildPips();
    void refresh();
    void refreshRest();
    void sinkWhileSeen();
    void showEntry(bool animated);
    void readFields();
    QString nameOf(std::int64_t exercise) const;

    GymStore& store_;
    RestTimer& rest_;
    QString day_;
    GymWorkout workout_;
    GymExercise exercise_;
    std::vector<GymExercise> all_;
    GymSets now_;
    GymSets before_;
    GymSet entry_;
    bool bodyweight_ = false;
    int current_ = 0;
    int count_ = 0;
    bool peeking_ = false;

    std::vector<Pip*> pips_;
    ui::Pressable* add_;
    Glyph* plus_;
    ui::Text* plates_;
    Entry weight_;
    Entry reps_;
    ui::Button* finish_;
    ui::Button* clear_;
    Row* next_ = nullptr;

    ui::RoundedRect* level_;
    QTimer* sink_;
    ui::Text* left_;
    ui::Text* then_;
    ui::Text* last_;
    ui::Button* less_;
    ui::Button* more_;
    ui::Button* skip_;
};

}  // namespace hermes::gym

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
class KindName;
class Pip;
class Row;
class Ruler;
class Segments;

/// One exercise during a session: the set being done as one weight and one number of reps, filled in with last time's.
/// Without a weight the reps come first, and a hold is one stopwatch.
/// While a rest runs the page is the rest, a level that sinks until it is over.
class ExercisePage : public Page {
    Q_OBJECT
public:
    ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout, std::int64_t exercise,
                 QQuickItem* parent);

    std::int64_t exercise() const { return exercise_.id; }
    /// The set the numbers are for.
    int current() const { return current_; }
    GymSet entry() const { return entry_; }
    ui::TextField* weightField() const { return weight_.field; }
    /// The seconds for a hold.
    ui::TextField* repsField() const { return reps_.field; }
    Ruler* weightRuler() const { return weight_.ruler; }
    Ruler* repsRuler() const { return reps_.ruler; }
    /// The rest fills the page.
    bool resting() const;
    /// By hand; a set picked during a rest shows its numbers while the rest goes on.
    void select(int number);
    /// The main button: starts or stops a hold, else finishes the set.
    void act();
    void finishSet();
    void addSet();
    /// Takes back the numbers of the selected set.
    void clearSet();
    void change(std::int64_t grams, int reps);
    /// Makes the current set a warm-up or a drop set, or a set again.
    void setKind(SetKind kind);
    /// The stopwatch of a hold runs.
    bool holding() const { return sinceMs_ > 0; }
    /// What the last set beat, while its rest runs.
    QString news() const { return news_; }
    void setNews(const QString& news);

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
    /// The entries shown, the big one first.
    std::vector<const Entry*> entries() const;
    double placeEntry(const Entry& entry, double y, double size, double width);
    bool typing() const;
    /// The first set without numbers; 0 when all have them.
    int open() const;
    /// What each set of the row is, or will be if today goes like last time. Warm-ups come on top of the planned sets.
    std::vector<SetKind> kinds() const;
    int numberOf(int row) const;
    /// Last time's set that `row` answers to: the first warm-up to the first warm-up, the second set to the second set.
    std::optional<GymSet> like(int row) const;

    /// Leaves the time held in the field, or none.
    void stopHold(bool keep);
    void showHold();
    void showKinds(bool shown);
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
    ExerciseKind kind_ = ExerciseKind::Weighted;
    std::vector<SetKind> kinds_;
    /// The extra weight of a bodyweight exercise is shown.
    bool weighted_ = true;
    std::int64_t sinceMs_ = 0;
    QTimer* watch_;
    QString news_;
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
    ui::Button* load_;
    KindName* name_;
    Segments* choice_ = nullptr;
    ui::Text* best_;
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

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/exercise_library.hpp"

#include <QDateTime>
#include <QString>

#include <cstdint>
#include <map>
#include <set>
#include <optional>
#include <vector>

namespace hermes {

struct GymExercise {
    std::int64_t id;
    QString name;
    /// Rows offered in a session.
    int sets = 4;
    bool operator==(const GymExercise&) const = default;
};

/// A named list of exercises. One exercise can be in several and keeps one history.
struct GymWorkout {
    std::int64_t id;
    QString name;
    bool operator==(const GymWorkout&) const = default;
};

/// Warm-ups count towards no total, muscle or record.
enum class SetKind { Normal, WarmUp, Drop };

struct GymSet {
    std::optional<std::int64_t> grams;
    std::optional<int> reps;
    /// For timed exercises, in place of reps.
    std::optional<int> seconds = {};
    SetKind kind = SetKind::Normal;
    bool operator==(const GymSet&) const = default;
};

/// An exercise by name, as a workout is written down before it is stored.
struct PlannedExercise {
    QString name;
    int sets = 4;
    bool operator==(const PlannedExercise&) const = default;
};

struct GymDay {
    QString day;
    struct Entry {
        QString name;
        std::vector<GymSet> sets;
        bool operator==(const Entry&) const = default;
    };
    std::vector<Entry> entries;
    bool operator==(const GymDay&) const = default;
};

/// The best of one exercise, warm-ups left out; nothing where no set qualifies. Where weight is help, only mostReps.
struct GymBest {
    struct One {
        QString day;
        GymSet set;
        bool operator==(const One&) const = default;
    };
    std::optional<One> heaviest;
    /// By the estimated one-rep max, and that estimate.
    std::optional<One> strongest;
    std::int64_t oneRepMax = 0;
    std::optional<One> mostReps;
    std::optional<One> longest;
    bool operator==(const GymBest&) const = default;
};

/// By set number, from 1.
using GymSets = std::map<int, GymSet>;

/// The day a session belongs to, as "2026-12-28". A day lasts until four in the morning.
QString gymDay(const QDateTime& now);

/// Nothing for a warm-up, nor for a machine whose weight helps.
std::int64_t liftedGrams(const QString& exercise, const GymSet& set);

/// The workouts and every set done. Every change is its own commit.
/// Throws std::runtime_error when the database refuses.
class GymStore {
public:
    explicit GymStore(const QString& path);
    ~GymStore();
    GymStore(const GymStore&) = delete;
    GymStore& operator=(const GymStore&) = delete;

    std::vector<GymWorkout> workouts() const;
    std::vector<GymWorkout> removedWorkouts() const;
    std::int64_t addWorkout(const QString& name);
    void renameWorkout(std::int64_t workout, const QString& name);
    /// Out of the list, with its exercises still in it for when it comes back.
    void removeWorkout(std::int64_t workout);
    void restoreWorkout(std::int64_t workout);

    std::vector<GymExercise> exercises(std::int64_t workout) const;
    /// At the end of the workout; one of that name keeps its history. Nothing changes when it is there already.
    std::int64_t addExercise(std::int64_t workout, const QString& name);
    /// Its sets stay in the history.
    void remove(std::int64_t workout, std::int64_t exercise);
    /// Up the workout for a negative `by`; stops at the ends.
    void move(std::int64_t workout, std::int64_t exercise, int by);
    /// Replaces a workout's name and exercises in one go, or makes a new one for workout 0. Returns the workout, or 0
    /// when it is not in the list.
    std::int64_t setWorkout(std::int64_t workout, const QString& name, const std::vector<PlannedExercise>& exercises);
    void setSets(std::int64_t workout, std::int64_t exercise, int count);
    /// Exercises the library does not know.
    std::vector<QString> ownExercises() const;
    /// For an exercise the library does not know.
    void setMuscles(std::int64_t exercise, const std::vector<Muscle>& main);
    /// The muscles an exercise trains most, the user's own exercises too.
    std::vector<Muscle> muscles(std::int64_t exercise) const;
    /// The sets done stay with the exercise.
    void rename(std::int64_t exercise, const QString& name);
    QString name(std::int64_t exercise) const;
    /// 0 when there is none of that name.
    std::int64_t exercise(const QString& name) const;

    /// A set with no weight, reps or time is removed. The time is kept from when it was first stored.
    void save(const QString& day, std::int64_t exercise, int number, const GymSet& set, std::int64_t timeMs = 0);
    /// When the day's first set was stored; 0 when unknown.
    std::int64_t startedMs(const QString& day) const;
    /// When its last one was; 0 when unknown.
    std::int64_t endedMs(const QString& day) const;
    /// Between the two; 0 when unknown or so long that they were no single session.
    std::int64_t activeMs(const QString& day) const;
    /// The last day any exercise of the workout was done; empty when never.
    QString lastDay(std::int64_t workout) const;
    /// Sets each muscle worked from that day on. Assisting counts half.
    std::map<Muscle, double> muscleSets(const QString& fromDay) const;
    GymSets sets(const QString& day, std::int64_t exercise) const;
    /// The latest day before `day` with that exercise.
    GymSets lastBefore(const QString& day, std::int64_t exercise) const;
    /// The latest days with sets, newest first.
    std::vector<GymDay> history(int days) const;

    ExerciseKind kind(std::int64_t exercise) const;
    /// For an exercise the library does not know.
    void setKind(std::int64_t exercise, ExerciseKind kind);
    GymBest best(std::int64_t exercise) const;
    /// Every exercise with sets, the one done last first.
    std::vector<GymExercise> trained() const;

    /// The user's own words for a day; both may be empty.
    QString title(const QString& day) const;
    QString note(const QString& day) const;
    void setDetails(const QString& day, const QString& title, const QString& note);
    /// The same on every device, for sharing: a UUIDv7 made when first asked for.
    QString uid(const QString& day);
    /// A day deleted or emptied here, not merely unknown.
    bool removed(const QString& uid) const;
    /// The day with this uid that has sets; empty when there is none.
    QString dayOf(const QString& uid) const;
    /// Takes the day's sets and words out of every list; restoreDay() brings them back. What was saved for the day
    /// in between stays, too.
    void removeDay(const QString& day);
    void restoreDay(const QString& day);

    std::int64_t setting(const char* key, std::int64_t otherwise) const;
    void set(const char* key, std::int64_t value);

    /// Grows with every change made through this store.
    std::int64_t changes() const;
    /// Writes the whole log to one file, replacing it.
    void copyTo(const QString& path) const;
    /// Replaces workouts and sets with those in a file from copyTo(), and takes over its settings; ones it lacks
    /// stay, and so does a larger cut around shared routes. A file that is no gym log changes nothing and throws. An
    /// older log is brought up to date in place.
    void replaceFrom(const QString& path);

private:
    /// The exercise of that name, made when there is none.
    std::int64_t exerciseNamed(const QString& name);
    void migrate();
    void order(std::int64_t workout, const std::vector<GymExercise>& exercises);

    QString connection_;
};

/// The workouts these exercises came from: the one with most of them, then any other of which half was done. Lower-case names in, "Push, Core" out.
QString workoutNames(const GymStore& gym, std::set<QString> done);

}  // namespace hermes

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QString>

#include <cstdint>
#include <map>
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

/// A named list of exercises. Each exercise belongs to one.
struct GymWorkout {
    std::int64_t id;
    QString name;
    bool operator==(const GymWorkout&) const = default;
};

struct GymSet {
    std::optional<std::int64_t> grams;
    std::optional<int> reps;
    bool operator==(const GymSet&) const = default;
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

/// By set number, from 1.
using GymSets = std::map<int, GymSet>;

/// The day a session belongs to, as "2026-12-28". A day lasts until four in the morning.
QString gymDay(const QDateTime& now);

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
    /// Taken out of the workout; their sets are still in the history.
    std::vector<GymExercise> removed(std::int64_t workout) const;
    std::int64_t addExercise(std::int64_t workout, const QString& name);
    void remove(std::int64_t exercise);
    /// Back into its workout, at its end.
    void restore(std::int64_t exercise);
    /// Up the workout for a negative `by`; stops at the ends.
    void move(std::int64_t exercise, int by);
    void setSets(std::int64_t exercise, int count);
    /// The sets done stay with the exercise.
    void rename(std::int64_t exercise, const QString& name);
    QString name(std::int64_t exercise) const;

    /// A set with neither number is removed.
    void save(const QString& day, std::int64_t exercise, int number, const GymSet& set);
    GymSets sets(const QString& day, std::int64_t exercise) const;
    /// The latest day before `day` with that exercise.
    GymSets lastBefore(const QString& day, std::int64_t exercise) const;
    /// The latest days with sets, newest first.
    std::vector<GymDay> history(int days) const;

    std::int64_t setting(const char* key, std::int64_t otherwise) const;
    void set(const char* key, std::int64_t value);

    /// Grows with every change made through this store.
    std::int64_t changes() const;
    /// Writes the whole log to one file, replacing it.
    void copyTo(const QString& path) const;
    /// Replaces workouts and sets with those in a file from copyTo(). A file that is no gym log changes nothing and
    /// throws. An older log is brought up to date in place.
    void replaceFrom(const QString& path);

private:
    void migrate();
    void order(const std::vector<GymExercise>& exercises);

    QString connection_;
};

}  // namespace hermes

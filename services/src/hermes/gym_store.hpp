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
    bool operator==(const GymExercise&) const = default;
};

struct GymSet {
    std::optional<std::int64_t> grams;
    std::optional<int> reps;
    bool operator==(const GymSet&) const = default;
};

/// By set number, from 1.
using GymSets = std::map<int, GymSet>;

/// The day a session belongs to, as "2026-12-28". A day lasts until four in the morning.
QString gymDay(const QDateTime& now);

/// The routine and every set done. Every change is its own commit.
/// Throws std::runtime_error when the database refuses.
class GymStore {
public:
    explicit GymStore(const QString& path);
    ~GymStore();
    GymStore(const GymStore&) = delete;
    GymStore& operator=(const GymStore&) = delete;

    std::vector<GymExercise> exercises() const;
    std::int64_t addExercise(const QString& name);
    /// The sets done stay with the exercise.
    void rename(std::int64_t exercise, const QString& name);
    QString name(std::int64_t exercise) const;

    /// A set with neither number is removed.
    void save(const QString& day, std::int64_t exercise, int number, const GymSet& set);
    GymSets sets(const QString& day, std::int64_t exercise) const;
    /// The latest day before `day` with that exercise.
    GymSets lastBefore(const QString& day, std::int64_t exercise) const;

private:
    QString connection_;
};

}  // namespace hermes

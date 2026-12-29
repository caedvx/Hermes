// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/account.hpp"
#include "hermes/gym_store.hpp"

#include <QObject>

#include <map>
#include <optional>
#include <set>
#include <utility>

namespace hermes {

/// A workout the coach suggests. Nothing is stored until applyPlan().
struct WorkoutPlan {
    /// The workout it changes; 0 for a new one.
    std::int64_t workout = 0;
    QString name;
    std::vector<PlannedExercise> exercises;
    bool operator==(const WorkoutPlan&) const = default;
};

struct CoachTurn {
    bool mine;
    QString text;
    std::vector<WorkoutPlan> plans;
};

/// What accepting a suggestion did.
struct AcceptedPlan {
    std::int64_t workout = 0;
    bool added = false;
    /// The workout as it was before; empty for a new one.
    QString name;
    std::vector<GymExercise> before;
};

/// Questions about training, answered through the Hermes server for premium accounts. It only ever suggests.
class Coach : public QObject {
    Q_OBJECT
public:
    Coach(GymStore& store, Account& account);

    /// Whether the gym log may go to the AI's maker with a question; nothing is sent before the user said so.
    bool allowed() const;
    void setAllowed(bool on);
    void ask(const QString& question, const QString& day);
    /// Sends the answer at `turn` to who runs the server, to look at.
    void report(std::size_t turn);
    bool reported(std::size_t turn) const { return reported_.contains(turn); }
    bool waiting() const { return waiting_; }
    const std::vector<CoachTurn>& turns() const { return turns_; }
    /// Why the last question got no answer; empty when it did.
    const QString& problem() const { return problem_; }
    /// The question that got no answer, to ask again.
    const QString& unanswered() const { return unanswered_; }
    /// Stores a suggestion; returns its workout, or 0 when the workout it was for is gone.
    std::int64_t apply(const WorkoutPlan& plan);

    /// Stores suggestion `plan` of `turn`, as a new workout when the one it was for is gone. Returns the workout.
    std::int64_t accept(std::size_t turn, std::size_t plan);
    /// Nothing while it was not accepted, or was taken back.
    std::optional<AcceptedPlan> accepted(std::size_t turn, std::size_t plan) const;
    /// The workout is still as the suggestion left it.
    bool canUndo(std::size_t turn, std::size_t plan) const;
    void undo(std::size_t turn, std::size_t plan);

    /// Everything sent along with a question, as the model reads it.
    static QString context(const GymStore& store, const QString& day);

signals:
    void changed();

private:
    struct Change {
        AcceptedPlan plan;
        QString name;
        std::vector<GymExercise> after;
        int order;
    };
    void read(const QJsonObject& body);

    GymStore& store_;
    Account& account_;
    bool waiting_ = false;
    /// Whose talk it is; another account never sees it.
    QString whose_;
    std::vector<CoachTurn> turns_;
    /// By turn and suggestion.
    std::map<std::pair<std::size_t, std::size_t>, Change> changes_;
    int order_ = 0;
    std::set<std::size_t> reported_;
    QString problem_;
    QString unanswered_;
};

}  // namespace hermes

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

#include <functional>
#include <utility>
#include <vector>

class QTimer;

namespace hermes::gym {

/// Makes the line that shares a day, ShareRow::high() high. May return nothing.
using ShareRowFactory = std::function<QQuickItem*(const QString& day, QQuickItem* parent)>;

/// A gym day from the history: its muscles, totals and every set, all of it open to correction.
/// Deleting the day offers to take that back and emits back().
class DayPage : public Page {
    Q_OBJECT
public:
    /// `from` names the page before it.
    DayPage(GymStore& store, const QString& day, const QString& from, QQuickItem* parent);
    /// For every page made after it; no line without one.
    static void setShareRow(ShareRowFactory make);
    /// Runs when a deleted day was brought back, which is after this page is gone.
    void setRestored(std::function<void()> then) { restored_ = std::move(then); }

signals:
    /// Something of the day was stored: a set, the title, the note, or the day was deleted. Typing waits for a pause.
    void changed();

protected:
    double lay(double width) override;

private:
    /// Puts something at `y` for this width and returns where it ends.
    using Place = std::function<double(double y, double width)>;
    struct Done {
        std::int64_t id;
        QString name;
        ExerciseKind kind;
    };
    void rebuild();
    void view();
    void edit();
    void editExercise(const Done& exercise);
    void editSet(const Done& exercise, int number, const GymSet& set, const QString& name);
    void addSet(const Done& exercise);
    void removeSet(const Done& exercise, int number);
    void removeAll();
    bool empty() const;
    /// A change is told now, or once the typing pauses.
    void tell(bool typing);
    void flush();

    GymStore& store_;
    QString day_;
    std::function<void()> restored_;
    std::vector<Done> exercises_;
    QString title_;
    QString note_;
    std::vector<Place> places_;
    bool editing_ = false;
    /// The set whose kind is being picked.
    std::pair<std::int64_t, int> choosing_{};
    QTimer* pause_;
};

}  // namespace hermes::gym

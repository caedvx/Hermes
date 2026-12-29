// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

namespace hermes::ui {
class Tween;
}

namespace hermes::gym {

class Handle;
class Row;

/// A workout's exercises with how far today's session is; a handle on each moves it.
class WorkoutPage : public Page {
    Q_OBJECT
public:
    WorkoutPage(GymStore& store, const QString& day, const GymWorkout& workout, bool premium, QQuickItem* parent);
    /// Names the page before it, when that is not the start.
    void setFrom(const QString& name) { setBack(name); }
    /// The exercise at `index` follows a finger by that many pixels, then drops.
    void drag(std::size_t index, double pixels);
    void drop();

signals:
    void openExercise(qint64 exercise);
    void addExercises();
    void ask();
    void finished();

protected:
    double lay(double width) override;
    void placeFoot() override;

private:
    struct Line {
        std::int64_t exercise;
        Row* row;
        Handle* handle;
        ui::Tween* slide;
    };
    void settle(bool animated);

    GymStore& store_;
    GymWorkout workout_;
    std::vector<Line> lines_;
    /// The one being dragged and where it came from; -1 for none.
    std::ptrdiff_t held_ = -1;
    std::ptrdiff_t from_ = -1;
    ui::Text* title_;
    ui::Text* detail_;
    Row* add_;
    Row* ask_;
    ui::Button* finish_ = nullptr;
    ui::Button* start_;
    double row_ = 0;
    double top_ = 0;
};

}  // namespace hermes::gym

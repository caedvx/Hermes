// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

#include <QQuickItem>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace hermes {
class RestTimer;
}

namespace hermes::ui {
class Button;
class RoundedRect;
class ScrollView;
class Text;
class TextField;
}  // namespace hermes::ui

namespace hermes::proof {

/// "80 × 8", or the one number there is.
QString setText(const GymSet& set);

/// The scroll offset that puts a field (its edges as they are now, in the view) 12 px clear of the keyboard and of
/// the view's top. Unchanged when it is clear already.
double offsetToClear(double offset, double fieldTop, double fieldBottom, std::optional<double> keyboardTop);

/// "82,5" and "82.5" alike; nothing for text that is no weight from 0 to 9999 kg.
std::optional<std::int64_t> parseGrams(const QString& text);

/// One workout, set by set, under a rest timer. Every number is stored as it is typed, beside what was done last time.
class SetsScreen : public QQuickItem {
    Q_OBJECT
public:
    SetsScreen(GymStore& store, RestTimer& rest, const QString& day, QQuickItem* parent = nullptr);
    /// Shows that day's numbers. Nothing happens when it is the day already shown.
    void setDay(const QString& day);
    void addExercise();
    enum class View { Sets, Edit, Pick };
    /// The sets, the workout as a list to build and reorder, or the workouts to choose from.
    void setView(View view);
    /// Shows that workout's sets, now and at the next start.
    void choose(std::int64_t workout);
    void addWorkout();
    ui::TextField* workoutField() const { return workoutName_; }
    /// Reads workouts and numbers again after the store changed elsewhere.
    void rebuild();
    int exerciseCount() const { return static_cast<int>(names_.size()); }
    int setCount() const { return static_cast<int>(sets_.size()); }
    ui::Button* button(const QString& name) const;
    ui::TextField* nameField(int exercise) const { return names_[static_cast<std::size_t>(exercise)]; }
    ui::TextField* weightField(int set) const { return sets_[static_cast<std::size_t>(set)].weight; }
    ui::TextField* repsField(int set) const { return sets_[static_cast<std::size_t>(set)].reps; }
    QString lastText(int set) const;
    /// In this item's coordinates.
    void setKeyboardTop(std::optional<double> top);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    struct Set {
        std::int64_t exercise;
        int number;
        ui::Text* last;
        ui::TextField* weight;
        ui::TextField* reps;
        GymSet done;
    };
    void append(const GymExercise& exercise);
    void appendEditing(const GymExercise& exercise);
    ui::Button* addButton(const QString& name, const QString& label, double y);
    void appendWorkout();
    void appendChoices();
    ui::TextField* addName(const QString& text, std::function<void(const QString&)> keep);
    void showRest();
    void addSet(std::int64_t exercise, int number);
    void load();
    void show(const Set& set);
    void wire(ui::TextField* field);
    void track(ui::TextField* field);
    void step(int by);
    void reveal(ui::TextField* field);
    void place();

    GymStore& store_;
    RestTimer& rest_;
    QString day_;
    double end_ = 0;
    View shown_ = View::Sets;
    std::int64_t workout_ = 0;
    ui::TextField* workoutName_ = nullptr;
    bool repsTyped_ = false;
    QQuickItem* top_;
    ui::Text* left_;
    ui::Button* less_;
    ui::Button* more_;
    ui::Button* go_;
    ui::Button* edit_;
    ui::ScrollView* view_;
    QQuickItem* bar_;
    ui::RoundedRect* barGround_;
    ui::Button* previous_;
    ui::Button* next_;
    ui::Button* done_;
    std::vector<ui::TextField*> names_;
    /// Buttons that share a row, each row across the full width.
    std::vector<std::vector<ui::Button*>> rows_;
    std::vector<Set> sets_;
    std::vector<ui::TextField*> order_;
    ui::TextField* current_ = nullptr;
    std::optional<double> keyboardTop_;
};

}  // namespace hermes::proof

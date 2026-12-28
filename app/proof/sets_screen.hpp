// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

#include <QQuickItem>

#include <cstdint>
#include <optional>
#include <vector>

namespace hermes::ui {
class Button;
class RoundedRect;
class ScrollView;
class Text;
class TextField;
}  // namespace hermes::ui

namespace hermes::proof {

/// The scroll offset that puts a field (its edges as they are now, in the view) 12 px clear of the keyboard and of
/// the view's top. Unchanged when it is clear already.
double offsetToClear(double offset, double fieldTop, double fieldBottom, std::optional<double> keyboardTop);

/// "82,5" and "82.5" alike; nothing for text that is no weight from 0 to 9999 kg.
std::optional<std::int64_t> parseGrams(const QString& text);

/// The routine with four sets an exercise. Every number is stored as it is typed, beside what was done last time.
class SetsScreen : public QQuickItem {
    Q_OBJECT
public:
    SetsScreen(GymStore& store, const QString& day, QQuickItem* parent = nullptr);
    /// Shows that day's numbers. Nothing happens when it is the day already shown.
    void setDay(const QString& day);
    void addExercise();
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
    void addSet(std::int64_t exercise, int number);
    void load();
    void show(const Set& set);
    void wire(ui::TextField* field);
    void track(ui::TextField* field);
    void step(int by);
    void reveal(ui::TextField* field);
    void place();

    GymStore& store_;
    QString day_;
    double end_ = 0;
    ui::ScrollView* view_;
    ui::Button* add_;
    QQuickItem* bar_;
    ui::RoundedRect* barGround_;
    ui::Button* previous_;
    ui::Button* next_;
    ui::Button* done_;
    std::vector<ui::TextField*> names_;
    std::vector<Set> sets_;
    std::vector<ui::TextField*> order_;
    ui::TextField* current_ = nullptr;
    std::optional<double> keyboardTop_;
};

}  // namespace hermes::proof

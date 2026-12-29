// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

#include <functional>

namespace hermes::ui {
class RoundedRect;
class TextField;
}  // namespace hermes::ui

namespace hermes::gym {

class Chip;
class Paragraph;
class Row;
class Segments;

/// The same workout to rename and cut, with the sets of every exercise.
class EditPage : public Page {
    Q_OBJECT
public:
    EditPage(GymStore& store, const GymWorkout& workout, QQuickItem* parent);
    ui::TextField* nameField() const { return name_; }

signals:
    void addExercises();
    /// An exercise of the user's own was tapped.
    void openOwn(qint64 exercise);
    void removed();

protected:
    double lay(double width) override;

private:
    struct Line {
        Paragraph* name;
        ui::Text* sets;
        std::vector<QQuickItem*> keys;
        /// Over the name of an exercise of the user's own.
        Row* own = nullptr;
    };
    void rebuild();

    GymStore& store_;
    GymWorkout workout_;
    ui::TextField* name_ = nullptr;
    std::vector<Line> lines_;
    ui::Text* setsLabel_ = nullptr;
    ui::Button* add_ = nullptr;
    ui::Button* remove_ = nullptr;
};

/// The library to pick from, narrowed by body part and by typing.
class PickPage : public Page {
    Q_OBJECT
public:
    PickPage(GymStore& store, const GymWorkout& workout, QQuickItem* parent);
    ui::TextField* searchField() const { return search_; }

signals:
    void makeOwn(const QString& name);

protected:
    double lay(double width) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void rebuild();
    void toggle(const QString& name);

    GymStore& store_;
    GymWorkout workout_;
    ui::TextField* search_;
    std::vector<Chip*> parts_;
    int part_ = -1;
    struct Item {
        QQuickItem* item;
        double height;
    };
    std::vector<Item> items_;
};

/// What an exercise of the user's own counts and which muscles it trains.
class OwnPage : public Page {
    Q_OBJECT
public:
    /// One to be made and added to the workout.
    OwnPage(GymStore& store, const GymWorkout& workout, const QString& name, QQuickItem* parent);
    /// One there is already.
    OwnPage(GymStore& store, const QString& from, std::int64_t exercise, QQuickItem* parent);

signals:
    /// Stored.
    void added();

protected:
    double lay(double width) override;

private:
    void build(const QString& name, ExerciseKind kind, const std::vector<Muscle>& main, const QString& button);
    void store(std::int64_t exercise);

    GymStore& store_;
    Paragraph* title_;
    ui::Text* counts_;
    Segments* kind_;
    ui::Text* hint_;
    std::vector<Chip*> muscles_;
    ui::Button* add_;
};

}  // namespace hermes::gym

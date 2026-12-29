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

/// The same workout to rename and cut, with the sets of every exercise.
class EditPage : public Page {
    Q_OBJECT
public:
    EditPage(GymStore& store, const GymWorkout& workout, QQuickItem* parent);
    ui::TextField* nameField() const { return name_; }

signals:
    void addExercises();
    void removed();

protected:
    double lay(double width) override;

private:
    struct Line {
        Paragraph* name;
        ui::Text* sets;
        std::vector<QQuickItem*> keys;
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

/// The muscles an exercise of the user's own trains.
class OwnPage : public Page {
    Q_OBJECT
public:
    OwnPage(GymStore& store, const GymWorkout& workout, const QString& name, QQuickItem* parent);

signals:
    void added();

protected:
    double lay(double width) override;

private:
    ui::Text* title_;
    ui::Text* hint_;
    std::vector<Chip*> muscles_;
    ui::Button* add_;
};

}  // namespace hermes::gym

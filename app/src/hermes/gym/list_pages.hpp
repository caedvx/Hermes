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

class BodyMap;
class Chip;
class Row;

/// The start: what was trained, and the workouts.
class HomePage : public Page {
    Q_OBJECT
public:
    HomePage(GymStore& store, const QString& day, bool premium, QQuickItem* parent);
    /// Today's muscles, or those of the last seven days.
    void setWeek(bool week);

signals:
    void openWorkout(qint64 workout);
    void newWorkout();
    void ask();

protected:
    double lay(double width) override;

private:
    GymStore& store_;
    QString day_;
    ui::Text* title_;
    ui::RoundedRect* card_;
    ui::Text* cardTitle_;
    Chip* today_;
    Chip* week_;
    BodyMap* body_;
    std::vector<ui::Text*> muscles_;
    std::vector<ui::Text*> counts_;
    ui::RoundedRect* list_;
    std::vector<Row*> rows_;
    ui::Button* new_;
    ui::RoundedRect* helpPanel_;
    Row* help_;
    std::vector<ui::Button*> removed_;
};

/// A workout's exercises with how far today's session is.
class WorkoutPage : public Page {
    Q_OBJECT
public:
    WorkoutPage(GymStore& store, const QString& day, const GymWorkout& workout, QQuickItem* parent);

signals:
    void openExercise(qint64 exercise);
    void addExercises();

protected:
    double lay(double width) override;

private:
    ui::Text* title_;
    ui::Text* detail_;
    ui::RoundedRect* list_;
    std::vector<Row*> rows_;
    ui::Button* start_;

    void placeFoot() override;
};

/// The same workout to rename, reorder and cut.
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
        ui::Text* name;
        std::vector<QQuickItem*> keys;
    };
    void rebuild();

    GymStore& store_;
    GymWorkout workout_;
    ui::TextField* name_ = nullptr;
    std::vector<Line> lines_;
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

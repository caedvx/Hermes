// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

namespace hermes::ui {
class Picture;
}

namespace hermes::gym {

class Figure;
class Paragraph;
class Row;

/// The figure with what a day's sets trained, and beside it a title and the totals.
class SessionHead : public QQuickItem {
    Q_OBJECT
public:
    /// `under` is a quieter line below the title.
    SessionHead(const GymStore& store, const QString& day, const QString& title, const QString& under,
                const std::vector<GymExercise>& exercises, QQuickItem* parent);
    /// Puts everything in place for this width and returns the height.
    double lay(double width);

private:
    ui::Picture* glow_;
    Figure* figure_;
    QString title_;
    QQuickItem* titled_ = nullptr;
    ui::Text* under_;
    std::vector<std::pair<ui::Text*, ui::Text*>> facts_;
};

/// How a session went: what it trained, how much, and what got better.
class SummaryPage : public Page {
    Q_OBJECT
public:
    /// The day's sets of these exercises. `from` names the page before it; without one a button closes it.
    /// `best` is what the last set beat, shown with its exercise.
    SummaryPage(const GymStore& store, const QString& day, const QString& title, const std::vector<GymExercise>& exercises,
                const QString& from, QQuickItem* parent, const std::pair<std::int64_t, QString>& best = {});
    /// The line that shares the day, `high` pixels of it.
    void setShareRow(QQuickItem* row, double high);

protected:
    double lay(double width) override;
    void placeFoot() override;

private:
    SessionHead* head_;
    ui::Text* against_ = nullptr;
    std::vector<Row*> rows_;
    QQuickItem* share_ = nullptr;
    double shareHigh_ = 0;
    ui::Button* done_ = nullptr;
};

}  // namespace hermes::gym

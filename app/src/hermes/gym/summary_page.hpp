// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

namespace hermes::ui {
class Picture;
}

namespace hermes::gym {

class Figure;
class Row;

/// How a session went: what it trained, how much, and what got better.
class SummaryPage : public Page {
    Q_OBJECT
public:
    /// The day's sets of these exercises. `from` names the page before it; without one a button closes it.
    SummaryPage(const GymStore& store, const QString& day, const QString& title, const std::vector<GymExercise>& exercises,
                const QString& from, QQuickItem* parent);

protected:
    double lay(double width) override;
    void placeFoot() override;

private:
    ui::Picture* glow_;
    Figure* figure_;
    ui::Text* title_;
    std::vector<std::pair<ui::Text*, ui::Text*>> facts_;
    ui::Text* against_ = nullptr;
    std::vector<Row*> rows_;
    ui::Button* done_ = nullptr;
};

}  // namespace hermes::gym

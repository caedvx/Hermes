// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/coach.hpp"
#include "hermes/gym/page.hpp"

namespace hermes::ui {
class RoundedRect;
class TextField;
}  // namespace hermes::ui

namespace hermes::gym {

class Paragraph;

/// Where the key for the coach is given, and what is sent with a question is said.
class KeyPage : public Page {
    Q_OBJECT
public:
    KeyPage(Coach& coach, QQuickItem* parent);
    ui::TextField* field() const { return field_; }

signals:
    void done();

protected:
    double lay(double width) override;

private:
    ui::Text* title_;
    std::vector<Paragraph*> says_;
    ui::TextField* field_;
    ui::Button* save_;
    ui::Button* remove_ = nullptr;
};

/// Questions and answers, with every suggested workout behind a button of its own.
class CoachPage : public Page {
    Q_OBJECT
public:
    CoachPage(Coach& coach, const GymStore& store, const QString& day, QQuickItem* parent);
    ui::TextField* field() const { return field_; }
    void send();

signals:
    void openWorkout(qint64 workout);

protected:
    double lay(double width) override;
    void placeFoot() override;

private:
    struct Item {
        QQuickItem* item;
        double before;
        bool mine;
    };
    void rebuild();
    void ask(const QString& question);

    Coach& coach_;
    const GymStore& store_;
    QString day_;
    std::vector<Item> items_;
    ui::RoundedRect* ground_;
    ui::TextField* field_;
    ui::Button* send_;
};

}  // namespace hermes::gym

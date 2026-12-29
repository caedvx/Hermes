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

/// Signing in with a mailed code, and the account once there is one.
class AccountPage : public Page {
    Q_OBJECT
public:
    AccountPage(Account& account, QQuickItem* parent);
    /// The address, or the code; nothing once signed in.
    ui::TextField* field() const { return field_; }

protected:
    double lay(double width) override;

private:
    enum class State { Address, Code, Free, Premium };
    State state() const;
    void rebuild();
    void send();

    Account& account_;
    State shown_ = State::Address;
    bool sure_ = false;
    std::vector<std::pair<QQuickItem*, double>> items_;
    ui::TextField* field_ = nullptr;
};

/// Questions and answers, with every suggested workout behind a button of its own.
class CoachPage : public Page {
    Q_OBJECT
public:
    CoachPage(Coach& coach, const GymStore& store, const QString& day, QQuickItem* parent);
    ui::TextField* field() const { return field_; }
    void send();
    /// How far down the talk is scrolled, to come back to.
    double place() const;
    void setPlace(double place);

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

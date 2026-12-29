// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

namespace hermes {
class RestTimer;
}

namespace hermes::gym {

class Key;
class LookCard;
class Paragraph;
class Row;

class SettingsPage : public Page {
    Q_OBJECT
public:
    SettingsPage(GymStore& store, RestTimer& rest, const QString& account, QQuickItem* parent);

    void setNotice(const QString& text);

signals:
    void openAccount();
    void backUp();
    void restore();
    void openWorkout(qint64 workout);

protected:
    double lay(double width) override;

private:
    ui::Text* heading(const QString& label);

    ui::Text* title_;
    ui::Text* figure_;
    std::vector<LookCard*> looks_;
    ui::Text* gym_;
    ui::Text* restLabel_;
    ui::Text* rest_;
    Key* less_;
    Key* more_;
    std::vector<Row*> removed_;
    ui::Text* data_;
    Row* save_;
    Row* restore_;
    ui::Text* account_;
    Row* premium_;
    ui::Text* about_;
    Paragraph* credits_;
};

}  // namespace hermes::gym

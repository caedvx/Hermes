// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"

#include <functional>

namespace hermes {
class RestTimer;
}

namespace hermes::gym {

class Key;
class LookCard;
class Paragraph;
class Row;
class Segments;
class Toggle;

/// What friends get to see, wherever it is kept.
struct SharingSettings {
    std::function<bool()> shareAll;
    std::function<void(bool)> setShareAll;
    /// Metres cut off both ends of a shared route.
    std::function<int()> homeCut;
    std::function<void(int)> setHomeCut;
};

/// Everything that can be chosen; each choice holds at once.
class SettingsPage : public Page {
    Q_OBJECT
public:
    SettingsPage(GymStore& store, RestTimer& rest, const QString& account, QQuickItem* parent);

    /// How the last backup, import or export went; several lines are fine.
    void setNotice(const QString& text);
    /// Shows the choices about friends, which are not there without it.
    void setSharing(SharingSettings sharing);

signals:
    void openAccount();
    void backUp();
    void restore();
    void importRuns();
    void exportAll();
    void openWorkout(qint64 workout);

protected:
    double lay(double width) override;

private:
    ui::Text* heading(const QString& label);
    ui::Text* label(const QString& text);
    void chooseCut(int index);
    void explainCut();

    SharingSettings sharing_;
    ui::Text* title_;
    ui::Text* figure_;
    std::vector<LookCard*> looks_;
    ui::Text* gym_;
    ui::Text* unitLabel_;
    Segments* unit_;
    ui::Text* restLabel_;
    ui::Text* rest_;
    Key* less_;
    Key* more_;
    std::vector<Row*> removed_;
    ui::Text* cardio_;
    Toggle* pause_;
    Paragraph* pauseHint_;
    ui::Text* friends_ = nullptr;
    Toggle* share_ = nullptr;
    ui::Text* cutLabel_ = nullptr;
    Paragraph* cutHint_ = nullptr;
    Segments* cut_ = nullptr;
    /// "Off" was tapped once and waits for the second tap.
    bool sure_ = false;
    ui::Text* data_;
    Paragraph* notice_ = nullptr;
    Row* import_;
    Row* export_;
    Row* save_;
    Row* restore_;
    ui::Text* account_;
    Row* premium_;
    Toggle* ai_;
    Paragraph* aiHint_;
    ui::Text* about_;
    std::vector<Row*> pages_;
    Paragraph* credits_;
};

}  // namespace hermes::gym

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

#include <QQuickItem>

#include <optional>

namespace hermes {
class Account;
class Coach;
class RestTimer;
}

namespace hermes::ui {
class Tween;
}

namespace hermes::gym {

class Page;
class RestBar;

/// The gym part of the app: one page at a time, with the rest timer over its foot.
class GymScreen : public QQuickItem {
    Q_OBJECT
public:
    GymScreen(GymStore& store, RestTimer& rest, Account& account, Coach& coach, const QString& day, QQuickItem* parent = nullptr);
    void setDay(const QString& day);
    /// The keyboard is up: the rest timer makes room.
    void setTyping(bool typing);
    bool canGoBack() const { return depth_ > 0; }
    void goBack();
    Page* page() const { return page_; }

    void showHome();
    void showWorkout(std::int64_t workout);
    void showExercise(std::int64_t workout, std::int64_t exercise);
    void showEdit(std::int64_t workout);
    void showCoach();
    /// Help itself with premium, else the account.
    void showHelp();
    void showAccount();
    void showLibrary(std::int64_t workout, bool fromEdit);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void show(Page* page, int depth);
    void place();
    /// The workout by that number, if it is still in the list.
    std::optional<GymWorkout> find(std::int64_t workout) const;

    GymStore& store_;
    RestTimer& rest_;
    Account& account_;
    Coach& coach_;
    QString day_;
    Page* page_ = nullptr;
    int depth_ = 0;
    bool typing_ = false;
    ui::Tween* enter_;
    double from_ = 0;
    RestBar* bar_;
};

}  // namespace hermes::gym

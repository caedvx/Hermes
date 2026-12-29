// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/day_page.hpp"
#include "hermes/gym/settings_page.hpp"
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

/// The gym part of the app: one page at a time. Away from the exercise a running rest stays over the foot.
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
    /// Help itself with premium, else the account. Back leads to workout `from`, or the start.
    void showHelp(std::int64_t from = 0);
    void showSettings();
    /// How the last backup or restore went, shown in the settings.
    void setNotice(const QString& text);
    void showSummary(std::int64_t workout);
    void showAccount();
    void showLibrary(std::int64_t workout, bool fromEdit);
    /// What an exercise of the user's own counts and trains, from the workout's edit page.
    void showOwn(std::int64_t workout, std::int64_t exercise);
    /// Makes the line at the foot of a finished session. DayPage has its own setter.
    void setShareRow(ShareRowFactory make) { shareRow_ = std::move(make); }
    /// The choices about friends for the settings; none are shown without them.
    void setSharing(const SharingSettings& sharing) { sharing_ = sharing; }

signals:
    void backUp();
    void restore();
    void importRuns();
    void exportAll();
    /// Sets are being done: the page wants the whole window.
    void immersed(bool on);
    /// The summary of a session with sets was closed. Again for the same day only when its sets changed since.
    void sessionEnded(const QString& day);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void showSummary(std::int64_t workout, const std::pair<std::int64_t, QString>& best);
    void endSession(const QString& day);
    void show(Page* page, int depth);
    void place();
    void leaveHelp();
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
    /// The workout picked on the start; 0 for whichever is next.
    std::int64_t chosen_ = 0;
    bool immersed_ = false;
    QString notice_;
    std::int64_t helpFrom_ = 0;
    /// The workout on screen was opened from help, and back leads there.
    bool fromHelp_ = false;
    /// Help as it was left: how long the talk was, how far down, and what was typed.
    struct {
        std::size_t turns = 0;
        double place = 0;
        QString typed;
    } left_;
    ShareRowFactory shareRow_;
    SharingSettings sharing_;
    /// The store's changes when this was last seen.
    std::int64_t seen_ = 0;
    ui::Tween* enter_;
    double from_ = 0;
    RestBar* bar_;
};

}  // namespace hermes::gym

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "proof_window.hpp"

#include "hermes/account.hpp"
#include "hermes/coach.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/friends.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/rest_timer.hpp"

#include <memory>

namespace hermes::friends {
class FriendsScreen;
}
namespace hermes::gym {
class GymScreen;
class HistoryScreen;
struct CardioRecords;
}  // namespace hermes::gym
namespace hermes::run {
class RunScreen;
}

namespace hermes::proof {

enum class Part { Gym, Run, History, Friends };

/// The stores, the services and the four screens, and everything one of them asks of another.
class App : public QObject {
    Q_OBJECT
public:
    /// With `replay` the newest run is recorded again, 60 times as fast, in place of the phone's location.
    App(const QString& folder, const QUrl& server, bool replay);
    ~App() override;
    /// "run", "session", "exercise" and so on; what there is to open depends on what was trained.
    void open(const QString& part);
    void show(Part part) { window.show(static_cast<int>(part)); }

    FixStore runs;
    GymStore gym;
    Account account;
    Coach coach;
    Friends friends;
    RestTimer rest;
    std::unique_ptr<LocationSource> source;
    Recorder recorder;
    ProofWindow window;

    gym::GymScreen* training = nullptr;
    run::RunScreen* record = nullptr;
    gym::HistoryScreen* history = nullptr;
    friends::FriendsScreen* people = nullptr;

protected:
    /// The phone's back key goes one page back before it leaves the app.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// Makes the screens, again whenever the colours change.
    void build();
    void connectGym();
    void connectRun();
    void connectHistory();
    void connectFriends();
    gym::CardioRecords cardioRecords();
    void copyAll(const QString& path) const;
    bool backUp();
    void restore();
    void importRuns();
    void exportEverything();
    void sendGpx(std::int64_t recording);
    void shareFinished();
    void stateChanged(Qt::ApplicationState state);
    std::int64_t changes() const { return gym.changes() + runs.changes(); }

    QString folder_;
    QString cache_;
    std::int64_t backedUp_ = 0;
    /// The newest recording when the program started or one last ended.
    std::int64_t newest_ = 0;
    bool recording_ = false;
};

}  // namespace hermes::proof

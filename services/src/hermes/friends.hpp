// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/effort.hpp"
#include "hermes/gym_store.hpp"

#include <QJsonObject>
#include <QObject>

#include <functional>
#include <map>
#include <memory>

namespace hermes {

class Account;
class FixStore;

struct Friend {
    std::int64_t id = 0;
    QString name;
    bool me = false;
    bool operator==(const Friend&) const = default;
};

/// A session as friends see it.
struct SharedSession {
    /// The recording's or the day's uid.
    QString uid;
    Friend who;
    bool cardio = true;
    Sport sport = Sport::Run;
    std::int64_t startMs = 0;
    std::int64_t activeMs = 0;
    double meters = 0;
    double climbMeters = 0;
    int sets = 0;
    std::int64_t grams = 0;
    QString title;
    QString note;
    std::vector<std::int64_t> splits;
    /// Its ends are cut off before it leaves the phone.
    Lines route;
    struct Line {
        QString exercise;
        /// "80 kg × 8, 8, 7"
        QString sets;
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;
    std::map<Muscle, double> muscles;
    int claps = 0;
    bool clapped = false;
    int comments = 0;
};

struct Comment {
    std::int64_t id = 0;
    Friend who;
    QString text;
    std::int64_t atMs = 0;
};

/// Self is active time against the member's own average of the four weeks before, in percent, so a beginner and a
/// marathon runner can meet on it.
enum class Measure { Time, Distance, Lifted, Sessions, Self };

struct Standing {
    Friend who;
    /// Milliseconds, metres, grams, sessions or percent.
    double value = 0;
};

struct Challenge {
    std::int64_t id = 0;
    QString title;
    Measure measure = Measure::Time;
    std::int64_t startMs = 0;
    std::int64_t endMs = 0;
    bool mine = false;
    bool joined = false;
    std::vector<Standing> standings;
};

/// A session to do together, or, without a time, a workout to copy.
struct Plan {
    std::int64_t id = 0;
    Friend who;
    QString title;
    std::optional<std::int64_t> atMs;
    bool cardio = false;
    Sport sport = Sport::Run;
    double meters = 0;
    std::vector<PlannedExercise> exercises;
    std::vector<Friend> going;
    bool imGoing = false;
};

/// Unknown after signing in, until the server has said what of mine it has.
enum class ShareState { Private, Waiting, Shared, Unknown };

/// Friends, what they shared, and what this phone shares. Everything last seen is kept in a file, so it shows without
/// a connection; what is shared offline waits and is sent later. Nothing leaves the phone unless it was shared.
class Friends : public QObject {
    Q_OBJECT
public:
    /// What could not be sent is tried again after `firstWaitMs`, then after twice that, and so on up to ten minutes.
    Friends(Account& account, FixStore& runs, GymStore& gym, const QString& path, int firstWaitMs = 2000);
    ~Friends() override;

    bool signedIn() const;
    /// Empty until one was chosen; needed before anything can be shared.
    QString name() const;
    /// What a friend types in to become one: 8 letters and digits.
    QString code() const;
    std::vector<Friend> friends() const;
    std::vector<SharedSession> feed() const;
    /// The last seven days, best first, everyone in it.
    std::vector<Standing> board(Measure measure) const;
    std::vector<Challenge> challenges() const;
    std::vector<Plan> plans() const;
    std::vector<Comment> comments(const QString& uid) const;
    bool busy() const;
    /// What went wrong last, for the user; empty when nothing did.
    QString problem() const;

    /// Asks the server for all of it again and sends what waits.
    void refresh();
    void loadMore();
    bool hasMore() const;
    void setName(const QString& name);
    /// The old code stops working.
    void renewCode();
    void add(const QString& code);
    void remove(std::int64_t friendId);

    ShareState state(const QString& uid) const;
    void shareRun(std::int64_t recording);
    void shareDay(const QString& day);
    /// Shared again only by hand.
    void unshare(const QString& uid);
    /// Shares it when everything is to be shared.
    void runEnded(std::int64_t recording);
    void dayEnded(const QString& day);
    /// Sends changed sessions of mine again and takes back those deleted on this phone. Cheap when nothing changed.
    void catchUp();
    /// Shares every session as it ends.
    bool shareAll() const;
    void setShareAll(bool on);
    /// Metres cut off around both ends of a shared route; 200 at first, 0 only by the user's choice.
    int homeCut() const;
    void setHomeCut(int meters);

    void clap(const QString& uid, bool on);
    void loadComments(const QString& uid);
    void comment(const QString& uid, const QString& text);
    void removeComment(const QString& uid, std::int64_t comment);
    /// Tells who runs the server about a friend's session, or about a comment on it when `comment` is not 0. `sent` runs
    /// once it is there.
    void report(const QString& uid, std::int64_t comment, std::function<void()> sent);

    void createChallenge(const QString& title, Measure measure, std::int64_t startMs, std::int64_t endMs);
    void joinChallenge(std::int64_t challenge, bool on);
    void removeChallenge(std::int64_t challenge);
    void createPlan(const Plan& plan);
    void joinPlan(std::int64_t plan, bool on);
    void removePlan(std::int64_t plan);

signals:
    void changed();
    void commentsChanged(const QString& uid);

private:
    struct Private;
    std::unique_ptr<Private> d_;
};

}  // namespace hermes

// SPDX-License-Identifier: AGPL-3.0-or-later
// Two phones against the real server: scripts/friends.sh starts it here and runs this.
#include "hermes/account.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/friends.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

namespace {

struct Phone {
    QTemporaryDir dir;
    GymStore gym{dir.filePath("gym.db")};
    FixStore runs{dir.filePath("runs.db")};
    Account account;
    Friends friends;

    explicit Phone(const char* token)
        : account(signedIn(token), QUrl(qEnvironmentVariable("HERMES_SERVER"))), friends(account, runs, gym, dir.filePath("friends.json"), 50) {}
    QString signedIn(const char* token) {
        QFile file(dir.filePath("account.json"));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("{\"token\":\"" + qgetenv(token) + "\",\"email\":\"a@example.com\",\"premium\":false}");
        return file.fileName();
    }
    void settle() {
        QElapsedTimer clock;
        clock.start();
        do QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        while ((friends.busy() || clock.elapsed() < 300) && clock.elapsed() < 10'000);
        INFO(friends.problem().toStdString());
        CHECK(friends.problem().isEmpty());
    }
    void refresh() {
        friends.refresh();
        settle();
    }
};

}  // namespace

TEST_CASE("two friends share, react, compete and plan", "[.server]") {
    Phone ada("HERMES_ADA"), bo("HERMES_BO");
    ada.settle();
    bo.settle();
    CHECK(ada.friends.code().isEmpty());
    ada.friends.setName("Ada");
    bo.friends.setName("Bo");
    ada.settle();
    bo.settle();
    ada.refresh();
    REQUIRE(ada.friends.code().size() == 8);
    bo.friends.add(ada.friends.code().toLower());
    bo.settle();
    ada.refresh();
    REQUIRE(ada.friends.friends().size() == 1);
    CHECK(ada.friends.friends()[0].name == "Bo");

    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    std::vector<Fix> track;
    for (int i = 0; i < 1800; ++i) track.push_back({now - 3'600'000 + i * 1000, 30.0 + i * 0.00003, -40.0, 5, 10.0, 3.3});
    const std::int64_t run = ada.runs.add({.startMs = track.front().timeMs, .title = "Along the ridge", .note = "Windy\nbut good"}, track);
    const QString uid = ada.runs.recording(run)->uid;
    ada.friends.shareRun(run);
    ada.settle();
    CHECK(ada.friends.state(uid) == ShareState::Shared);

    const QString today = gymDay(QDateTime::currentDateTime());
    bo.gym.save(today, 1, 1, {80'000, 8}, now - 1'200'000);
    bo.gym.save(today, 1, 2, {80'000, 7}, now - 600'000);
    bo.friends.shareDay(today);
    bo.settle();

    bo.refresh();
    REQUIRE(bo.friends.feed().size() == 2);
    const auto feed = bo.friends.feed();
    const auto& seen = feed[0].uid == uid ? feed[0] : feed[1];
    CHECK(seen.who.name == "Ada");
    CHECK(seen.title == "Along the ridge");
    CHECK(seen.note == "Windy\nbut good");
    CHECK(seen.meters > 5000);
    REQUIRE(seen.route.size() == 1);
    CHECK(metersBetween(seen.route[0].front(), track.front()) > 199);
    CHECK(metersBetween(seen.route[0].back(), track.back()) > 199);

    bo.friends.clap(uid, true);
    bo.friends.comment(uid, "Strong finish");
    bo.settle();
    ada.refresh();
    ada.friends.loadComments(uid);
    ada.settle();
    for (const auto& each : ada.friends.feed())
        if (each.uid == uid) {
            CHECK(each.claps == 1);
            CHECK(each.comments == 1);
        }
    REQUIRE(ada.friends.comments(uid).size() == 1);
    CHECK(ada.friends.comments(uid)[0].text == "Strong finish");

    for (const Measure measure : {Measure::Time, Measure::Distance, Measure::Lifted, Measure::Sessions, Measure::Self})
        CHECK_FALSE(ada.friends.board(measure).empty());
    REQUIRE(!ada.friends.board(Measure::Lifted).empty());
    CHECK(ada.friends.board(Measure::Lifted)[0].value == 1'200'000);

    ada.friends.createChallenge("Most metres", Measure::Distance, now - 7'200'000, now + 6 * 86'400'000LL);
    ada.friends.createPlan({.title = "Legs", .atMs = now + 86'400'000, .exercises = {{"Barbell Squat", 5}, {"Leg Press", 3}}});
    ada.settle();
    bo.refresh();
    REQUIRE(bo.friends.challenges().size() == 1);
    REQUIRE(bo.friends.plans().size() == 1);
    CHECK(bo.friends.plans()[0].exercises.size() == 2);
    bo.friends.joinChallenge(bo.friends.challenges()[0].id, true);
    bo.friends.joinPlan(bo.friends.plans()[0].id, true);
    bo.settle();
    ada.refresh();
    CHECK(ada.friends.challenges()[0].standings.size() == 2);
    CHECK(ada.friends.plans()[0].going.size() == 2);

    const QString old = ada.friends.code();
    ada.friends.remove(ada.friends.friends()[0].id);
    ada.settle();
    ada.refresh();
    CHECK(ada.friends.code() != old);
    bo.refresh();
    CHECK(bo.friends.friends().empty());
    CHECK(bo.friends.feed().size() == 1);
    CHECK(bo.friends.challenges().empty());
    CHECK(bo.friends.plans().empty());
}

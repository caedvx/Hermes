// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"

#include <QElapsedTimer>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>
#include <QVariant>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace hermes;

namespace {
std::vector<std::int64_t> ids(const FixStore& store) {
    std::vector<std::int64_t> all;
    for (const Recording& each : store.finished()) all.push_back(each.id);
    return all;
}

/// Any database, straight, as another version of the app would.
class Raw {
public:
    explicit Raw(const QString& path) : name_(QUuid::createUuid().toString()) {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name_);
        db.setDatabaseName(path);
        REQUIRE(db.open());
    }
    ~Raw() { QSqlDatabase::removeDatabase(name_); }
    QVariant operator()(const char* sql) const {
        QSqlQuery query(QSqlDatabase::database(name_));
        INFO(sql);
        REQUIRE(query.exec(sql));
        return query.next() ? query.value(0) : QVariant();
    }

private:
    QString name_;
};

/// A database as the first version left it: two finished runs, the second with a pause, and one cut off.
void makeOld(const QString& path) {
    const Raw db(path);
    db("CREATE TABLE recording(id INTEGER PRIMARY KEY, start_ms INTEGER NOT NULL, finished INTEGER NOT NULL DEFAULT 0)");
    db("CREATE TABLE fix(recording INTEGER NOT NULL REFERENCES recording(id), seq INTEGER NOT NULL, "
       "time_ms INTEGER NOT NULL, lat REAL NOT NULL, lon REAL NOT NULL, accuracy REAL NOT NULL, "
       "altitude REAL, speed REAL, PRIMARY KEY(recording, seq)) WITHOUT ROWID");
    db("CREATE TABLE pause(id INTEGER PRIMARY KEY, recording INTEGER NOT NULL REFERENCES recording(id), "
       "start_ms INTEGER NOT NULL, end_ms INTEGER)");
    db("INSERT INTO recording VALUES(3, 1000, 1), (5, 2000, 1), (8, 3000, 0)");
    db("INSERT INTO fix VALUES(3, 1, 1000, 0, 0, 5, NULL, NULL), (3, 2, 2000, 0, 0.00003, 5, 1.5, 3), "
       "(5, 1, 2000, 0, 0, 5, NULL, NULL), (8, 1, 3000, 0, 0, 5, NULL, NULL)");
    db("INSERT INTO pause(recording, start_ms, end_ms) VALUES(5, 2000, 2500)");
}

std::int64_t stored(FixStore& store, std::int64_t startMs, std::size_t seconds = 60) {
    return store.add({.startMs = startMs}, syntheticTrack(seconds, 1000));
}
}  // namespace

TEST_CASE("fixes read back exactly as they were stored") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    std::vector<Fix> track = syntheticTrack(10, 1000);
    track[3].altitude.reset();
    track[4].speed.reset();
    std::int64_t id = 0;
    {
        FixStore store(path);
        id = store.begin(0);
        for (const Fix& fix : track) store.append(id, fix);
        CHECK(store.fixes(id) == track);
    }
    CHECK(FixStore(path).fixes(id) == track);
}

TEST_CASE("a recording is unfinished until it is finished") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    CHECK_FALSE(store.unfinished().has_value());
    const std::int64_t id = store.begin(0);
    CHECK(store.unfinished() == id);
    store.finish(id);
    CHECK_FALSE(store.unfinished().has_value());
}

TEST_CASE("runs are listed newest first, with their pauses, until they are deleted") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t first = store.begin(1000);
    store.append(first, Fix{.timeMs = 1000});
    store.beginPause(first, 5000);
    CHECK(store.pauses(first) == std::vector{Pause{.startMs = 5000}});
    store.endPause(first, 9000);
    store.beginPause(first, 12'000);
    CHECK(store.pauses(first) == std::vector{Pause{.startMs = 5000, .endMs = 9000}, Pause{.startMs = 12'000}});
    store.finish(first);
    const std::int64_t second = store.begin(2000);
    CHECK(ids(store) == std::vector{first});
    store.finish(second);
    CHECK(ids(store) == std::vector{second, first});
    store.remove(first);
    CHECK(ids(store) == std::vector{second});
}

TEST_CASE("a database that cannot be opened is reported") {
    CHECK_THROWS_AS(FixStore("/nonexistent/folder/proof.db"), std::runtime_error);
}

TEST_CASE("one backup file holds the gym log and the runs, and brings back what is missing") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    const std::vector<Fix> track = syntheticTrack(20, 1000);
    GymStore gym(dir.filePath("gym.db"));
    gym.save("2026-12-28", 1, 1, {80'000, 8});
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t before = store.changes();
    const std::int64_t first = store.begin(1000);
    for (const Fix& fix : track) store.append(first, fix);
    store.beginPause(first, 5000);
    store.endPause(first, 9000);
    store.finish(first);
    CHECK(store.changes() > before);
    store.begin(9000);
    for (int twice = 0; twice < 2; ++twice) {
        gym.copyTo(backup);
        store.copyInto(backup);
    }

    GymStore newGym(dir.filePath("new-gym.db"));
    newGym.replaceFrom(backup);
    CHECK(newGym.sets("2026-12-28", 1).size() == 1);
    FixStore other(dir.filePath("new-proof.db"));
    const std::int64_t own = other.begin(5000);
    other.append(own, track.front());
    other.finish(own);
    for (int twice = 0; twice < 2; ++twice) {
        other.addFrom(backup);
        const auto runs = other.finished();
        REQUIRE(runs.size() == 2);
        CHECK(runs[0].id == own);
        CHECK(runs[1].startMs == 1000);
        CHECK(other.fixes(runs[1].id) == track);
        CHECK(other.pauses(runs[1].id) == std::vector{Pause{.startMs = 5000, .endMs = 9000}});
        CHECK(other.fixes(own).size() == 1);
    }
    CHECK_FALSE(other.unfinished().has_value());
}

TEST_CASE("a backup from before runs were in it leaves the runs alone") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    GymStore(dir.filePath("gym.db")).copyTo(backup);
    FixStore store(dir.filePath("proof.db"));
    store.finish(store.begin(1000));
    store.addFrom(backup);
    CHECK(store.finished().size() == 1);
}

TEST_CASE("runs from the first version keep everything and get a name of their own") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    makeOld(path);
    std::vector<Recording> before;
    for (int twice = 0; twice < 2; ++twice) {
        FixStore store(path);
        const auto runs = store.finished();
        REQUIRE(runs.size() == 2);
        CHECK(ids(store) == std::vector<std::int64_t>{5, 3});
        CHECK(runs[1].startMs == 1000);
        CHECK(runs[1].sport == Sport::Run);
        CHECK_FALSE(runs[1].autoPause);
        CHECK_FALSE(runs[1].imported);
        CHECK(runs[1].title.isEmpty());
        CHECK(QUuid(runs[0].uid).version() == QUuid::UnixEpoch);
        CHECK(QUuid(runs[1].uid).version() == QUuid::UnixEpoch);
        CHECK(runs[0].uid != runs[1].uid);
        CHECK(store.fixes(3) == std::vector{Fix{.timeMs = 1000, .accuracy = 5}, Fix{.timeMs = 2000, .lon = 0.00003, .accuracy = 5, .altitude = 1.5, .speed = 3}});
        CHECK(store.pauses(5) == std::vector{Pause{.startMs = 2000, .endMs = 2500}});
        CHECK(store.unfinished() == 8);
        CHECK(store.summary(3).meters > 3);
        if (twice) CHECK(runs == before);
        before = runs;
    }
}

TEST_CASE("a move to the new version that was cut short is finished the next time") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    makeOld(path);
    Raw{path}("ALTER TABLE recording ADD COLUMN sport INTEGER NOT NULL DEFAULT 0");
    Raw{path}("ALTER TABLE recording ADD COLUMN uid TEXT");
    FixStore store(path);
    CHECK(store.finished().size() == 2);
    CHECK_FALSE(store.finished()[0].uid.isEmpty());
}

TEST_CASE("sport, automatic pause and the user's own words are kept") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    std::int64_t id = 0;
    {
        FixStore store(path);
        id = store.begin(1000, Sport::Hike, true);
        CHECK(store.recording(id)->sport == Sport::Hike);
        store.finish(id);
        store.setDetails(id, Sport::Walk, QString::fromUtf8("Över berget 'n' \"so\""), "long; way");
    }
    FixStore store(path);
    const auto run = store.recording(id);
    REQUIRE(run);
    CHECK(run->sport == Sport::Walk);
    CHECK(run->autoPause);
    CHECK(run->title == QString::fromUtf8("Över berget 'n' \"so\""));
    CHECK(run->note == "long; way");
    CHECK(store.finished() == std::vector{*run});
    store.setDetails(id, Sport::Walk, {}, {});
    CHECK(store.recording(id)->title.isEmpty());
    CHECK_FALSE(store.recording(id + 1));
}

TEST_CASE("a removed run is out of every list until it is restored") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t id = stored(store, 1000);
    const auto before = store.recording(id);
    const std::int64_t other = stored(store, 2000);
    store.remove(id);
    CHECK(ids(store) == std::vector{other});
    CHECK_FALSE(store.recording(id));
    store.copyInto(dir.filePath("copy.db"));
    CHECK(ids(FixStore(dir.filePath("copy.db"))) == std::vector{other});
    store.restore(id);
    CHECK(store.recording(id) == before);
    CHECK(store.fixes(id).size() == 60);
    CHECK(ids(store) == std::vector{other, id});
}

TEST_CASE("removing a recording still open drops it, unless it went somewhere") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    FixStore store(path);
    const std::int64_t still = store.begin(1000);
    store.append(still, Fix{.timeMs = 1000, .accuracy = 5});
    store.beginPause(still, 1000);
    store.remove(still);
    CHECK_FALSE(store.unfinished());
    store.restore(still);
    CHECK(store.finished().empty());
    CHECK(store.fixes(still).empty());
    CHECK(store.pauses(still).empty());

    const std::int64_t moved = store.begin(2000);
    for (const Fix& fix : syntheticTrack(20, 1000)) store.append(moved, fix);
    store.remove(moved);
    CHECK_FALSE(store.unfinished());
    CHECK(store.finished().empty());
    store.restore(moved);
    CHECK(ids(store) == std::vector{moved});
}

TEST_CASE("the totals follow every change") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    std::vector<Fix> track;
    for (int i = 0; i < 60; ++i)
        track.push_back({.timeMs = i * 1000, .lat = i * 6 / 111'195.08, .accuracy = 5, .altitude = i * 0.5});
    const std::int64_t id = store.add({.startMs = 0}, track);
    const auto right = [&] {
        const Course again = course(store.fixes(id), store.pauses(id), store.recording(id)->sport, store.recording(id)->autoPause);
        for (int twice = 0; twice < 2; ++twice) {
            const TrackReport kept = store.summary(id);
            CHECK(kept.meters == again.total.meters);
            CHECK(kept.durationMs == again.total.durationMs);
            CHECK(kept.movingMs == again.total.movingMs);
            CHECK(kept.climbMeters == again.total.climbMeters);
            CHECK(kept.longestGapMs == again.total.longestGapMs);
            CHECK(kept.gapsOver10s == again.total.gapsOver10s);
            CHECK(kept.fixes == again.total.fixes);
        }
        return again.total;
    };
    CHECK(right().meters == Catch::Approx(354).margin(1));
    store.setDetails(id, Sport::Walk, "", "");
    CHECK(right().meters == 0);
    store.setDetails(id, Sport::Run, "", "");
    CHECK(right().movingMs == 59'000);
    store.beginPause(id, 10'000);
    CHECK(right().movingMs == 10'000);
    store.endPause(id, 20'000);
    CHECK(right().movingMs == 49'000);
    store.append(id, {.timeMs = 60'000, .lat = 360 / 111'195.08, .accuracy = 5});
    CHECK(right().movingMs == 50'000);
    CHECK(store.summary(999).fixes == 0);
}

TEST_CASE("looking at totals and saving a copy are no changes") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t id = stored(store, 1000);
    const std::int64_t before = store.changes();
    store.summary(id);
    store.copyInto(dir.filePath("copy.db"));
    CHECK(store.changes() == before);
    store.setDetails(id, Sport::Run, "Morning", "");
    CHECK(store.changes() > before);
}

TEST_CASE("a whole recording is stored in one go") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::vector<Fix> track = syntheticTrack(100, 1000);
    const std::vector pauses{Pause{.startMs = 5000, .endMs = 9000}, Pause{.startMs = 20'000}};
    Recording like{.startMs = 7000, .sport = Sport::Ride, .autoPause = true, .title = "Out", .note = "and back", .imported = true};
    const std::int64_t id = store.add(like, track, pauses);
    auto kept = store.recording(id);
    REQUIRE(kept);
    CHECK(QUuid(kept->uid).version() == QUuid::UnixEpoch);
    like.id = id;
    like.uid = kept->uid;
    CHECK(*kept == like);
    CHECK(store.fixes(id) == track);
    CHECK(store.pauses(id) == pauses);
    CHECK_FALSE(store.unfinished());

    // The same name twice is refused, and nothing of the second stays.
    CHECK_THROWS_AS(store.add(like, track), std::runtime_error);
    CHECK(store.finished().size() == 1);
    like.uid = "0190a000-0000-7000-8000-000000000001";
    CHECK(store.recording(store.add(like, {}))->uid == like.uid);
}

TEST_CASE("a copy carries everything, once") {
    QTemporaryDir dir;
    const QString copy = dir.filePath("copy.db");
    FixStore store(dir.filePath("proof.db"));
    const Recording like{.startMs = 7000, .sport = Sport::Ride, .autoPause = true, .title = "Out", .note = "and back", .imported = true};
    const std::int64_t id = store.add(like, syntheticTrack(20, 1000), {{.startMs = 5000, .endMs = 9000}});
    store.copyInto(copy);
    FixStore other(dir.filePath("other.db"));
    stored(other, 1);
    stored(other, 2);
    for (int twice = 0; twice < 2; ++twice) {
        other.addFrom(copy);
        REQUIRE(other.finished().size() == 3);
        Recording there = other.finished().front();
        CHECK(there.id != id);
        CHECK(other.fixes(there.id) == store.fixes(id));
        CHECK(other.pauses(there.id) == store.pauses(id));
        there.id = id;
        CHECK(there == *store.recording(id));
    }
    // The same run by its name, even if its start was read differently.
    Raw{copy}("UPDATE recording SET start_ms = 7001");
    other.addFrom(copy);
    CHECK(other.finished().size() == 3);
}

TEST_CASE("a copy from the first version is read, and twice adds nothing") {
    QTemporaryDir dir;
    const QString old = dir.filePath("old.db");
    makeOld(old);
    FixStore store(dir.filePath("proof.db"));
    stored(store, 2000);
    for (int twice = 0; twice < 2; ++twice) {
        store.addFrom(old);
        REQUIRE(store.finished().size() == 2);
        CHECK(store.finished()[1].startMs == 1000);
        CHECK_FALSE(store.finished()[1].uid.isEmpty());
        CHECK(store.fixes(store.finished()[1].id).size() == 2);
    }
    CHECK_FALSE(store.unfinished());
}

TEST_CASE("a run removed here comes back from a copy made before") {
    QTemporaryDir dir;
    const QString copy = dir.filePath("copy.db");
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t id = stored(store, 1000);
    store.copyInto(copy);
    const std::size_t points = store.fixes(id).size();
    const QString uid = store.recording(id)->uid;
    store.remove(id);
    store.addFrom(copy);
    REQUIRE(store.finished().size() == 1);
    CHECK(store.finished().front().uid == uid);
    CHECK_FALSE(store.removed(uid));
    CHECK(store.fixes(store.finished().front().id).size() == points);
    store.addFrom(copy);
    CHECK(store.finished().size() == 1);

    // One that was removed where the file comes from stays away.
    store.remove(id);
    FixStore other(dir.filePath("other.db"));
    other.addFrom(dir.filePath("proof.db"));
    CHECK(other.finished().empty());
}

TEST_CASE("a thousand runs are listed at once") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    for (int i = 0; i < 1000; ++i) stored(store, i, 5);
    for (const std::int64_t id : ids(store)) store.summary(id);
    QElapsedTimer clock;
    clock.start();
    const auto runs = store.finished();
    for (const Recording& each : runs) CHECK(store.summary(each.id).fixes == 5);
    CHECK(runs.size() == 1000);
    std::set<QString> names;
    for (const Recording& each : runs) names.insert(each.uid);
    CHECK(names.size() == 1000);
    INFO(clock.elapsed() << " ms");
    CHECK(clock.elapsed() < 1000);
}

TEST_CASE("totals are worked out once, and again after a newer version measures differently") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    FixStore store(path);
    const std::int64_t id = stored(store, 1000);
    const double right = store.summary(id).meters;
    Raw{path}("UPDATE summary SET meters = 1");
    store.setDetails(id, Sport::Run, "Only words", "");
    CHECK(store.summary(id).meters == 1);
    Raw{path}("UPDATE summary SET version = 0");
    CHECK(store.summary(id).meters == right);
}

TEST_CASE("a removed run is told from one that was never here") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t id = stored(store, 1000);
    const QString uid = store.recording(id)->uid;
    CHECK_FALSE(store.removed(uid));
    CHECK_FALSE(store.removed("elsewhere"));
    CHECK_FALSE(store.removed(""));
    store.remove(id);
    CHECK(store.removed(uid));
    store.restore(id);
    CHECK_FALSE(store.removed(uid));
}

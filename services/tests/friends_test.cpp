// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends.hpp"

#include "hermes/account.hpp"
#include "hermes/fix_store.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <catch2/catch_test_macros.hpp>

#include <deque>
#include <functional>
#include <map>

using namespace hermes;

namespace {

struct Reply {
    int status = 200;
    QByteArray body = "{}";
    /// Received, but the answer never comes back.
    bool lost = false;
    int afterMs = 0;
};

/// Answers from a list per request, then with the usual one.
struct Server {
    struct Asked {
        QString what;
        QJsonObject body;
    };
    QTcpServer tcp;
    std::vector<Asked> all;
    std::map<QString, std::deque<Reply>> once;
    std::map<QString, Reply> usual;
    /// The member's own sessions it has, by uid, and when each started.
    std::map<QString, qint64> mine;
    QList<QByteArray> tokens;

    Server() {
        listen();
        QObject::connect(&tcp, &QTcpServer::newConnection, &tcp, [this] {
            while (QTcpSocket* socket = tcp.nextPendingConnection()) {
                auto request = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, request] {
                    *request += socket->readAll();
                    const qsizetype head = request->indexOf("\r\n\r\n");
                    if (head < 0) return;
                    const qsizetype at = request->toLower().indexOf("content-length: ");
                    const int length = at < 0 || at > head ? 0 : request->mid(at + 16, request->indexOf('\r', at) - at - 16).toInt();
                    if (request->size() < head + 4 + length) return;
                    answer(socket, *request, head);
                });
            }
        });
    }
    quint16 port = 0;
    void listen() {
        REQUIRE(tcp.listen(QHostAddress::LocalHost, port));
        port = tcp.serverPort();
    }
    void answer(QTcpSocket* socket, const QByteArray& request, qsizetype head) {
        const QList<QByteArray> words = request.left(request.indexOf('\r')).split(' ');
        const QString what = QString::fromUtf8(words[0] + ' ' + words[1]);
        all.push_back({what, QJsonDocument::fromJson(request.mid(head + 4)).object()});
        tokens << (request.contains("Bearer secret-token") ? "yes" : "no");
        Reply reply{words[0] == "GET" ? 200 : 204, words[0] == "GET" ? "{}" : ""};
        if (const auto found = usual.find(what); found != usual.end()) reply = found->second;
        if (auto& list = once[what]; !list.empty()) {
            reply = list.front();
            list.pop_front();
        }
        static const QString ONE = QStringLiteral("/v1/sessions/");
        const QString uid = QString::fromUtf8(words[1]).mid(ONE.size());
        if (words[1].startsWith("/v1/sessions/") && !uid.contains('/') && reply.status == 204) {
            if (words[0] == "PUT") mine[uid] = all.back().body["start"].toInteger();
            else mine.erase(uid);
        }
        if (what == "GET /v1/sessions" && !usual.contains(what)) {
            QJsonArray list;
            for (const auto& [each, start] : mine) list.append(QJsonObject{{"uid", each}, {"start", start}});
            reply.body = QJsonDocument(QJsonObject{{"sessions", list}}).toJson();
        }
        const auto send = [socket, reply] {
            if (!reply.lost)
                socket->write("HTTP/1.1 " + QByteArray::number(reply.status) + " X\r\nContent-Length: " + QByteArray::number(reply.body.size()) +
                              "\r\nConnection: close\r\n\r\n" + reply.body);
            socket->disconnectFromHost();
        };
        if (reply.afterMs > 0) QTimer::singleShot(reply.afterMs, socket, send);
        else send();
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(port)); }
    int count(const QString& what) const {
        return static_cast<int>(std::ranges::count_if(all, [&](const Asked& each) { return each.what == what; }));
    }
    QStringList changes() const {
        QStringList list;
        for (const Asked& each : all)
            if (!each.what.startsWith("GET")) list << each.what;
        return list;
    }
    QJsonObject last(const QString& what) const {
        for (auto each = all.rbegin(); each != all.rend(); ++each)
            if (each->what == what) return each->body;
        return {};
    }
};

QByteArray session(const char* uid, int who, std::int64_t start, const QByteArray& more = {}) {
    return QByteArray(R"({"uid":")") + uid + R"(","who":{"id":)" + QByteArray::number(who) + R"(,"name":"Bo"},"cardio":true,"sport":"ride","start":)" +
        QByteArray::number(qlonglong(start)) + R"(,"active":60000,"meters":5000,"climb":12,"sets":0,"grams":0,"title":"Loop","note":"","splits":[320000],)"
        R"("route":"","lines":[],"muscles":{},"claps":2,"clapped":false,"comments":1)" + more + "}";
}

void pass(int ms) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

template <typename Until>
void wait(Until until) {
    QElapsedTimer clock;
    clock.start();
    while (!until() && clock.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    REQUIRE(until());
}

const QString DAY = "2026-12-24";

struct Setup {
    QTemporaryDir dir;
    GymStore gym{dir.filePath("gym.db")};
    FixStore runs{dir.filePath("runs.db")};
    Server server;
    QString path = dir.filePath("friends.json");
    std::unique_ptr<Account> account;
    std::unique_ptr<Friends> friends;
    int changes = 0;

    explicit Setup(bool named = true, int firstWait = 10) {
        server.usual["GET /v1/me"] = {200, QByteArray(R"({"id":1,"name":")") + (named ? "Ada" : "") + R"(","code":"ACDEFGHJ","email":"a@example.com","premium":false})"};
        server.usual["GET /v1/friends"] = {200, R"({"friends":[{"id":2,"name":"Bo"},{"id":3,"name":"Cy"}]})"};
        server.usual["GET /v1/feed"] = {200, R"({"sessions":[)" + session("bo-1", 2, 2000) + "," + session("bo-0", 2, 1000) + R"(],"more":false})"};
        server.usual["GET /v1/boards"] = {200, R"({"boards":{"time":[{"who":{"id":2,"name":"Bo"},"value":5000},{"who":{"id":1,"name":"Ada"},"value":100}],)"
                                               R"("distance":[],"lifted":[],"sessions":[],"self":[]}})"};
        server.usual["GET /v1/challenges"] = {200, R"({"challenges":[{"id":7,"title":"May","measure":"lifted","start":1,"end":2,"mine":false,"joined":false,"standings":[]}]})"};
        server.usual["GET /v1/plans"] = {200, R"({"plans":[{"id":9,"who":{"id":2,"name":"Bo"},"title":"Legs","at":null,"cardio":false,"sport":"run","meters":0,)"
                                              R"("exercises":[{"name":"Barbell Squat","sets":5}],"going":[],"me":false}]})"};
        server.usual["GET /v1/sessions/bo-1/comments"] = {200, R"({"comments":[{"id":40,"who":{"id":2,"name":"Bo"},"text":"Hot","at":5}]})"};
        server.usual["POST /v1/sessions/bo-1/comments"] = {200, R"({"id":41,"at":6})"};
        signIn("a@example.com");
        start(firstWait);
    }
    void signIn(const QByteArray& email) {
        QFile file(dir.filePath("account.json"));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(R"({"token":"secret-token","email":")" + email + R"(","premium":false})");
    }
    void start(int firstWait = 10) {
        friends.reset();
        account = std::make_unique<Account>(dir.filePath("account.json"), server.url());
        friends = std::make_unique<Friends>(*account, runs, gym, path, firstWait);
        QObject::connect(friends.get(), &Friends::changed, friends.get(), [this] { ++changes; });
    }
    void refresh() {
        friends->refresh();
        wait([this] { return !friends->busy(); });
    }
    /// Loaded, and nothing asked since.
    void loaded() {
        refresh();
        server.all.clear();
    }
    void offline() { server.tcp.close(); }
    void online() { server.listen(); }
    void train() {
        gym.save(DAY, 1, 1, {80'000, 8}, 1'766'570'000'000);
        gym.save(DAY, 1, 2, {80'000, 7}, 1'766'570'600'000);
    }
};

QString firstClaps(const Friends& friends) {
    const SharedSession one = friends.feed().at(0);
    return QStringLiteral("%1 %2").arg(one.claps).arg(one.clapped ? "mine" : "");
}

}  // namespace

TEST_CASE("everything seen last shows at once without a connection") {
    Setup setup;
    CHECK(setup.friends->feed().empty());
    setup.refresh();
    CHECK(setup.friends->problem().isEmpty());
    setup.friends->loadComments("bo-1");
    wait([&] { return !setup.friends->busy(); });
    CHECK_FALSE(setup.server.tokens.contains("no"));
    setup.offline();
    setup.start();
    const Friends& friends = *setup.friends;
    CHECK(friends.signedIn());
    CHECK(friends.name() == "Ada");
    CHECK(friends.code() == "ACDEFGHJ");
    CHECK(friends.friends() == std::vector<Friend>{{2, "Bo"}, {3, "Cy"}});
    REQUIRE(friends.feed().size() == 2);
    CHECK(friends.feed()[0].uid == "bo-1");
    CHECK(friends.feed()[0].sport == Sport::Ride);
    CHECK(friends.feed()[0].splits == std::vector<std::int64_t>{320'000});
    REQUIRE(friends.board(Measure::Time).size() == 2);
    CHECK(friends.board(Measure::Time)[1].who == Friend{1, "Ada", true});
    CHECK(friends.board(Measure::Self).empty());
    REQUIRE(friends.challenges().size() == 1);
    CHECK(friends.challenges()[0].measure == Measure::Lifted);
    REQUIRE(friends.plans().size() == 1);
    CHECK(friends.plans()[0].exercises == std::vector<PlannedExercise>{{"Barbell Squat", 5}});
    CHECK_FALSE(friends.plans()[0].atMs);
    REQUIRE(friends.comments("bo-1").size() == 1);
    CHECK(friends.comments("bo-1")[0].text == "Hot");
    CHECK(friends.problem().isEmpty());
    setup.refresh();
    CHECK(friends.problem() == "No connection. Showing what was here last.");
    CHECK(friends.feed().size() == 2);
    setup.online();
    setup.refresh();
    CHECK(friends.problem().isEmpty());
    CHECK((QFile::permissions(setup.path) & (QFile::ReadGroup | QFile::ReadOther)) == 0);
}

TEST_CASE("one part that fails or makes no sense leaves the rest and what was there") {
    Setup setup;
    setup.loaded();
    setup.server.usual["GET /v1/friends"] = {500, "oops"};
    setup.server.usual["GET /v1/feed"] = {200, "<html>Sign in to the hotel</html>"};
    setup.server.usual["GET /v1/boards"] = {200, R"({"boards":[1,2]})"};
    setup.server.usual["GET /v1/plans"] = {200, R"({"plans":[null,5,{"id":"x"},{"id":3,"who":{"id":2,"name":"Bo"},"at":"soon","exercises":{}}]})"};
    setup.server.usual["GET /v1/me"] = {200, R"({"id":1,"name":"Ada B","code":"ACDEFGHK"})"};
    setup.friends->refresh();
    setup.friends->refresh();
    CHECK(setup.friends->busy());
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.server.count("GET /v1/feed") == 1);
    CHECK(setup.server.all.size() == 7);
    CHECK(setup.friends->name() == "Ada B");
    CHECK(setup.friends->friends().size() == 2);
    CHECK(setup.friends->feed().size() == 2);
    CHECK(setup.friends->board(Measure::Time).size() == 2);
    REQUIRE(setup.friends->plans().size() == 1);
    CHECK(setup.friends->plans()[0].id == 3);
    CHECK(setup.friends->problem().contains("server has a problem"));
}

TEST_CASE("a broken, older or foreign file counts as empty") {
    Setup setup;
    setup.loaded();
    QFile file(setup.path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QByteArray good = file.readAll();
    file.close();
    const auto with = [&](const QByteArray& text) {
        setup.friends.reset();
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
        file.close();
        setup.start();
        return setup.friends->feed().size() + setup.friends->friends().size();
    };
    CHECK(with(good) == 4);
    CHECK(with(good.left(good.size() / 2)) == 0);
    CHECK(with("") == 0);
    CHECK(with(QByteArray(good).replace("\"version\":1", "\"version\":0")) == 0);
    CHECK(with(QByteArray(good).replace("a@example.com", "b@example.com")) == 0);
    CHECK(with(R"({"version":1,"account":"a@example.com","seen":{"feed":7,"boards":[],"shared":3},"waiting":[{"act":99},{"act":-1},4]})") == 0);
    CHECK(setup.friends->name().isEmpty());
}

TEST_CASE("signing out, here or by the server, clears everything") {
    Setup setup;
    setup.loaded();
    setup.offline();
    setup.friends->clap("bo-1", true);
    SECTION("here") { setup.account->signOut(); }
    SECTION("by the server") {
        setup.online();
        setup.server.usual["GET /v1/me"] = {401, R"({"error":"session"})"};
        setup.friends->refresh();
        wait([&] { return !setup.account->signedIn(); });
    }
    CHECK_FALSE(setup.friends->signedIn());
    CHECK_FALSE(setup.friends->busy());
    CHECK(setup.friends->feed().empty());
    CHECK(setup.friends->name().isEmpty());
    CHECK_FALSE(QFile::exists(setup.path));
    pass(60);
    CHECK(setup.friends->feed().empty());
    CHECK_FALSE(QFile::exists(setup.path));
}

TEST_CASE("another account does not see the first one's friends") {
    Setup setup;
    setup.loaded();
    setup.account->signOut();
    setup.server.usual["POST /v1/session"] = {200, R"({"token":"secret-token","email":"b@example.com","premium":false})"};
    setup.server.usual["GET /v1/friends"] = {200, R"({"friends":[]})"};
    std::optional<bool> loadingAndEmpty;
    QObject::connect(setup.friends.get(), &Friends::changed, setup.friends.get(), [&] {
        if (setup.friends->signedIn() && !loadingAndEmpty) loadingAndEmpty = setup.friends->busy() && setup.friends->feed().empty();
    });
    setup.account->signIn("123456");
    wait([&] { return loadingAndEmpty.has_value(); });
    CHECK(*loadingAndEmpty);
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.friends->friends().empty());
    CHECK(setup.friends->name() == "Ada");
}

TEST_CASE("a clap shows at once, is sent, and on and off again is nothing") {
    Setup setup;
    setup.loaded();
    setup.friends->clap("bo-1", true);
    CHECK(firstClaps(*setup.friends) == "3 mine");
    wait([&] { return !setup.server.changes().isEmpty(); });
    pass(20);
    CHECK(setup.server.changes() == QStringList{"PUT /v1/sessions/bo-1/clap"});
    CHECK(firstClaps(*setup.friends) == "3 mine");
    setup.offline();
    setup.start();
    CHECK(firstClaps(*setup.friends) == "3 mine");
    setup.server.all.clear();
    setup.friends->clap("bo-0", true);
    setup.friends->clap("bo-0", false);
    setup.friends->clap("bo-1", true);
    pass(15);
    setup.online();
    pass(60);
    CHECK(firstClaps(*setup.friends) == "3 mine");
    // The first try may have arrived for all this phone knows, so the last word goes out.
    CHECK(setup.server.changes() == QStringList{"DELETE /v1/sessions/bo-0/clap"});
}

TEST_CASE("actions behind one on its way settle to the last word") {
    Setup setup;
    setup.loaded();
    setup.server.once["PUT /v1/sessions/bo-1/clap"] = {{204, "", false, 40}};
    setup.friends->clap("bo-1", true);
    pass(10);
    setup.friends->clap("bo-0", true);
    setup.friends->clap("bo-0", false);
    setup.friends->clap("bo-1", false);
    setup.friends->clap("bo-1", true);
    setup.friends->clap("bo-1", false);
    CHECK(firstClaps(*setup.friends) == "2 ");
    wait([&] { return setup.server.changes().size() == 2; });
    pass(30);
    CHECK(setup.server.changes() == QStringList{"PUT /v1/sessions/bo-1/clap", "DELETE /v1/sessions/bo-1/clap"});
    CHECK(firstClaps(*setup.friends) == "2 ");
}

TEST_CASE("what the server refuses is undone and explained") {
    Setup setup;
    setup.loaded();
    setup.server.once["PUT /v1/sessions/bo-1/clap"] = {{400, R"({"error":"body"})"}};
    setup.friends->clap("bo-1", true);
    wait([&] { return !setup.friends->problem().isEmpty(); });
    CHECK(firstClaps(*setup.friends) == "2 ");
    setup.server.once["PUT /v1/sessions/bo-1/clap"] = {{404, R"({"error":"gone"})"}};
    setup.friends->clap("bo-1", true);
    CHECK(setup.friends->problem().isEmpty());
    wait([&] { return !setup.friends->problem().isEmpty(); });
    CHECK(setup.friends->problem() == "That session is no longer shared.");
    CHECK(setup.friends->feed().size() == 1);
    pass(40);
    CHECK(setup.server.count("PUT /v1/sessions/bo-1/clap") == 2);
}

TEST_CASE("server trouble is tried again in order per session, without holding up the others") {
    Setup setup;
    setup.loaded();
    setup.server.once["PUT /v1/sessions/bo-1/clap"] = {{500, ""}, {503, ""}};
    setup.friends->clap("bo-1", true);
    setup.friends->comment("bo-1", "Nice");
    setup.friends->clap("bo-0", true);
    wait([&] { return setup.server.changes().size() == 5; });
    CHECK(setup.server.changes() == QStringList{"PUT /v1/sessions/bo-1/clap", "PUT /v1/sessions/bo-0/clap", "PUT /v1/sessions/bo-1/clap",
                                                "PUT /v1/sessions/bo-1/clap", "POST /v1/sessions/bo-1/comments"});
}

TEST_CASE("many at once go out one after another, not in a flood") {
    Setup setup(true, 200);
    setup.loaded();
    for (int i = 0; i < 26; ++i) setup.friends->joinPlan(100 + i, true);
    wait([&] { return setup.server.changes().size() >= 20; });
    pass(10);
    CHECK(setup.server.changes().size() < 24);
    wait([&] { return setup.server.changes().size() == 26; });
}

TEST_CASE("too much at once holds everything for a while") {
    Setup setup(true, 2);
    setup.loaded();
    setup.server.once["PUT /v1/sessions/bo-1/clap"] = {{429, R"({"error":"wait"})"}};
    setup.friends->clap("bo-1", true);
    setup.friends->clap("bo-0", true);
    pass(35);
    setup.friends->refresh();
    CHECK(setup.server.changes().size() == 1);
    wait([&] { return setup.server.changes().size() == 3; });
    CHECK(firstClaps(*setup.friends) == "3 mine");
}

TEST_CASE("a day is shared offline, waits through a restart and is sent once") {
    Setup setup;
    setup.loaded();
    setup.train();
    const QString uid = setup.gym.uid(DAY);
    setup.offline();
    CHECK(setup.friends->state(uid) == ShareState::Private);
    setup.friends->shareDay(DAY);
    CHECK(setup.friends->state(uid) == ShareState::Waiting);
    setup.gym.save(DAY, 1, 3, {80'000, 6}, 1'766'571'200'000);
    setup.friends->shareDay(DAY);
    REQUIRE(setup.friends->feed().size() == 3);
    CHECK(setup.friends->feed()[0].uid == uid);
    CHECK(setup.friends->feed()[0].who == Friend{1, "Ada", true});
    SECTION("closed at once") {}
    SECTION("closed after a try") { pass(30); }
    setup.start();
    CHECK(setup.friends->state(uid) == ShareState::Waiting);
    CHECK(setup.friends->feed().size() == 3);
    pass(30);
    setup.online();
    wait([&] { return setup.friends->state(uid) == ShareState::Shared; });
    CHECK(setup.server.changes() == QStringList{"PUT /v1/sessions/" + uid});
    CHECK(setup.server.last("PUT /v1/sessions/" + uid)["sets"] == 3);
    setup.start();
    CHECK(setup.friends->state(uid) == ShareState::Shared);
    setup.offline();
    setup.friends->shareDay(DAY);
    setup.friends->unshare(uid);
    CHECK(setup.friends->state(uid) == ShareState::Private);
    CHECK(setup.friends->feed().size() == 2);
    setup.server.all.clear();
    pass(15);
    setup.online();
    wait([&] { return !setup.server.changes().isEmpty(); });
    pass(30);
    CHECK(setup.server.changes() == QStringList{"DELETE /v1/sessions/" + uid});
}

TEST_CASE("a share says what was done in the gym, and no more") {
    Setup setup;
    setup.loaded();
    const std::int64_t squat = setup.gym.exercise("Barbell Squat");
    const std::int64_t pullUp = setup.gym.exercise("Pull Up");
    const std::int64_t plank = setup.gym.addExercise(1, "Plank");
    const std::int64_t start = 1'766'570'000'000;
    setup.gym.save(DAY, squat, 1, {40'000, 10, {}, SetKind::WarmUp}, start);
    setup.gym.save(DAY, squat, 2, {82'500, 8}, start + 1);
    setup.gym.save(DAY, squat, 3, {82'500, 8}, start + 2);
    setup.gym.save(DAY, squat, 4, {75'000, 7, {}, SetKind::Drop}, start + 3);
    setup.gym.save(DAY, squat, 5, {75'000, {}}, start + 4);
    setup.gym.save(DAY, pullUp, 1, {{}, 12}, start + 5);
    setup.gym.save(DAY, pullUp, 2, {{}, 10}, start + 6);
    setup.gym.save(DAY, plank, 1, {{}, {}, 45}, start + 7);
    setup.gym.save(DAY, plank, 2, {{}, {}, 100}, start + 600'000);
    setup.friends->shareDay(DAY);
    const QString what = "PUT /v1/sessions/" + setup.gym.uid(DAY);
    wait([&] { return setup.server.count(what) == 1; });
    const QJsonObject body = setup.server.last(what);
    CHECK(body.keys().size() == 14);
    CHECK(body["cardio"] == false);
    CHECK(body["start"].toInteger() == start);
    CHECK(body["active"] == 600'000);
    CHECK(body["sets"] == 7);
    CHECK(body["grams"] == 82'500 * 16 + 75'000 * 7);
    CHECK(body["route"] == "");
    CHECK(body["title"] == "My workout");
    const QJsonArray lines = body["lines"].toArray();
    REQUIRE(lines.size() == 3);
    CHECK(lines[0]["exercise"] == "Barbell Squat");
    CHECK(lines[0]["sets"].toString() == QStringLiteral("82.5 kg × 8, 8 · 75 kg × 7"));
    CHECK(lines[1]["sets"].toString() == "12, 10");
    CHECK(lines[2]["sets"].toString() == "0:45, 1:40");
    CHECK(body["muscles"].toObject()[QString::number(int(Muscle::Quads))] == 3);
    const LibraryExercise* known = findExercise("Barbell Squat");
    REQUIRE_FALSE(known->assisting.empty());
    CHECK(setup.friends->feed()[0].muscles.at(known->assisting.front()) >= 1.5);
    setup.gym.setDetails(DAY, "Heavy", "Slept\r\nbadly\t");
    setup.friends->shareDay(DAY);
    wait([&] { return setup.server.count(what) == 2; });
    CHECK(setup.server.last(what)["title"] == "Heavy");
    CHECK(setup.server.last(what)["note"] == "Slept\nbadly");
}

TEST_CASE("a day without sets is not shared, and one emptied is taken back") {
    Setup setup;
    setup.loaded();
    setup.friends->shareDay(DAY);
    CHECK(setup.friends->state(setup.gym.uid(DAY)) == ShareState::Private);
    setup.train();
    setup.friends->shareDay(DAY);
    wait([&] { return setup.friends->state(setup.gym.uid(DAY)) == ShareState::Shared; });
    setup.gym.save(DAY, 1, 1, {});
    setup.gym.save(DAY, 1, 2, {});
    setup.friends->shareDay(DAY);
    CHECK(setup.friends->state(setup.gym.uid(DAY)) == ShareState::Private);
    wait([&] { return setup.server.changes().last().startsWith("DELETE"); });
}

namespace {

constexpr double METER = 1 / 111'195.0;

/// Out and back along the equator in open sea, five metres a second, past the start again on the way when asked.
std::vector<Fix> outAndBack(std::int64_t start, double meters, int times = 1) {
    std::vector<Fix> all;
    for (int lap = 0; lap < times; ++lap)
        for (double at = 0; at <= 2 * meters; at += 5) {
            const double east = at <= meters ? at : 2 * meters - at;
            all.push_back({.timeMs = start + static_cast<std::int64_t>(all.size()) * 1000, .lat = 0.02 + (at > meters ? 20 * METER : 0),
                           .lon = 0.03 + east * METER, .accuracy = 5, .altitude = 3, .speed = 5});
        }
    return all;
}

double nearestTo(const Fix& place, const QJsonObject& body) {
    double nearest = 1e9;
    for (const auto& line : decodeLines(body["route"].toString().toStdString()))
        for (const Fix& fix : line) nearest = std::min(nearest, metersBetween(place, fix));
    return nearest;
}

}  // namespace

TEST_CASE("a shared run leaves out both ends, also where it passes them again") {
    Setup setup;
    setup.loaded();
    const std::int64_t start = 1'766'500'000'000;
    const std::vector<Fix> fixes = outAndBack(start, 1500, 2);
    const std::int64_t id = setup.runs.add({.startMs = start, .sport = Sport::Ride, .title = " Sea ", .note = "Warm", .uid = "run-uid-0000000001"}, fixes);
    setup.friends->shareRun(id);
    const QString what = "PUT /v1/sessions/run-uid-0000000001";
    wait([&] { return setup.server.count(what) == 1; });
    const QJsonObject body = setup.server.last(what);
    CHECK(body.keys().size() == 14);
    CHECK(body["sport"] == "ride");
    CHECK(body["title"] == "Sea");
    CHECK(body["note"] == "Warm");
    CHECK(body["start"].toInteger() == start);
    CHECK(body["meters"].toDouble() > 5900);
    CHECK(body["splits"].toArray().size() == 6);
    const Lines route = decodeLines(body["route"].toString().toStdString());
    REQUIRE(route.size() == 2);
    CHECK(nearestTo(fixes.front(), body) >= 200);
    CHECK(nearestTo(fixes.back(), body) >= 200);
    CHECK(nearestTo(fixes.front(), body) < 215);
    std::size_t points = 0;
    for (const auto& line : route) points += line.size();
    CHECK(points <= 500);

    CHECK(setup.friends->homeCut() == 200);
    setup.changes = 0;
    setup.friends->setHomeCut(600);
    CHECK(setup.changes == 1);
    wait([&] { return setup.server.count(what) == 2; });
    CHECK(nearestTo(fixes.front(), setup.server.last(what)) >= 600);
    CHECK(setup.gym.setting("friends_home_cut", 0) == 600);
    setup.friends->setHomeCut(5000);
    wait([&] { return setup.server.count(what) == 3; });
    CHECK(setup.server.last(what)["route"] == "");
    CHECK(setup.server.last(what)["meters"].toDouble() > 5900);
    setup.friends->setHomeCut(0);
    wait([&] { return setup.server.count(what) == 4; });
    CHECK(nearestTo(fixes.front(), setup.server.last(what)) < 5);
}

TEST_CASE("the door stays hidden when the run was paused or vague near it") {
    Setup setup;
    setup.loaded();
    const std::int64_t start = 1'766'500'000'000;
    std::vector<Fix> fixes = outAndBack(start, 1500);
    // Measured from 400 m out until 300 m before the end; the way to and from the door is only in the raw points.
    for (std::size_t i = 0; i < 80; ++i) fixes[i].accuracy = 900;
    const std::vector<Pause> pauses{{fixes[fixes.size() - 60].timeMs, fixes.back().timeMs + 1}};
    const std::int64_t id = setup.runs.add({.startMs = start, .uid = "run-uid-0000000002"}, fixes, pauses);
    setup.friends->setHomeCut(500);
    setup.friends->shareRun(id);
    const QString what = "PUT /v1/sessions/run-uid-0000000002";
    wait([&] { return setup.server.count(what) == 1; });
    CHECK(nearestTo(fixes.front(), setup.server.last(what)) >= 500);
    CHECK(nearestTo(fixes.back(), setup.server.last(what)) >= 500);
    CHECK_FALSE(decodeLines(setup.server.last(what)["route"].toString().toStdString()).empty());
}

TEST_CASE("changing the cut before a run was sent sends only the new one") {
    Setup setup;
    setup.loaded();
    setup.offline();
    const std::vector<Fix> fixes = outAndBack(1'766'500'000'000, 1500);
    setup.friends->shareRun(setup.runs.add({.startMs = 1'766'500'000'000, .uid = "run-uid-0000000003"}, fixes));
    setup.runs.add({.startMs = 1'766'600'000'000, .uid = "run-uid-0000000004"}, outAndBack(1'766'600'000'000, 500));
    setup.friends->setHomeCut(700);
    pass(15);
    setup.online();
    const QString what = "PUT /v1/sessions/run-uid-0000000003";
    wait([&] { return setup.friends->state("run-uid-0000000003") == ShareState::Shared; });
    CHECK(setup.server.changes() == QStringList{what});
    CHECK(nearestTo(fixes.front(), setup.server.last(what)) >= 700);
    CHECK(setup.friends->state("run-uid-0000000004") == ShareState::Private);
}

TEST_CASE("a comment whose answer was lost is not written twice") {
    Setup setup;
    setup.loaded();
    setup.server.once["POST /v1/sessions/bo-1/comments"] = {{200, "", true}};
    setup.friends->comment("bo-1", " Hot ");
    REQUIRE(setup.friends->comments("bo-1").size() == 1);
    CHECK(setup.friends->comments("bo-1")[0].who.me);
    CHECK(setup.friends->feed()[0].comments == 2);
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    SECTION("it had arrived") {
        setup.server.usual["GET /v1/sessions/bo-1/comments"].body =
            R"({"comments":[{"id":40,"who":{"id":2,"name":"Bo"},"text":"Hot","at":)" + QByteArray::number(now) +
            R"(},{"id":44,"who":{"id":1,"name":"Ada"},"text":"Hot","at":)" + QByteArray::number(now) + "}]}";
        wait([&] { return setup.friends->comments("bo-1")[0].id > 0; });
        CHECK(setup.friends->comments("bo-1")[0].id == 44);
        CHECK(setup.server.changes().size() == 1);
    }
    SECTION("it had not") {
        wait([&] { return setup.friends->comments("bo-1")[0].id > 0; });
        CHECK(setup.friends->comments("bo-1")[0].id == 41);
        CHECK(setup.server.changes().size() == 2);
    }
    CHECK(setup.friends->feed()[0].comments == 2);
}

TEST_CASE("comments load when asked for, and are removed at once") {
    Setup setup;
    setup.loaded();
    QStringList told;
    QObject::connect(setup.friends.get(), &Friends::commentsChanged, setup.friends.get(), [&](const QString& uid) { told << uid; });
    setup.friends->loadComments("bo-1");
    setup.friends->loadComments("bo-1");
    wait([&] { return !told.isEmpty(); });
    CHECK(setup.server.all.size() == 1);
    setup.friends->comment("bo-1", "First");
    wait([&] { return setup.friends->comments("bo-1").back().id == 41; });
    setup.friends->removeComment("bo-1", 41);
    CHECK(setup.friends->comments("bo-1").size() == 1);
    CHECK(setup.friends->feed()[0].comments == 1);
    wait([&] { return setup.server.count("DELETE /v1/comments/41") == 1; });
    pass(20);
    setup.server.all.clear();
    // Removed while still on its way: it is removed there too.
    setup.server.once["POST /v1/sessions/bo-1/comments"] = {{200, R"({"id":50,"at":6})", false, 30}};
    setup.friends->comment("bo-1", "Second");
    pass(10);
    setup.friends->removeComment("bo-1", setup.friends->comments("bo-1").back().id);
    CHECK(setup.friends->comments("bo-1").size() == 1);
    // Removed before it was sent: never sent.
    setup.friends->comment("bo-1", "Third");
    setup.friends->removeComment("bo-1", setup.friends->comments("bo-1").back().id);
    wait([&] { return setup.server.changes().size() == 2; });
    pass(20);
    CHECK(setup.server.changes() == QStringList{"POST /v1/sessions/bo-1/comments", "DELETE /v1/comments/50"});
    CHECK(setup.friends->comments("bo-1").size() == 1);
    setup.friends->comment("bo-1", "  ");
    CHECK(setup.friends->comments("bo-1").size() == 1);
    setup.friends->comment("bo-1", QString(501, 'a'));
    CHECK(setup.friends->problem().contains("too long"));
    setup.server.usual["GET /v1/sessions/bo-1/comments"] = {404, R"({"error":"gone"})"};
    setup.friends->loadComments("bo-1");
    wait([&] { return setup.friends->feed().size() == 1; });
}

TEST_CASE("a code is read however it is typed, and a wrong one is explained") {
    Setup setup;
    setup.loaded();
    setup.server.usual["POST /v1/friends"] = {200, R"({"friend":{"id":5,"name":"Al"}})"};
    setup.server.usual["GET /v1/friends"] = {200, R"({"friends":[{"id":5,"name":"Al"},{"id":2,"name":"Bo"},{"id":3,"name":"Cy"}]})"};
    setup.friends->add(" acde-fgh k ");
    setup.friends->add("ACDEFGHK");
    wait([&] { return !setup.server.changes().isEmpty(); });
    CHECK(setup.server.last("POST /v1/friends")["code"] == "ACDEFGHK");
    wait([&] { return setup.friends->friends().size() == 3; });
    CHECK(setup.friends->friends()[0].name == "Al");
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.server.count("GET /v1/feed") == 1);
    CHECK(setup.server.changes().size() == 1);
    setup.friends->add("acdefghj");
    CHECK(setup.friends->problem().contains("your own code"));
    setup.friends->add("acd");
    CHECK(setup.friends->problem().contains("8 letters"));
    CHECK(setup.server.changes().size() == 1);
    const auto fails = [&](int status, const char* body) {
        setup.server.once["POST /v1/friends"] = {{status, body}};
        setup.friends->add("ACDEFGHM");
        CHECK(setup.friends->problem().isEmpty());
        wait([&] { return !setup.friends->busy(); });
        return setup.friends->problem();
    };
    CHECK(fails(404, R"({"error":"code"})").contains("Nobody has that code"));
    CHECK(fails(409, R"({"error":"full"})").contains("100"));
    CHECK(fails(429, R"({"error":"wait"})").contains("Wait an hour"));
    CHECK(fails(500, "").contains("server"));
    setup.offline();
    CHECK(fails(0, "").contains("No connection"));
}

TEST_CASE("a name is needed first, and goes out before what needs it") {
    Setup setup(false);
    setup.server.usual["GET /v1/me"].body.replace("ACDEFGHJ", "");
    setup.loaded();
    setup.train();
    setup.server.usual["GET /v1/me"].body.replace(R"("name":"","code":"")", R"("name":"Ada L","code":"ACDEFGHJ")");
    const QString uid = setup.gym.uid(DAY);
    CHECK(setup.friends->name().isEmpty());
    setup.friends->add("ACDEFGHK");
    CHECK(setup.friends->problem().contains("Choose a name first"));
    setup.friends->shareDay(DAY);
    CHECK(setup.friends->problem().contains("Choose a name first"));
    CHECK(setup.friends->state(uid) == ShareState::Private);
    setup.friends->setName("  ");
    CHECK(setup.friends->problem().contains("1 to 30"));
    setup.friends->setName(QString(31, 'x'));
    CHECK(setup.friends->problem().contains("1 to 30"));
    CHECK(setup.server.all.empty());
    setup.server.once["PUT /v1/me"] = {{500, ""}};
    setup.friends->setName(" Ada  L ");
    CHECK(setup.friends->name() == "Ada L");
    setup.friends->shareDay(DAY);
    wait([&] { return setup.friends->state(uid) == ShareState::Shared; });
    CHECK(setup.server.changes() == QStringList{"PUT /v1/me", "PUT /v1/me", "PUT /v1/sessions/" + uid});
    CHECK(setup.server.last("PUT /v1/me")["name"] == "Ada L");
    wait([&] { return setup.friends->code() == "ACDEFGHJ"; });
    setup.server.once["PUT /v1/me"] = {{400, R"({"error":"body"})"}};
    setup.friends->setName("Bad");
    wait([&] { return !setup.friends->problem().isEmpty(); });
    CHECK(setup.friends->name() == "Ada L");
    CHECK(setup.friends->feed()[0].who.name == "Ada L");
}

TEST_CASE("a new code replaces the old one") {
    Setup setup;
    setup.loaded();
    setup.server.usual["POST /v1/me/code"] = {200, R"({"code":"ACDEFGHP"})"};
    setup.server.usual["GET /v1/me"].body.replace("ACDEFGHJ", "ACDEFGHP");
    setup.friends->renewCode();
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.friends->code() == "ACDEFGHP");
}

TEST_CASE("a removed friend and all of theirs goes at once") {
    Setup setup;
    setup.loaded();
    setup.offline();
    setup.friends->remove(2);
    CHECK(setup.friends->friends().size() == 1);
    CHECK(setup.friends->feed().empty());
    CHECK(setup.friends->plans().empty());
    CHECK(setup.friends->board(Measure::Time).size() == 1);
    setup.server.once["DELETE /v1/friends/2"] = {{404, R"({"error":"gone"})"}};
    setup.server.usual["GET /v1/me"].body.replace("ACDEFGHJ", "ACDEFGHP");
    setup.online();
    wait([&] { return setup.friends->code() == "ACDEFGHP"; });
    CHECK(setup.server.count("DELETE /v1/friends/2") == 1);
    CHECK(setup.friends->friends().size() == 1);
    CHECK(setup.friends->problem().isEmpty());
}

TEST_CASE("the feed goes on where it stopped, without holes or repeats") {
    Setup setup;
    setup.server.usual["GET /v1/feed"].body = R"({"sessions":[)" + session("bo-9", 2, 9000) + "," + session("bo-8", 2, 8000) + R"(],"more":true})";
    setup.server.usual["GET /v1/feed?before=8000"] = {200, R"({"sessions":[)" + session("bo-8", 2, 8000) + "," + session("bo-7", 2, 7000) + R"(],"more":false})"};
    setup.loaded();
    CHECK(setup.friends->hasMore());
    setup.friends->loadMore();
    setup.friends->loadMore();
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.server.all.size() == 1);
    CHECK(setup.friends->feed().size() == 3);
    CHECK_FALSE(setup.friends->hasMore());
    setup.friends->loadMore();
    CHECK_FALSE(setup.friends->busy());
    setup.refresh();
    CHECK(setup.friends->feed().size() == 3);
    CHECK_FALSE(setup.friends->hasMore());
    // So many new ones that the first page no longer reaches what was here.
    setup.server.usual["GET /v1/feed"].body = R"({"sessions":[)" + session("bo-12", 2, 12000) + "," + session("bo-11", 2, 11000) + R"(],"more":true})";
    setup.refresh();
    CHECK(setup.friends->feed().size() == 2);
    CHECK(setup.friends->hasMore());
}

TEST_CASE("sessions of mine are known as shared from the feed, and gone when another phone took them back") {
    Setup setup;
    const QByteArray before = setup.server.usual["GET /v1/feed"].body;
    setup.server.usual["GET /v1/feed"].body = R"({"sessions":[)" + session("mine-1", 1, 3000) + "," + session("bo-1", 2, 2000) + R"(],"more":false})";
    setup.server.mine["mine-1"] = 3000;
    setup.loaded();
    CHECK(setup.friends->state("mine-1") == ShareState::Shared);
    CHECK(setup.friends->feed()[0].who == Friend{1, "Ada", true});
    CHECK(setup.friends->state("bo-1") == ShareState::Private);
    setup.server.usual["GET /v1/feed"].body = before;
    setup.server.mine.clear();
    setup.refresh();
    CHECK(setup.friends->state("mine-1") == ShareState::Private);
}

TEST_CASE("an answer from before a clap arrived does not take the clap back") {
    Setup setup;
    setup.loaded();
    const Reply old = setup.server.usual["GET /v1/feed"];
    setup.server.once["GET /v1/feed"] = {{200, old.body, false, 60}};
    setup.server.usual["GET /v1/feed"].body.replace("\"claps\":2,\"clapped\":false", "\"claps\":3,\"clapped\":true");
    setup.friends->refresh();
    setup.friends->clap("bo-1", true);
    wait([&] { return !setup.friends->busy(); });
    CHECK(firstClaps(*setup.friends) == "3 mine");
    CHECK(setup.server.count("GET /v1/feed") == 2);
}

TEST_CASE("challenges and plans are made, joined and removed") {
    Setup setup;
    setup.loaded();
    setup.server.usual["POST /v1/challenges"] = {200, R"({"id":8})"};
    setup.server.usual["POST /v1/plans"] = {200, R"({"id":10})"};
    setup.friends->createChallenge(" ", Measure::Self, 10, 20);
    CHECK(setup.friends->problem() == "Give the challenge a name.");
    setup.friends->createChallenge("June", Measure::Self, 10, 20);
    setup.friends->createChallenge("June", Measure::Self, 10, 20);
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.server.count("POST /v1/challenges") == 1);
    CHECK(setup.server.count("GET /v1/challenges") == 1);
    CHECK(setup.server.last("POST /v1/challenges")["measure"] == "self");
    setup.friends->createPlan({.title = "Row", .cardio = true, .sport = Sport::Hike, .meters = 8000, .exercises = {{" ", 3}, {"Barbell Row", 3}}});
    wait([&] { return !setup.friends->busy(); });
    const QJsonObject plan = setup.server.last("POST /v1/plans");
    CHECK(plan.keys() == QStringList{"at", "cardio", "exercises", "meters", "sport", "title"});
    CHECK(plan["at"].isNull());
    CHECK(plan["exercises"].toArray().size() == 1);
    setup.friends->joinChallenge(7, true);
    CHECK(setup.friends->challenges()[0].joined);
    setup.friends->joinPlan(9, true);
    CHECK(setup.friends->plans()[0].imGoing);
    CHECK(setup.friends->plans()[0].going == std::vector<Friend>{{1, "Ada", true}});
    wait([&] { return setup.server.count("PUT /v1/challenges/7/me") + setup.server.count("PUT /v1/plans/9/me") == 2; });
    pass(20);
    setup.friends->removePlan(9);
    setup.friends->removeChallenge(7);
    CHECK(setup.friends->plans().empty());
    CHECK(setup.friends->challenges().empty());
    wait([&] { return setup.server.count("DELETE /v1/challenges/7") + setup.server.count("DELETE /v1/plans/9") == 2; });
    setup.server.once["POST /v1/challenges"] = {{400, R"({"error":"body"})"}};
    setup.friends->createChallenge("Old", Measure::Time, 10, 20);
    wait([&] { return !setup.friends->busy(); });
    CHECK(setup.friends->problem().contains("Check the dates"));
}

TEST_CASE("nothing is asked or kept while signed out, and settings stay") {
    Setup setup;
    setup.friends.reset();
    QFile::remove(setup.dir.filePath("account.json"));
    setup.start();
    setup.train();
    setup.friends->refresh();
    setup.friends->shareDay(DAY);
    setup.friends->clap("bo-1", true);
    setup.friends->comment("bo-1", "Hi");
    setup.friends->unshare("x");
    setup.friends->remove(2);
    setup.friends->setName("Ada");
    setup.friends->add("ACDEFGHK");
    setup.friends->loadMore();
    CHECK_FALSE(setup.friends->shareAll());
    setup.friends->setShareAll(true);
    setup.friends->setHomeCut(-5);
    pass(20);
    CHECK(setup.server.all.empty());
    CHECK_FALSE(QFile::exists(setup.path));
    setup.start();
    CHECK(setup.friends->shareAll());
    CHECK(setup.friends->homeCut() == 0);
}

TEST_CASE("catching up sends what was changed here and takes back what was deleted") {
    Setup setup;
    setup.loaded();
    setup.train();
    const std::int64_t start = 1'766'500'000'000;
    const std::int64_t id = setup.runs.add({.startMs = start, .title = "Sea", .uid = "run-uid-0000000001"}, outAndBack(start, 600));
    const QString run = "PUT /v1/sessions/run-uid-0000000001";
    const QString uid = setup.gym.uid(DAY);
    const QString day = "PUT /v1/sessions/" + uid;
    const auto catchesUp = [&](const QStringList& expected) {
        setup.server.all.clear();
        setup.changes = 0;
        setup.friends->catchUp();
        CHECK(setup.changes == (expected.isEmpty() ? 0 : 1));
        wait([&] { return setup.server.changes().size() >= expected.size(); });
        pass(30);
        CHECK(setup.server.changes() == expected);
    };
    catchesUp({});
    setup.friends->shareRun(id);
    setup.friends->shareDay(DAY);
    wait([&] { return setup.friends->state(uid) == ShareState::Shared; });
    pass(20);
    catchesUp({});

    setup.runs.setDetails(id, Sport::Walk, "Slow", "");
    catchesUp({run});
    CHECK(setup.server.last(run)["title"] == "Slow");
    catchesUp({});
    setup.gym.save(DAY, 1, 3, {80'000, 5});
    // Known after a restart too.
    setup.start();
    catchesUp({day});
    CHECK(setup.server.last(day)["sets"] == 3);
    setup.start();
    catchesUp({});

    SECTION("removed") {
        setup.runs.remove(id);
        setup.gym.removeDay(DAY);
        catchesUp({"DELETE /v1/sessions/" + uid, "DELETE /v1/sessions/run-uid-0000000001"});
        CHECK(setup.friends->state("run-uid-0000000001") == ShareState::Private);
        CHECK(setup.friends->state(uid) == ShareState::Private);
        catchesUp({});
    }
    SECTION("removed before it was sent") {
        setup.offline();
        setup.runs.setDetails(id, Sport::Run, "Late", "");
        setup.friends->catchUp();
        setup.runs.remove(id);
        setup.friends->catchUp();
        pass(15);
        setup.server.all.clear();
        setup.online();
        wait([&] { return !setup.server.changes().isEmpty(); });
        pass(30);
        CHECK(setup.server.changes() == QStringList{"DELETE /v1/sessions/run-uid-0000000001"});
    }
    SECTION("signed out") {
        setup.account->signOut();
        setup.runs.remove(id);
        setup.server.all.clear();
        setup.friends->catchUp();
        pass(30);
        CHECK(setup.server.changes().filter("sessions").isEmpty());
    }
}

TEST_CASE("sessions this phone does not have are never taken back") {
    Setup setup;
    setup.server.usual["GET /v1/feed"].body = R"({"sessions":[)" + session("run-uid-0000000001", 1, 3000) + "," + session("gym-uid-0000000001", 1, 2000) + R"(],"more":false})";
    setup.server.mine = {{"run-uid-0000000001", 3000}, {"gym-uid-0000000001", 2000}};
    setup.loaded();
    setup.friends->catchUp();
    pass(30);
    CHECK(setup.server.changes().isEmpty());
    // Restored from a backup later: known, but not sent for that.
    const std::int64_t id = setup.runs.add({.startMs = 3000, .uid = "run-uid-0000000001"}, outAndBack(3000, 600));
    setup.friends->catchUp();
    pass(30);
    CHECK(setup.server.changes().isEmpty());
    setup.runs.setDetails(id, Sport::Run, "Mine", "");
    setup.friends->catchUp();
    pass(30);
    CHECK(setup.server.changes() == QStringList{"PUT /v1/sessions/run-uid-0000000001"});
    CHECK(setup.friends->state("gym-uid-0000000001") == ShareState::Shared);
}

TEST_CASE("many changes at once are caught up with twenty at a time") {
    Setup setup;
    setup.loaded();
    QStringList days;
    for (int i = 0; i < 25; ++i) {
        days << QDate(2026, 11, 1).addDays(i).toString(Qt::ISODate);
        setup.gym.save(days.back(), 1, 1, {80'000, 8}, 1'766'570'000'000 + i * 86'400'000LL);
        setup.friends->shareDay(days.back());
    }
    wait([&] { return setup.friends->state(setup.gym.uid(days.back())) == ShareState::Shared; });
    pass(20);
    for (const QString& day : days) setup.gym.save(day, 1, 2, {80'000, 8});
    const auto next = [&] {
        setup.friends->catchUp();
        const auto waiting = [&] {
            return std::ranges::count_if(days, [&](const QString& day) { return setup.friends->state(setup.gym.uid(day)) == ShareState::Waiting; });
        };
        const auto queued = waiting();
        wait([&] { return waiting() == 0; });
        return queued;
    };
    CHECK(next() == 20);
    CHECK(next() == 5);
    CHECK(next() == 0);
}

TEST_CASE("after signing in again every session of mine is known, however far back") {
    Setup setup;
    const std::int64_t start = 1'766'500'000'000;
    const std::vector<Fix> fixes = outAndBack(start, 1500);
    const std::int64_t id = setup.runs.add({.startMs = start, .uid = "run-uid-0000000001"}, fixes);
    setup.runs.add({.startMs = start + 9'000'000, .uid = "run-uid-0000000002"}, outAndBack(start + 9'000'000, 600));
    // Not on the first page of the feed.
    setup.server.mine["run-uid-0000000001"] = start;
    const QString run = "/v1/sessions/run-uid-0000000001";
    CHECK(setup.friends->state("run-uid-0000000001") == ShareState::Unknown);
    SECTION("shown as shared") {
        setup.loaded();
        CHECK(setup.friends->state("run-uid-0000000001") == ShareState::Shared);
        CHECK(setup.friends->state("run-uid-0000000002") == ShareState::Private);
        setup.offline();
        setup.start();
        CHECK(setup.friends->state("run-uid-0000000002") == ShareState::Private);
    }
    SECTION("a larger cut chosen before that is known reaches it, and only it") {
        setup.friends->setHomeCut(500);
        setup.refresh();
        wait([&] { return !setup.server.changes().isEmpty(); });
        pass(30);
        CHECK(setup.server.changes() == QStringList{"PUT " + run});
        CHECK(nearestTo(fixes.front(), setup.server.last("PUT " + run)) >= 500);
        setup.server.all.clear();
        setup.refresh();
        pass(30);
        CHECK(setup.server.changes().isEmpty());
    }
    SECTION("one removed before that is known is taken back") {
        setup.runs.remove(id);
        setup.refresh();
        wait([&] { return !setup.server.changes().isEmpty(); });
        CHECK(setup.server.changes() == QStringList{"DELETE " + run});
    }
    SECTION("one whose taking back was lost with the sign-in") {
        setup.loaded();
        setup.offline();
        setup.friends->unshare("run-uid-0000000001");
        setup.account->signOut();
        setup.signIn("a@example.com");
        setup.online();
        setup.start();
        setup.refresh();
        wait([&] { return !setup.server.changes().isEmpty(); });
        CHECK(setup.server.changes() == QStringList{"DELETE " + run});
    }
}

TEST_CASE("sharing everything shares what just ended, but nothing that was taken back") {
    Setup setup;
    setup.loaded();
    setup.train();
    const std::int64_t start = 1'766'500'000'000;
    const std::int64_t id = setup.runs.add({.startMs = start, .uid = "run-uid-0000000001"}, outAndBack(start, 600));
    const QString uid = setup.gym.uid(DAY);
    setup.friends->dayEnded(DAY);
    setup.friends->runEnded(id);
    pass(30);
    CHECK(setup.server.changes().isEmpty());
    setup.friends->setShareAll(true);
    setup.friends->dayEnded(DAY);
    setup.friends->runEnded(id);
    wait([&] { return setup.server.mine.size() == 2; });
    setup.friends->unshare(uid);
    setup.friends->unshare("run-uid-0000000001");
    wait([&] { return setup.server.mine.empty(); });
    // Its last answer is still on its way.
    pass(30);
    setup.server.all.clear();
    setup.start();
    setup.gym.save(DAY, 1, 1, {80'000, 9});
    setup.friends->dayEnded(DAY);
    setup.friends->runEnded(id);
    setup.friends->catchUp();
    pass(30);
    CHECK(setup.server.changes() == QStringList());
    // By hand it counts again.
    setup.friends->shareDay(DAY);
    wait([&] { return setup.friends->state(uid) == ShareState::Shared; });
    setup.gym.save(DAY, 1, 2, {80'000, 9});
    setup.friends->dayEnded(DAY);
    wait([&] { return setup.server.count("PUT /v1/sessions/" + uid) == 2; });
}

TEST_CASE("a day with hours in between has no length, and help from a machine is no weight lifted") {
    Setup setup;
    setup.loaded();
    const std::int64_t workout = setup.gym.workouts().front().id;
    const std::int64_t helped = setup.gym.addExercise(workout, "Assisted Pull Up Machine");
    setup.gym.save(DAY, 1, 1, {80'000, 8}, 1'766'570'000'000);
    setup.gym.save(DAY, helped, 1, {40'000, 10}, 1'766'570'000'000 + 10 * 3'600'000LL);
    setup.friends->shareDay(DAY);
    const QString what = "PUT /v1/sessions/" + setup.gym.uid(DAY);
    wait([&] { return setup.server.count(what) == 1; });
    CHECK(setup.server.last(what)["active"] == 0);
    CHECK(setup.server.last(what)["grams"] == 640'000);
    CHECK(setup.server.last(what)["sets"] == 2);
}

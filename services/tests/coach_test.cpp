// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/coach.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>
#include <functional>

using namespace hermes;

namespace {

/// Answers every request with the same reply and keeps what was asked.
struct Server {
    QTcpServer tcp;
    QByteArray request;
    QByteArray status = "200 OK";
    QByteArray body;
    Server() {
        tcp.listen(QHostAddress::LocalHost);
        QObject::connect(&tcp, &QTcpServer::newConnection, &tcp, [this] {
            QTcpSocket* socket = tcp.nextPendingConnection();
            request.clear();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                request += socket->readAll();
                const qsizetype head = request.indexOf("\r\n\r\n");
                const qsizetype at = request.toLower().indexOf("content-length: ");
                if (head < 0 || request.size() < head + 4 + request.mid(at + 16, request.indexOf('\r', at) - at - 16).toInt()) return;
                socket->write("HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) +
                              "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(tcp.serverPort())); }
    QJsonObject sent() const { return QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object(); }
    void answer(const QByteArray& text) {
        status = "200 OK";
        body = text;
    }
};

struct Setup {
    QTemporaryDir dir;
    GymStore store{dir.filePath("gym.db")};
    Server server;
    QString file = dir.filePath("account.json");
    Account account{file, server.url()};
    Coach coach{store, account};
    template <typename Until>
    void wait(Until until) {
        QElapsedTimer clock;
        clock.start();
        while (!until() && clock.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        REQUIRE(until());
    }
    void act(const QByteArray& status, const QByteArray& body, const std::function<void()>& what) {
        server.status = status;
        server.body = body;
        what();
        wait([&] { return !account.busy(); });
    }
    void signIn(bool premium = true) {
        act("204 No Content", "", [&] { account.sendCode(" a@example.com "); });
        act("200 OK", QByteArray(R"({"token":"secret-token","email":"a@example.com","premium":)") + (premium ? "true}" : "false}"),
            [&] { account.signIn("123 456"); });
        REQUIRE(account.signedIn());
    }
    void ask(const QString& question) {
        coach.ask(question, "2026-12-28");
        wait([&] { return !coach.waiting(); });
    }
};

}  // namespace

TEST_CASE("a mailed code signs in, and the session outlives the app but stays out of the gym log") {
    Setup setup;
    setup.act("204 No Content", "", [&] { setup.account.sendCode(" a@example.com "); });
    CHECK(setup.server.sent()["email"] == "a@example.com");
    CHECK(setup.account.codeSentTo() == "a@example.com");
    setup.act("401 Unauthorized", R"({"error":"code"})", [&] { setup.account.signIn("000000"); });
    CHECK_FALSE(setup.account.signedIn());
    CHECK(setup.account.problem().contains("wrong"));
    setup.signIn();
    CHECK(setup.server.sent()["code"] == "123456");
    CHECK(Account(setup.file, setup.server.url()).email() == "a@example.com");
    CHECK(Account(setup.file, setup.server.url()).premium());
    CHECK((QFile::permissions(setup.file) & (QFile::ReadGroup | QFile::ReadOther)) == 0);
    setup.store.copyTo(setup.dir.filePath("copy.db"));
    QFile copy(setup.dir.filePath("copy.db"));
    REQUIRE(copy.open(QIODevice::ReadOnly));
    CHECK_FALSE(copy.readAll().contains("secret-token"));
}

TEST_CASE("signing out works at once and forgets the talk") {
    Setup setup;
    setup.signIn();
    setup.server.answer(R"({"reply":"Hi.","workouts":[]})");
    setup.ask("Hello");
    setup.account.signOut();
    CHECK_FALSE(setup.account.signedIn());
    CHECK_FALSE(QFile::exists(setup.file));
    CHECK(setup.coach.turns().empty());
    setup.wait([&] { return setup.server.request.startsWith("DELETE /v1/session"); });
    CHECK(setup.server.request.contains("Bearer secret-token"));
}

TEST_CASE("a session the server ended signs out here, and premium follows the server") {
    Setup setup;
    setup.signIn(false);
    setup.server.answer(R"({"email":"a@example.com","premium":true})");
    setup.account.refresh();
    setup.wait([&] { return setup.account.premium(); });
    setup.server.status = "500 Internal Server Error";
    setup.server.request.clear();
    setup.account.refresh();
    setup.wait([&] { return !setup.server.request.isEmpty(); });
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(setup.account.premium());
    setup.server.status = "401 Unauthorized";
    setup.server.body = "{}";
    setup.account.refresh();
    setup.wait([&] { return !setup.account.signedIn(); });
}

TEST_CASE("a question goes out with the log and without the address") {
    Setup setup;
    setup.signIn();
    setup.store.save("2026-12-24", 1, 1, {82'500, 8});
    setup.server.answer(R"({"reply":"Rest today.","workouts":[]})");
    setup.ask("What now?");
    REQUIRE(setup.coach.turns().size() == 2);
    CHECK(setup.coach.turns()[1].text == "Rest today.");
    CHECK(setup.server.request.contains("Bearer secret-token"));
    CHECK(setup.server.sent()["log"].toString().contains("2026-12-24: Barbell Squat 82.5x8"));
    CHECK(setup.server.sent()["turns"].toArray().size() == 1);
    CHECK_FALSE(QJsonDocument(setup.server.sent()).toJson().contains("a@example.com"));
}

TEST_CASE("a suggestion changes nothing until it is accepted") {
    Setup setup;
    setup.signIn();
    const auto before = setup.store.exercises(1);
    setup.server.answer(R"({"reply":"Shorter.","workouts":[{"id":1,"name":"Legs","exercises":[)"
                        R"({"name":"front squat","sets":3},{"name":"Barbell Squat","sets":99},{"name":"Front Squat","sets":3}]}]})");
    setup.ask("Make it a leg day");
    CHECK(setup.store.exercises(1) == before);
    REQUIRE(setup.coach.turns().back().plans.size() == 1);
    const WorkoutPlan plan = setup.coach.turns().back().plans.front();
    CHECK(plan == WorkoutPlan{1, "Legs", {{"Front Squat", 3}, {"Barbell Squat", 20}}});
    CHECK(setup.coach.apply(plan) == 1);
    CHECK(setup.store.workouts().front().name == "Legs");
    const auto after = setup.store.exercises(1);
    REQUIRE(after.size() == 2);
    CHECK(after[0].name == "Front Squat");
    CHECK(after[1] == GymExercise{before.front().id, "Barbell Squat", 20});
    setup.store.removeWorkout(1);
    CHECK(setup.coach.apply(plan) == 0);
}

TEST_CASE("a workout number the log does not have becomes a new workout") {
    Setup setup;
    setup.signIn();
    setup.server.answer(R"({"reply":"","workouts":[{"id":77,"name":"Pull","exercises":[{"name":"Pull Up","sets":4}]}]})");
    setup.ask("Pull day");
    const std::int64_t made = setup.coach.apply(setup.coach.turns().back().plans.at(0));
    CHECK(setup.store.workouts().size() == 2);
    CHECK(setup.store.exercises(made).front().name == "Pull Up");
}

TEST_CASE("a failed question says why and can be asked again") {
    Setup setup;
    setup.signIn();
    const auto fail = [&](const QByteArray& status, const QByteArray& body) {
        setup.server.status = status;
        setup.server.body = body;
        setup.ask("Hello");
        CHECK(setup.coach.unanswered() == "Hello");
        CHECK(setup.coach.turns().empty());
        return setup.coach.problem();
    };
    CHECK(fail("429 Too Many Requests", R"({"error":"month"})").contains("this month"));
    CHECK(fail("403 Forbidden", R"({"error":"premium"})").contains("no premium"));
    CHECK(fail("200 OK", R"({"reply":"","workouts":[]})").contains("cut off"));
    setup.server.tcp.close();
    CHECK(fail("", "").contains("connection"));
}

TEST_CASE("the log says whether it holds a whole week") {
    Setup setup;
    setup.store.save("2026-12-23", 1, 1, {82'500, 8});
    CHECK(Coach::context(setup.store, "2026-12-28").contains("last 7 days (logging began 2026-12-23, the week is not whole yet): "));
    setup.store.save("2026-12-22", 1, 1, {82'500, 8});
    CHECK(Coach::context(setup.store, "2026-12-28").contains("last 7 days (the whole week is logged): "));
}

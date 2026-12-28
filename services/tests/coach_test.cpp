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
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1/v1/responses").arg(tcp.serverPort())); }
    QJsonObject sent() const { return QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object(); }
    void answer(const QByteArray& text) {
        body = QJsonDocument(QJsonObject{{"output", QJsonArray{
            QJsonObject{{"type", "reasoning"}},
            QJsonObject{{"type", "message"}, {"content", QJsonArray{QJsonObject{{"type", "output_text"}, {"text", QString::fromUtf8(text)}}}}}}}}).toJson();
    }
};

struct Setup {
    QTemporaryDir dir;
    GymStore store{dir.filePath("gym.db")};
    Server server;
    Coach coach{store, CoachKey(dir.filePath("key")), server.url()};
    Setup() { coach.setKey(" sk-test \n"); }
    void ask(const QString& question) {
        coach.ask(question, "2026-12-28");
        QElapsedTimer clock;
        clock.start();
        while (coach.waiting() && clock.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        REQUIRE_FALSE(coach.waiting());
    }
};

}  // namespace

TEST_CASE("the key is kept outside the gym log and can be removed") {
    Setup setup;
    CHECK(setup.coach.hasKey());
    CHECK(CoachKey(setup.dir.filePath("key")).read() == "sk-test");
    CHECK((QFile::permissions(setup.dir.filePath("key")) & (QFile::ReadGroup | QFile::ReadOther)) == 0);
    setup.store.copyTo(setup.dir.filePath("copy.db"));
    QFile copy(setup.dir.filePath("copy.db"));
    REQUIRE(copy.open(QIODevice::ReadOnly));
    CHECK_FALSE(copy.readAll().contains("sk-test"));
    setup.coach.setKey("");
    CHECK_FALSE(setup.coach.hasKey());
}

TEST_CASE("a question goes out with the log and asks for nothing to be kept") {
    Setup setup;
    setup.store.save("2026-12-24", 1, 1, {82'500, 8});
    setup.server.answer(R"({"reply":"Rest today.","workouts":[]})");
    setup.ask("What now?");
    REQUIRE(setup.coach.turns().size() == 2);
    CHECK(setup.coach.turns()[1].text == "Rest today.");
    CHECK(setup.server.request.contains("Bearer sk-test"));
    const QJsonObject sent = setup.server.sent();
    CHECK(sent["model"] == "gpt-6-luna");
    CHECK(sent["store"] == false);
    CHECK(sent["instructions"].toString().contains("2026-12-24: Barbell Squat 82.5x8"));
    CHECK_FALSE(sent["instructions"].toString().contains("sk-test"));
}

TEST_CASE("a suggestion changes nothing until it is accepted") {
    Setup setup;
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
    setup.server.answer(R"({"reply":"","workouts":[{"id":77,"name":"Pull","exercises":[{"name":"Pull Up","sets":4}]}]})");
    setup.ask("Pull day");
    const std::int64_t made = setup.coach.apply(setup.coach.turns().back().plans.at(0));
    CHECK(setup.store.workouts().size() == 2);
    CHECK(setup.store.exercises(made).front().name == "Pull Up");
}

TEST_CASE("a failed question says why and can be asked again") {
    Setup setup;
    setup.server.status = "401 Unauthorized";
    setup.server.body = R"({"error":{"code":"invalid_api_key"}})";
    setup.ask("Hello");
    CHECK(setup.coach.problem() == "OpenAI refused the key.");
    CHECK(setup.coach.unanswered() == "Hello");
    CHECK(setup.coach.turns().empty());
    setup.server.status = "429 Too Many Requests";
    setup.server.body = R"({"error":{"code":"insufficient_quota"}})";
    setup.ask("Hello");
    CHECK(setup.coach.problem().contains("credit"));
    setup.server.status = "200 OK";
    setup.server.answer(R"({"reply":"cut of)");
    setup.ask("Hello");
    CHECK(setup.coach.problem().contains("cut off"));
    setup.server.tcp.close();
    setup.ask("Hello");
    CHECK(setup.coach.problem().contains("connection"));
}

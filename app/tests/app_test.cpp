// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app.hpp"

#include "hermes/gym/exercise_page.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/settings_page.hpp"
#include "hermes/history/history_page.hpp"
#include "hermes/run/run_screen.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

namespace {

/// Has one member with a friend, and notes what is sent to it.
struct Server {
    QTcpServer tcp;
    QStringList sent;
    Server() {
        REQUIRE(tcp.listen(QHostAddress::LocalHost));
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
                    const QList<QByteArray> words = request->left(request->indexOf('\r')).split(' ');
                    const bool asks = words[0] == "GET";
                    if (!asks) sent << QString::fromUtf8(words[0] + ' ' + words[1]);
                    QByteArray body = asks ? "{}" : "";
                    if (words[1] == "/v1/me") body = R"({"id":1,"name":"Ada","code":"ACDEFGHJ","premium":false,"email":"a@example.com"})";
                    if (words[1] == "/v1/friends") body = R"({"friends":[{"id":2,"name":"Bo"}]})";
                    if (words[1] == "/v1/feed") body = R"({"sessions":[],"more":false})";
                    if (words[1] == "/v1/sessions") body = R"({"sessions":[]})";
                    socket->write("HTTP/1.1 " + QByteArray(asks ? "200" : "204") + " X\r\nContent-Length: " + QByteArray::number(body.size()) +
                                  "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
    }
};

void pass(int ms) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

std::vector<Fix> track(std::int64_t start, int points) {
    std::vector<Fix> all;
    for (int i = 0; i < points; ++i)
        all.push_back({.timeMs = start + i * 1000, .lat = 55 + i * 3e-5, .lon = 13, .accuracy = 5, .speed = 3.0});
    return all;
}

struct Setup {
    QTemporaryDir dir;
    Server server;
    std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    std::unique_ptr<proof::App> app;
    QWindow front;

    Setup() {
        QFile file(dir.filePath("account.json"));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(R"({"token":"t","email":"a@example.com","premium":false})");
        file.close();
        // What the replay runs again.
        FixStore(dir.filePath("proof.db")).add({.startMs = now - 86'400'000}, track(now - 86'400'000, 1200));
        app = std::make_unique<proof::App>(dir.path(), QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.tcp.serverPort())), true);
        app->window.resize(390, 844);
        // The map cannot be drawn here, so another window puts the program in front.
        front.show();
        front.requestActivate();
        app->friends.refresh();
        pass(200);
    }
    ~Setup() { qunsetenv("HERMES_PICK"); }
    QString backup(const std::function<void(GymStore&, FixStore&)>& fill) {
        const QString path = dir.filePath("backup.db");
        GymStore gym(dir.filePath("old-gym.db"));
        FixStore runs(dir.filePath("old-runs.db"));
        fill(gym, runs);
        gym.copyTo(path);
        runs.copyInto(path);
        qputenv("HERMES_PICK", path.toUtf8());
        return path;
    }
    void restore() {
        emit app->training->restore();
        pass(200);
    }
};

struct Dark {
    Dark() { ui::colors::useScheme(false); }
    ~Dark() { ui::colors::useScheme(false); }
};

}  // namespace

TEST_CASE("only the run that just ended is shared, whatever else arrived meanwhile") {
    Setup setup;
    proof::App& app = *setup.app;
    app.friends.setShareAll(true);
    SECTION("while files were imported") {
        app.recorder.start();
        pass(400);
        FixStore(setup.dir.filePath("proof.db")).add({.startMs = 1'000'000, .uid = "imported-0000000001", .imported = true}, track(1'000'000, 600));
        const auto ended = app.recorder.finish();
        REQUIRE(ended);
        pass(200);
        CHECK(setup.server.sent == QStringList{"PUT /v1/sessions/" + app.runs.recording(*ended)->uid});
    }
    SECTION("not when it never moved") {
        setup.backup([](GymStore&, FixStore& runs) { runs.add({.startMs = 1'000'000}, track(1'000'000, 600)); });
        setup.restore();
        CHECK(app.runs.finished().size() == 2);
        app.recorder.start();
        app.recorder.finish();
        pass(200);
        CHECK(setup.server.sent.isEmpty());
    }
}

TEST_CASE("restoring a damaged backup leaves the gym log alone") {
    Setup setup;
    proof::App& app = *setup.app;
    const QString day = "2026-12-28";
    app.gym.save(day, 1, 1, {80'000, 8});
    const QString backup = setup.backup([&](GymStore& gym, FixStore& runs) {
        gym.save(day, 1, 1, {20'000, 5});
        runs.add({.startMs = 1'000'000}, track(1'000'000, 600));
    });
    const auto weight = [&] { return app.gym.sets(day, 1).at(1).grams; };
    SECTION("damaged") {
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase("QSQLITE", "damage");
            raw.setDatabaseName(backup);
            REQUIRE(raw.open());
            REQUIRE(QSqlQuery(raw).exec("ALTER TABLE fix RENAME COLUMN lat TO gone"));
            raw.close();
        }
        QSqlDatabase::removeDatabase("damage");
        setup.restore();
        CHECK(weight() == 80'000);
        CHECK(app.runs.finished().size() == 1);
    }
    SECTION("whole, twice: each keeps what was there before") {
        setup.restore();
        CHECK(weight() == 20'000);
        CHECK(app.runs.finished().size() == 2);
        setup.restore();
        const QStringList kept = QDir(setup.dir.path()).entryList({"gym-before-restore-*.db"}, QDir::Files, QDir::Name);
        REQUIRE(kept.size() == 2);
        CHECK(GymStore(setup.dir.filePath(kept[0])).sets(day, 1).at(1).grams == 80'000);
        for (int i = 0; i < 3; ++i) setup.restore();
        CHECK(QDir(setup.dir.path()).entryList({"gym-before-restore-*.db"}, QDir::Files).size() == 3);
    }
}

TEST_CASE("the colours follow the phone, but not in the middle of something") {
    const Dark dark;
    Setup setup;
    proof::App& app = *setup.app;
    REQUIRE(QGuiApplication::applicationState() == Qt::ApplicationActive);
    const auto set = [&](bool light) {
        app.follow(light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
        pass(50);
    };
    set(true);
    CHECK(ui::colors::light());
    set(false);
    CHECK_FALSE(ui::colors::light());

    SECTION("a hold goes on") {
        const std::int64_t workout = app.gym.workouts().front().id;
        const std::int64_t plank = app.gym.addExercise(workout, "Plank");
        app.training->showExercise(workout, plank);
        auto* page = qobject_cast<gym::ExercisePage*>(app.training->page());
        REQUIRE(page);
        page->act();
        set(true);
        CHECK(app.training->page() == page);
        CHECK(page->holding());
        CHECK_FALSE(ui::colors::light());
        app.training->showHome();
        pass(50);
        CHECK(ui::colors::light());
    }
    SECTION("a run goes on") {
        app.show(proof::Part::Run);
        app.recorder.start();
        pass(100);
        const run::RunScreen* screen = app.record;
        set(true);
        CHECK(app.record == screen);
        CHECK_FALSE(ui::colors::light());
        app.recorder.finish();
        pass(50);
        CHECK(ui::colors::light());
        CHECK(app.window.shown() == static_cast<int>(proof::Part::Run));
    }
}

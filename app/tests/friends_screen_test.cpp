// SPDX-License-Identifier: AGPL-3.0-or-later
#include "look.hpp"
#include "voice.hpp"

#include "hermes/friends/friends_screen.hpp"

#include "hermes/account.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/friends.hpp"
#include "hermes/friends/board_page.hpp"
#include "hermes/friends/feed_page.hpp"
#include "hermes/friends/people_pages.hpp"
#include "hermes/friends/pieces.hpp"
#include "hermes/friends/plan_pages.hpp"
#include "hermes/friends/session_page.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/gym/share_row.hpp"
#include "hermes/gym/toggle.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QClipboard>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;
using namespace hermes::friends;

namespace {

constexpr std::int64_t MINUTE = 60'000;
constexpr std::int64_t HOUR = 60 * MINUTE;
constexpr std::int64_t DAY = 24 * HOUR;

std::int64_t at(int day, int hour, int minute = 0) {
    return QDateTime(QDate(2026, 12, day), QTime(hour, minute)).toMSecsSinceEpoch();
}
/// A Tuesday.
const std::int64_t NOW = at(29, 17, 42);

const Friend ME{1, "Alex", true};
const Friend ELIN{2, "Elin"};
const Friend OMAR{3, "Omar"};
const Friend JONAS{4, "Jonas"};
const Friend SARA{5, "Sara"};
const Friend LONG{6, "Maximiliana-Alexandrina Quist"};

SharedSession ran(const Friend& who, double meters, std::int64_t ms, std::int64_t end) {
    SharedSession session;
    session.uid = QStringLiteral("run-%1-%2").arg(who.id).arg(end);
    session.who = who;
    session.meters = meters;
    session.activeMs = ms;
    session.startMs = end - ms;
    session.climbMeters = 84;
    auto track = syntheticTrack(400, 1000);
    for (std::size_t i = 0; i < track.size(); ++i) track[i].lon += 0.0012 * std::sin(static_cast<double>(i) / 60 * static_cast<double>(who.id));
    session.route = {track};
    for (int i = 0; i < static_cast<int>(meters / 1000); ++i) session.splits.push_back(300'000 + (i * 7919) % 41'000);
    return session;
}

SharedSession lifted(const Friend& who, const QString& title, std::int64_t end) {
    SharedSession session;
    session.uid = QStringLiteral("gym-%1-%2").arg(who.id).arg(end);
    session.who = who;
    session.cardio = false;
    session.title = title;
    session.sets = 19;
    session.grams = 8'200'000;
    session.activeMs = 70 * MINUTE;
    session.startMs = end - session.activeMs;
    session.lines = {{"Deadlift", QStringLiteral("140 kg × 5 · 160 kg × 5, 5, 4")}, {"Pull-up", "10, 9, 8, 8"},
                     {"Barbell row", QStringLiteral("80 kg × 8, 8, 7")}, {"Plank", "1:00, 0:45"}};
    session.muscles = {{Muscle::Lats, 8}, {Muscle::UpperBack, 6}, {Muscle::Glutes, 4}, {Muscle::Hamstrings, 4}, {Muscle::Biceps, 3}};
    return session;
}

QJsonObject json(const Friend& who) { return {{"id", static_cast<qint64>(who.id)}, {"name", who.name}}; }

QJsonObject json(const SharedSession& session) {
    static constexpr std::array SPORTS{"run", "ride", "walk", "hike"};
    QJsonArray splits;
    for (const auto each : session.splits) splits.append(static_cast<qint64>(each));
    QJsonArray lines;
    for (const auto& each : session.lines) lines.append(QJsonObject{{"exercise", each.exercise}, {"sets", each.sets}});
    QJsonObject muscles;
    for (const auto& [muscle, sets] : session.muscles) muscles[QString::number(static_cast<int>(muscle))] = sets;
    return {{"uid", session.uid}, {"who", json(session.who)}, {"cardio", session.cardio},
            {"sport", SPORTS[static_cast<std::size_t>(session.sport)]}, {"start", static_cast<qint64>(session.startMs)},
            {"active", static_cast<qint64>(session.activeMs)}, {"meters", session.meters}, {"climb", session.climbMeters},
            {"sets", session.sets}, {"grams", static_cast<qint64>(session.grams)}, {"title", session.title}, {"note", session.note},
            {"splits", splits}, {"route", QString::fromStdString(encodeLines(session.route))}, {"lines", lines}, {"muscles", muscles},
            {"claps", session.claps}, {"clapped", session.clapped}, {"comments", session.comments}};
}

QJsonObject json(const Plan& plan) {
    QJsonArray exercises;
    for (const auto& each : plan.exercises) exercises.append(QJsonObject{{"name", each.name}, {"sets", each.sets}});
    QJsonArray going;
    for (const auto& each : plan.going) going.append(json(each));
    return {{"id", static_cast<qint64>(plan.id)}, {"who", json(plan.who)}, {"title", plan.title},
            {"at", plan.atMs ? QJsonValue(static_cast<qint64>(*plan.atMs)) : QJsonValue()}, {"cardio", plan.cardio}, {"sport", "run"},
            {"meters", plan.meters}, {"exercises", exercises}, {"going", going}, {"me", plan.imGoing}};
}

template <typename T>
QJsonArray list(const std::vector<T>& all) {
    QJsonArray out;
    for (const T& each : all) out.append(json(each));
    return out;
}

/// Answers like the Hermes server, from memory.
class Server : public QTcpServer {
public:
    std::map<QString, QJsonObject> answers;
    std::vector<std::pair<QString, QJsonObject>> asked;
    int refuse = 0;

    Server() {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket, got = QByteArray()]() mutable {
                got += socket->readAll();
                while (true) {
                    const auto head = got.indexOf("\r\n\r\n");
                    if (head < 0) return;
                    qsizetype length = 0;
                    for (const QByteArray& line : got.left(head).split('\n'))
                        if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
                    if (got.size() < head + 4 + length) return;
                    const auto first = got.left(got.indexOf("\r\n")).split(' ');
                    const QString what = QString::fromUtf8(first[0] + ' ' + first[1]);
                    asked.emplace_back(what, QJsonDocument::fromJson(got.mid(head + 4, length)).object());
                    got.remove(0, head + 4 + length);
                    const int status = refuse && !what.startsWith("GET") ? refuse : 200;
                    const QByteArray body = QJsonDocument(answers[what]).toJson(QJsonDocument::Compact);
                    socket->write("HTTP/1.1 " + QByteArray::number(status) + " Fine\r\nContent-Type: application/json\r\nContent-Length: " +
                                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
                }
            });
        });
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort())); }
    bool got(const QString& what) const {
        return std::ranges::any_of(asked, [&](const auto& each) { return each.first == what; });
    }
};

void wait(const std::function<bool()>& until, int most = 4000) {
    QElapsedTimer clock;
    clock.start();
    while (!until() && clock.elapsed() < most) QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 20);
}

void rest(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

/// What the phone saw last, on disk before the app starts.
struct World {
    QTemporaryDir dir;
    QJsonObject seen{{"me", json(ME)}, {"code", "K7QM2XRT"}, {"friends", list(std::vector{ELIN, OMAR})}, {"listed", true}};
    GymStore gym{dir.filePath("gym.db")};
    FixStore runs{dir.filePath("runs.db")};
    std::unique_ptr<Account> account;
    std::unique_ptr<Friends> friends;
    std::unique_ptr<FriendsScreen> screen;

    void write(const QString& name, const QJsonObject& what) {
        QFile file(dir.filePath(name));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(what).toJson());
    }
    void open(bool signedIn = true, const QUrl& server = QUrl("http://127.0.0.1:1")) {
        if (signedIn) write("account.json", {{"token", "t"}, {"email", "a@example.com"}, {"premium", false}});
        write("friends.json", {{"version", 1}, {"account", "a@example.com"}, {"seen", seen}, {"waiting", QJsonArray()}});
        account = std::make_unique<Account>(dir.filePath("account.json"), server);
        friends = std::make_unique<Friends>(*account, runs, gym, dir.filePath("friends.json"));
        screen = std::make_unique<FriendsScreen>(*friends, *account, gym);
        screen->setSize(QSizeF(390, 780));
    }
    QStringList texts() const { return screen->page()->texts(); }
    void press(const QString& label) const { screen->page()->press(label); }
};

void serve(Server& server, const QJsonObject& seen) {
    server.answers["GET /v1/me"] = {{"id", 1}, {"name", "Alex"}, {"code", "K7QM2XRT"}, {"email", "a@example.com"}, {"premium", false}};
    server.answers["GET /v1/friends"] = {{"friends", seen["friends"]}};
    server.answers["GET /v1/feed"] = {{"sessions", seen["feed"].toArray()}, {"more", false}};
    server.answers["GET /v1/boards"] = {{"boards", seen["boards"].toObject()}};
    server.answers["GET /v1/challenges"] = {{"challenges", seen["challenges"].toArray()}};
    server.answers["GET /v1/plans"] = {{"plans", seen["plans"].toArray()}};
}

void type(ui::TextField* field, const QString& text) {
    field->setText(text);
    emit field->edited(text);
}

template <typename T>
T* child(const QQuickItem* in) {
    for (QQuickItem* each : in->childItems()) {
        if (auto* found = dynamic_cast<T*>(each); found && found->isVisible()) return found;
        if (auto* found = child<T>(each)) return found;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("when something happened reads as people say it") {
    CHECK(whenText(NOW, NOW) == "Just now");
    CHECK(whenText(NOW + 5 * MINUTE, NOW) == "Just now");
    CHECK(whenText(NOW - 40 * MINUTE, NOW) == "40 min ago");
    CHECK(whenText(NOW - 2 * HOUR, NOW) == "2 h ago");
    CHECK(whenText(at(28, 23, 50), at(29, 0, 10)) == "20 min ago");
    CHECK(whenText(at(28, 9), NOW) == "Yesterday");
    CHECK(whenText(at(24, 9), NOW) == "Thu 24 Dec");
}

TEST_CASE("when a plan is reads by how near it is") {
    CHECK(planText(at(29, 18), NOW) == "Today 18:00");
    CHECK(planText(at(30, 6, 30), NOW) == "Tomorrow 06:30");
    CHECK(planText(at(31, 18), NOW) == "Thursday 18:00");
    CHECK(planText(at(29, 18) + 16 * DAY, NOW) == "Thu 14 Jan 18:00");
}

TEST_CASE("a challenge says how long it has left") {
    Challenge challenge;
    challenge.startMs = at(28, 0);
    challenge.endMs = at(30, 0);
    CHECK(leftText(challenge, NOW) == "Ends today");
    challenge.endMs = at(31, 0);
    CHECK(leftText(challenge, NOW) == "Ends tomorrow");
    challenge.endMs = at(28, 0) + 7 * DAY;
    CHECK(leftText(challenge, NOW) == "5 days left");
    CHECK(leftText(challenge, challenge.endMs) == "Ended");
    challenge.startMs = at(30, 0);
    CHECK(leftText(challenge, NOW) == "Starts tomorrow");
    challenge.startMs = at(28, 0) + 7 * DAY;
    CHECK(leftText(challenge, NOW) == "Starts Monday");
}

TEST_CASE("a session is told in one line, whatever is missing") {
    SharedSession run = ran(ELIN, 10'049, 3'100'000, NOW);
    CHECK(deedText(run) == "ran 10.0 km");
    CHECK(factsText(run) == "51:40, 5:08 per km");
    run.sport = Sport::Ride;
    CHECK(deedText(run) == "rode 10.0 km");
    CHECK(factsText(run) == "51:40, 11.7 km/h");
    run.sport = Sport::Walk;
    run.meters = 0;
    CHECK(deedText(run) == "walked");
    CHECK(factsText(run) == "51:40");
    SharedSession gym = lifted(OMAR, "Pull", NOW);
    CHECK(deedText(gym) == "did Pull");
    CHECK(factsText(gym) == "19 sets in 70 min, 8,200 kg");
    gym.title.clear();
    gym.grams = 0;
    gym.activeMs = 0;
    gym.sets = 1;
    CHECK(deedText(gym) == "did a workout");
    CHECK(factsText(gym) == "1 set");
}

TEST_CASE("values read in their unit") {
    CHECK(valueText(Measure::Time, 322.0 * MINUTE) == "5 h 22 min");
    CHECK(valueText(Measure::Time, 42.0 * MINUTE) == "42 min");
    CHECK(valueText(Measure::Time, 2.0 * HOUR) == "2 h");
    CHECK(valueText(Measure::Distance, 23'460) == "23.4 km");
    CHECK(valueText(Measure::Distance, 123'460) == "123 km");
    CHECK(valueText(Measure::Lifted, 8'200'000) == "8,200 kg");
    CHECK(valueText(Measure::Sessions, 1) == "1 session");
    CHECK(valueText(Measure::Self, 111.6) == "112%");
}

TEST_CASE("who is going reads as a sentence") {
    CHECK(goingText({}, false) == "Nobody is going yet");
    CHECK(goingText({ME}, true) == "You are going");
    CHECK(goingText({ME, JONAS}, true) == "You and Jonas are going");
    CHECK(goingText({JONAS}, false) == "Jonas is going");
    CHECK(goingText({JONAS, ME, SARA, ELIN}, true) == "4 are going");
}

TEST_CASE("a long name gives way before what was done") {
    const QFont font = ui::type::text(17);
    CHECK(headline("Elin", "ran 10.0 km", font, 300) == "Elin ran 10.0 km");
    const QString cut = headline(LONG.name, "ran 10.0 km", font, 200);
    CHECK(cut.endsWith("ran 10.0 km"));
    CHECK(cut.contains(QChar(0x2026)));
}

TEST_CASE("a code is found however it was typed or pasted") {
    CHECK(codeIn("k7qm2xrt") == "K7QM2XRT");
    CHECK(codeIn(" K7QM-2XRT ") == "K7QM2XRT");
    CHECK(codeIn("Train with me in Hermes. Open Friends and type in this code: K7QM 2XRT") == "K7QM2XRT");
    CHECK(codeIn("K7QM2").isEmpty());
    CHECK(codeIn("").isEmpty());
}

TEST_CASE("sets are counted from how they read") {
    CHECK(setCount(QStringLiteral("80 kg × 8, 8, 7")) == 3);
    CHECK(setCount(QStringLiteral("140 kg × 5 · 160 kg × 5, 5, 4")) == 4);
    CHECK(setCount("") == 1);
    CHECK(setCount(QString("8, ").repeated(60) + "8") == 12);
}

TEST_CASE("without an account the friends part says what it is and leads to signing in") {
    World world;
    world.open(false);
    int asked = 0;
    QObject::connect(world.screen.get(), &FriendsScreen::openAccount, [&] { ++asked; });
    CHECK(world.texts().contains("Train with friends"));
    world.press("Sign in");
    CHECK(asked == 1);
    CHECK_FALSE(world.screen->canGoBack());
}

TEST_CASE("a name is asked for before anything else, and an empty one is not sent") {
    Server server;
    World world;
    world.seen = {};
    serve(server, world.seen);
    server.answers["GET /v1/me"] = {{"id", 1}, {"name", ""}, {"code", ""}};
    server.answers["GET /v1/friends"] = {{"friends", QJsonArray()}};
    server.answers["GET /v1/sessions"] = {{"sessions", QJsonArray()}};
    world.open(true, server.url());
    CHECK(world.texts().contains("Getting your friends"));
    world.friends->refresh();
    wait([&] { return qobject_cast<NamePage*>(world.screen->page()) != nullptr; });
    auto* page = qobject_cast<NamePage*>(world.screen->page());
    REQUIRE(page);
    world.press("Save");
    CHECK(world.friends->name().isEmpty());
    type(page->field(), "  Alex   Berg ");
    world.press("Save");
    CHECK(world.friends->name() == "Alex Berg");
    server.answers["GET /v1/me"] = {{"id", 1}, {"name", "Alex Berg"}, {"code", "K7QM2XRT"}};
    CHECK(world.texts().contains("Not here yet"));
    wait([&] { return world.texts().contains("K7QM 2XRT"); });
    CHECK(world.texts().contains("K7QM 2XRT"));
    CHECK_FALSE(qobject_cast<NamePage*>(world.screen->page()));
}

TEST_CASE("without friends the code is what shows, to copy, send or answer") {
    World world;
    world.seen["friends"] = QJsonArray();
    world.open();
    auto* page = qobject_cast<PeoplePage*>(world.screen->page());
    REQUIRE(page);
    CHECK_FALSE(world.screen->canGoBack());
    CHECK(world.texts().contains("K7QM 2XRT"));
    QString sent;
    QObject::connect(world.screen.get(), &FriendsScreen::shareText, [&](const QString& text) { sent = text; });
    world.press("Send");
    CHECK(codeIn(sent) == "K7QM2XRT");
    world.press("Copy");
    CHECK(QGuiApplication::clipboard()->text() == "K7QM2XRT");
    type(page->codeField(), "short");
    world.press("Add");
    CHECK(world.texts().join(' ').contains("8 letters and digits"));
    CHECK(page->codeField()->text() == "short");
}

TEST_CASE("the first answer is waited for, and asked for again when it does not come") {
    World world;
    world.seen = {};
    world.open();
    world.friends->refresh();
    CHECK(world.texts().contains("Getting your friends"));
    wait([&] { return world.texts().contains("Try again"); });
    CHECK(world.texts().join(' ').contains("No connection"));
    world.press("Try again");
    CHECK(world.texts().contains("Getting your friends"));
}

TEST_CASE("a new friend opens the feed") {
    Server server;
    World world;
    world.seen["friends"] = QJsonArray();
    serve(server, world.seen);
    server.answers["POST /v1/friends"] = {{"friend", json(ELIN)}};
    world.open(true, server.url());
    auto* page = qobject_cast<PeoplePage*>(world.screen->page());
    REQUIRE(page);
    type(page->codeField(), "ABCD 2345");
    server.answers["GET /v1/friends"] = {{"friends", list(std::vector{ELIN})}};
    world.press("Add");
    wait([&] { return qobject_cast<FeedPage*>(world.screen->page()) != nullptr; });
    CHECK(qobject_cast<FeedPage*>(world.screen->page()));
    CHECK(world.texts().contains("Nothing shared yet"));
}

TEST_CASE("the feed tells who did what, and claps") {
    World world;
    SharedSession run = ran(ELIN, 10'000, 3'100'000, QDateTime::currentMSecsSinceEpoch() - 40 * MINUTE);
    run.claps = 3;
    run.comments = 2;
    SharedSession mine = lifted(ME, "Push", run.startMs - HOUR);
    world.seen["feed"] = list(std::vector{run, mine});
    world.open();
    CHECK(world.texts().contains("Elin ran 10.0 km"));
    CHECK(world.texts().contains("40 min ago, 2 comments"));
    CHECK(world.texts().contains("You did Push"));
    CHECK(world.texts().contains("3"));
    world.press("3");
    CHECK(world.texts().contains("4"));
    CHECK(world.friends->feed().front().clapped);
    world.press("4");
    CHECK(world.texts().contains("3"));
}

TEST_CASE("a row stays itself while news come in, and goes with its session") {
    const auto entry = [](SharedSession session) { return FeedPage::Entry{std::move(session), false}; };
    const SharedSession a = ran(ELIN, 5000, 1'500'000, NOW - HOUR);
    const SharedSession b = lifted(OMAR, "Legs", NOW - DAY);
    FeedPage page({entry(a), entry(b)}, gym::FigureLook::Sculpted, NOW, nullptr);
    page.setSize(QSizeF(390, 700));
    FeedRow* row = child<FeedRow>(&page);
    REQUIRE(row);
    SharedSession clapped = a;
    clapped.claps = 1;
    page.show({entry(ran(SARA, 3000, 900'000, NOW)), entry(clapped)}, NOW);
    CHECK(row->isVisible());
    CHECK(row->y() == 92);
    CHECK_FALSE(page.texts().contains("Omar did Legs"));
    page.show({}, NOW);
    CHECK(page.texts().contains("Nothing shared yet"));
}

TEST_CASE("what waits to be sent says so") {
    FeedPage page({{lifted(ME, "Legs", NOW - HOUR), true}}, gym::FigureLook::Sculpted, NOW, nullptr);
    page.setSize(QSizeF(390, 700));
    CHECK(page.texts().contains("Waiting for a connection"));
}

TEST_CASE("the end of the feed asks for more, and not without end when nothing comes") {
    Server server;
    World world;
    std::vector<SharedSession> all;
    for (int i = 0; i < 20; ++i) all.push_back(ran(ELIN, 5000 + i, 1'500'000, NOW - i * HOUR));
    world.seen["feed"] = list(all);
    world.seen["more"] = true;
    serve(server, world.seen);
    const QString more = QStringLiteral("GET /v1/feed?before=%1").arg(all.back().startMs);
    server.answers[more] = {{"error", "no list"}};
    world.open(true, server.url());
    auto* page = qobject_cast<TabPage*>(world.screen->page());
    REQUIRE(page);
    page->scrollBack(100'000);
    wait([&] { return server.got(more); });
    CHECK(server.got(more));
    rest(300);
    CHECK(std::ranges::count_if(server.asked, [&](const auto& each) { return each.first == more; }) == 1);
}

TEST_CASE("a session opens with everything in it, and back leads to where the feed was") {
    World world;
    std::vector<SharedSession> all{lifted(OMAR, "Pull", NOW - HOUR)};
    all.front().note = "Felt strong";
    for (int i = 0; i < 20; ++i) all.push_back(ran(ELIN, 5000 + i, 1'500'000, NOW - i * HOUR - DAY));
    world.seen["feed"] = list(all);
    world.open();
    qobject_cast<TabPage*>(world.screen->page())->scrollBack(300);
    world.press("Omar did Pull");
    REQUIRE(world.screen->canGoBack());
    const QStringList texts = world.texts();
    CHECK(texts.contains("Pull"));
    CHECK(texts.contains("Deadlift"));
    CHECK(texts.contains(QStringLiteral("160 kg × 5, 5, 4")));
    CHECK(texts.contains("Felt strong"));
    CHECK(texts.contains("8,200"));
    CHECK_FALSE(texts.contains("Stop sharing"));
    world.screen->goBack();
    CHECK_FALSE(world.screen->canGoBack());
    CHECK(qobject_cast<TabPage*>(world.screen->page())->offset() == 300);
}

TEST_CASE("a friend's workout is copied with its sets, once an exercise") {
    World world;
    SharedSession session = lifted(OMAR, "Pull", NOW - HOUR);
    session.lines.push_back({"deadlift", "100 kg x 5"});
    world.seen["feed"] = list(std::vector{session});
    world.open();
    qint64 opened = 0;
    QObject::connect(world.screen.get(), &FriendsScreen::openWorkout, [&](qint64 id) { opened = id; });
    world.screen->showSession(session.uid);
    world.press("Copy this workout");
    REQUIRE(opened > 0);
    const auto made = world.gym.exercises(opened);
    REQUIRE(made.size() == 4);
    CHECK(made[0].name.compare("Deadlift", Qt::CaseInsensitive) == 0);
    CHECK(made[0].sets == 4);
    CHECK(made[3].sets == 2);
}

TEST_CASE("comments are written, and only one's own can be deleted") {
    World world;
    const SharedSession session = ran(ELIN, 5000, 1'500'000, NOW - HOUR);
    world.seen["feed"] = list(std::vector{session});
    world.seen["comments"] = QJsonObject{{session.uid, QJsonArray{QJsonObject{{"id", 7}, {"who", json(OMAR)}, {"text", "Nice pace"}, {"at", static_cast<qint64>(NOW)}}}}};
    world.open();
    world.screen->showSession(session.uid);
    auto* page = qobject_cast<SessionPage*>(world.screen->page());
    CHECK(world.texts().contains("Nice pace"));
    CHECK_FALSE(world.texts().contains("Delete"));
    world.press("Send");
    CHECK(world.friends->comments(session.uid).size() == 1);
    page->field()->setText("  See you there ");
    world.press("Send");
    CHECK(world.texts().contains("See you there"));
    CHECK(page->field()->text().isEmpty());
    world.press("Delete");
    CHECK(world.texts().contains("See you there"));
    world.press("Tap again");
    CHECK_FALSE(world.texts().contains("See you there"));
    CHECK(world.texts().contains("Nice pace"));
}

TEST_CASE("a friend's session and comment can be reported, one's own cannot") {
    SessionPage page(ran(ELIN, 10'000, 3'100'000, NOW), gym::FigureLook::Sculpted, NOW, nullptr);
    page.setSize(QSizeF(390, 780));
    const std::vector<Comment> said{{7, OMAR, "Nice pace", NOW}, {8, ME, "Thanks", NOW}};
    std::vector<qint64> reported;
    QObject::connect(&page, &SessionPage::reported, [&](qint64 comment) { reported.push_back(comment); });
    page.show(ran(ELIN, 10'000, 3'100'000, NOW), said, false, NOW);
    CHECK(page.texts().count("Report") == 1);
    page.press("Report");
    CHECK(reported.empty());
    page.press("Tap again");
    CHECK(reported == std::vector<qint64>{7});
    page.setReported(7);
    CHECK_FALSE(page.texts().contains("Report"));
    CHECK(page.texts().contains("Reported"));
    page.press("Report session");
    page.press("Tap again");
    CHECK(reported == std::vector<qint64>{7, 0});
    page.show(ran(ME, 10'000, 3'100'000, NOW), said, false, NOW);
    CHECK_FALSE(page.texts().contains("Report session"));
}

TEST_CASE("the first of two taps is forgotten when page news come") {
    TwiceButton button("Delete", "Tap again", nullptr);
    int done = 0;
    QObject::connect(&button, &TwiceButton::confirmed, [&] { ++done; });
    emit button.clicked();
    CHECK(button.label() == "Tap again");
    CHECK(done == 0);
    emit button.clicked();
    CHECK(done == 1);
    CHECK(button.label() == "Delete");
}

TEST_CASE("one's own session can be taken back") {
    World world;
    const SharedSession session = ran(ME, 5000, 1'500'000, NOW - HOUR);
    world.seen["feed"] = list(std::vector{session});
    world.open();
    world.screen->showSession(session.uid);
    world.press("Stop sharing");
    CHECK(world.friends->feed().size() == 1);
    world.press("Tap again, comments go too");
    CHECK(world.friends->feed().empty());
    CHECK_FALSE(world.screen->canGoBack());
}

TEST_CASE("the comment field stays in sight while typing, however long it gets") {
    SessionPage page(ran(ELIN, 10'000, 3'100'000, NOW), gym::FigureLook::Sculpted, NOW, nullptr);
    page.setSize(QSizeF(390, 780));
    page.setTyping(true);
    page.setSize(QSizeF(390, 440));
    page.field()->setText(QString("A long comment about the run. ").repeated(9));
    const QRectF field(page.field()->position(), page.field()->size());
    CHECK(field.bottom() <= 440);
    CHECK(field.height() > 100);
    CHECK(field.top() > 52);
}

TEST_CASE("the board lists everyone, those without anything last") {
    BoardPage::Board board{Measure::Sessions, {{OMAR, 6}, {ME, 5}, {ELIN, 0}}, {ELIN, JONAS, OMAR}, {}};
    BoardPage page(board, NOW, nullptr);
    page.setSize(QSizeF(390, 760));
    CHECK(page.texts().contains("6 sessions"));
    CHECK(page.texts().indexOf("Omar") < page.texts().indexOf("You"));
    CHECK(page.texts().contains("Nothing yet: Elin, Jonas"));
    board.standings.clear();
    page.show(board, NOW);
    CHECK(page.texts().join(' ').contains("Nobody has shared"));
}

TEST_CASE("the measure is chosen, and the odd one explained") {
    World world;
    const auto standings = [](double value) { return QJsonArray{QJsonObject{{"who", json(ELIN)}, {"value", value}}}; };
    world.seen["boards"] = QJsonObject{{"time", standings(HOUR)}, {"self", standings(120)}};
    world.open();
    world.press("7 days");
    CHECK(world.texts().contains("1 h"));
    world.press("Against yourself");
    CHECK(world.texts().contains("120%"));
    CHECK(world.texts().join(' ').contains("your own last four weeks"));
}

TEST_CASE("a challenge shows the best three and me, and everyone when asked") {
    Challenge challenge{9, "Most time", Measure::Time, at(28, 0), at(28, 0) + 7 * DAY, true, true,
                        {{OMAR, 5.0 * HOUR}, {ELIN, 4.0 * HOUR}, {JONAS, 3.0 * HOUR}, {SARA, 2.0 * HOUR}, {ME, 1.0 * HOUR}}};
    BoardPage page({Measure::Time, {}, {ELIN, OMAR}, {challenge}}, NOW, nullptr);
    page.setSize(QSizeF(390, 1400));
    CHECK(page.texts().contains("Time, 5 days left"));
    CHECK(page.texts().contains("Jonas"));
    CHECK_FALSE(page.texts().contains("Sara"));
    CHECK(page.texts().contains("5"));
    page.press("All 5");
    CHECK(page.texts().contains("Sara"));
    qint64 removed = 0;
    bool left = false;
    QObject::connect(&page, &BoardPage::removed, [&](qint64 id) { removed = id; });
    QObject::connect(&page, &BoardPage::joined, [&](qint64, bool on) { left = !on; });
    page.press("Leave");
    CHECK(left);
    page.press("Delete");
    CHECK(removed == 0);
    page.press("Tap again");
    CHECK(removed == 9);
}

TEST_CASE("a challenge lasts whole weeks from today or from Monday, and names itself") {
    ChallengeForm form(QDate(2026, 12, 29), nullptr);
    form.setSize(QSizeF(390, 900));
    QString title;
    qint64 start = 0;
    qint64 end = 0;
    Measure measure = Measure::Time;
    QObject::connect(&form, &ChallengeForm::made, [&](const QString& t, Measure m, qint64 s, qint64 e) { title = t, measure = m, start = s, end = e; });
    form.press("Distance");
    form.press("2 weeks");
    form.press("Next Monday");
    form.press("Start challenge");
    CHECK(title == "Distance, 2 weeks");
    CHECK(measure == Measure::Distance);
    CHECK(start == QDate(2027, 1, 4).startOfDay().toMSecsSinceEpoch());
    CHECK(end == QDate(2027, 1, 18).startOfDay().toMSecsSinceEpoch());
    type(form.field(), "Winter kilometres");
    form.press("Today");
    form.press("Start challenge");
    CHECK(title == "Winter kilometres");
    CHECK(start == QDate(2026, 12, 29).startOfDay().toMSecsSinceEpoch());
}

TEST_CASE("a form stays open when what it makes is refused, and closes when it is there") {
    Server server;
    World world;
    serve(server, world.seen);
    server.answers["POST /v1/challenges"] = {{"id", 4}};
    server.refuse = 409;
    world.open(true, server.url());
    world.press("7 days");
    world.press("New");
    REQUIRE(qobject_cast<ChallengeForm*>(world.screen->page()));
    world.press("Start challenge");
    wait([&] { return world.texts().join(' ').contains("no room"); });
    CHECK(world.texts().join(' ').contains("no room"));
    CHECK(qobject_cast<ChallengeForm*>(world.screen->page()));
    server.refuse = 0;
    world.press("Start challenge");
    wait([&] { return qobject_cast<BoardPage*>(world.screen->page()) != nullptr; });
    CHECK(qobject_cast<BoardPage*>(world.screen->page()));
}

TEST_CASE("plans with a time come first, those without are to copy") {
    Plan together{1, OMAR, "Legs with Omar", at(31, 18), false, Sport::Run, 0, {{"Squat", 4}, {"Leg press", 3}}, {OMAR, JONAS}, false};
    Plan copy{2, ELIN, "Travel workout", {}, false, Sport::Run, 0, {{"Push-up", 4}}, {}, false};
    PlansPage page({copy, together}, gym::FigureLook::Sculpted, NOW, nullptr);
    page.setSize(QSizeF(390, 760));
    CHECK(page.texts().indexOf("Legs with Omar") < page.texts().indexOf("Workouts to copy"));
    CHECK(page.texts().indexOf("Workouts to copy") < page.texts().indexOf("Travel workout"));
    CHECK(page.texts().contains("Thursday 18:00"));
    CHECK(page.texts().contains("Omar and Jonas are going"));
    CHECK(page.texts().contains("1 exercise"));
    bool on = false;
    QObject::connect(&page, &PlansPage::joined, [&](qint64, bool joined) { on = joined; });
    page.press("Join");
    CHECK(on);
}

TEST_CASE("going to a session asks for an alert an hour before, and leaving takes it back") {
    World world;
    const std::int64_t start = QDateTime::currentMSecsSinceEpoch() + DAY;
    const Plan plan{12, OMAR, "Long run", start, true, Sport::Run, 15'000, {}, {OMAR}, false};
    Plan soon = plan;
    soon.id = 13;
    soon.imGoing = true;
    soon.atMs = QDateTime::currentMSecsSinceEpoch() + 20 * MINUTE;
    world.seen["plans"] = list(std::vector{plan, soon});
    world.open();
    std::vector<std::pair<int, qint64>> alerts;
    QObject::connect(world.screen.get(), &FriendsScreen::remind, [&](int number, qint64 when, const QString&, const QString&) { alerts.emplace_back(number, when); });
    rest(20);
    CHECK(alerts.empty());
    world.press("Plans");
    world.press("Join");
    CHECK(alerts == std::vector<std::pair<int, qint64>>{{12, start - HOUR}});
    world.press("Long run");
    world.press("I can't make it");
    CHECK(alerts.back() == std::pair<int, qint64>{12, 0});
}

TEST_CASE("an alert is asked for again after a start, for whoever just connected") {
    World world;
    const std::int64_t start = QDateTime::currentMSecsSinceEpoch() + DAY;
    world.seen["plans"] = list(std::vector{Plan{12, OMAR, "Long run", start, true, Sport::Run, 15'000, {}, {OMAR, ME}, true}});
    world.open();
    int alerts = 0;
    QObject::connect(world.screen.get(), &FriendsScreen::remind, [&] { ++alerts; });
    rest(20);
    CHECK(alerts == 1);
}

TEST_CASE("a plan is made from a workout or a distance, never in the past") {
    const QDateTime now(QDate(2026, 12, 29), QTime(17, 0));
    PlanForm form({{"Push", {{"Bench press", 4}}}, {"Legs", {{"Squat", 5}, {"Leg curl", 3}}}}, now, nullptr);
    form.setSize(QSizeF(390, 1200));
    std::vector<Plan> made;
    QObject::connect(&form, &PlanForm::made, [&](const Plan& plan) { made.push_back(plan); });
    form.press("Legs");
    form.press("Tomorrow");
    form.press("Share plan");
    REQUIRE(made.size() == 1);
    CHECK(made[0].title == "Legs");
    CHECK(made[0].exercises.size() == 2);
    CHECK(made[0].atMs == QDateTime(QDate(2026, 12, 30), QTime(18, 0)).toMSecsSinceEpoch());

    auto* together = child<gym::Toggle>(&form);
    REQUIRE(together);
    emit together->clicked();
    form.press("Share plan");
    CHECK_FALSE(made.back().atMs);

    form.press("Cardio");
    form.press("Ride");
    form.press("Share plan");
    CHECK(made.back().cardio);
    CHECK(made.back().title == "Ride, 5 km");
    CHECK(made.back().sport == Sport::Ride);
    CHECK(made.back().meters == 5000);
    CHECK(made.back().exercises.empty());

    PlanForm late({}, QDateTime(QDate(2026, 12, 29), QTime(19, 0)), nullptr);
    late.setSize(QSizeF(390, 1200));
    late.press("Today");
    CHECK(late.texts().contains("That time has passed"));
}

TEST_CASE("a friend is removed on the second tap") {
    World world;
    world.open();
    world.screen->showPeople();
    CHECK(world.texts().contains("2 friends"));
    world.press("Remove");
    CHECK(world.friends->friends().size() == 2);
    world.press("Tap again");
    CHECK(world.friends->friends().size() == 1);
    CHECK(world.texts().contains("1 friend"));
}

TEST_CASE("coming into a window asks for news once") {
    Server server;
    World world;
    serve(server, world.seen);
    world.open(true, server.url());
    QQuickWindow window;
    world.screen->setParentItem(window.contentItem());
    wait([&] { return server.asked.size() >= 6; });
    rest(100);
    CHECK(server.asked.size() == 7);
    world.screen->setVisible(false);
    world.screen->setVisible(true);
    rest(100);
    CHECK(server.asked.size() == 7);
    world.screen->setParentItem(nullptr);
}

TEST_CASE("signing out leaves any page for the start") {
    World world;
    world.open();
    world.screen->showPeople();
    world.account->signOut();
    CHECK(world.texts().contains("Train with friends"));
    CHECK_FALSE(world.screen->canGoBack());
}

TEST_CASE("the line under a session shares it and takes it back") {
    World world;
    world.open();
    const QString day = QDate::currentDate().toString(Qt::ISODate);
    const std::int64_t exercise = world.gym.exercise("Bench press") ? world.gym.exercise("Bench press")
                                                                    : world.gym.addExercise(world.gym.addWorkout("Push"), "Bench press");
    world.gym.save(day, exercise, 1, {80'000, 8}, QDateTime::currentMSecsSinceEpoch());
    gym::ShareRow row(*world.friends, world.gym.uid(day), [&] { world.friends->shareDay(day); }, nullptr);
    row.setSize(QSizeF(350, gym::ShareRow::high()));
    const auto text = [&] { return child<ui::Text>(&row)->text(); };
    const auto key = [&] { return child<ui::Button>(&row); };
    CHECK(text() == "Only you see this");
    CHECK(key()->label() == "Share");
    emit key()->clicked();
    CHECK(text() == "Waiting for a connection");
    CHECK(key()->label() == "Stop sharing");
    emit key()->clicked();
    CHECK(text() == "Only you see this");
}

TEST_CASE("without friends the line under a session leads to them") {
    World world;
    world.seen["friends"] = QJsonArray();
    world.open();
    int asked = 0;
    gym::ShareRow row(*world.friends, "some-day", [] { FAIL("nothing to share with"); }, nullptr);
    row.setSize(QSizeF(350, gym::ShareRow::high()));
    QObject::connect(&row, &gym::ShareRow::openFriends, [&] { ++asked; });
    emit child<ui::Button>(&row)->clicked();
    CHECK(asked == 1);
}

// ---------------------------------------------------------------- for looking at

/// SHOT=feed|session|run|board|plans|plan|people|first|... SIZE=390x780: a real window to capture, up for some seconds.
TEST_CASE("large text cuts nothing and covers nothing among friends") {
    atEveryScale([](double scale, const QSizeF& size) {
        QQuickWindow window;
        World world;
        const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
        SharedSession run = ran(ELIN, 10'020, 3'100'000, now - 40 * MINUTE);
        run.claps = 3;
        run.comments = 2;
        SharedSession mine = lifted(ME, "Upper body and arms", now - 30 * HOUR);
        mine.claps = 12;
        SharedSession ride = ran(LONG, 104'300, 13'500'000, now - 50 * HOUR);
        ride.sport = Sport::Ride;
        const auto standing = [](const Friend& who, double value) { return QJsonObject{{"who", json(who)}, {"value", value}}; };
        const QJsonArray time{standing(OMAR, 322.0 * MINUTE), standing(ME, 259.0 * MINUTE), standing(ELIN, 88.0 * MINUTE)};
        world.seen["friends"] = list(std::vector{ELIN, OMAR, JONAS, SARA});
        world.seen["feed"] = list(std::vector{run, mine, ride});
        world.seen["boards"] = QJsonObject{{"time", time}};
        world.seen["challenges"] = QJsonArray{QJsonObject{{"id", 1}, {"title", "January hours"}, {"measure", "time"}, {"start", static_cast<qint64>(now - 2 * DAY)},
                                                          {"end", static_cast<qint64>(now + 5 * DAY)}, {"mine", true}, {"joined", true}, {"standings", time}}};
        world.seen["comments"] = QJsonObject{{run.uid, QJsonArray{QJsonObject{{"id", 1}, {"who", json(OMAR)}, {"text", "How was the wind out there?"}, {"at", static_cast<qint64>(now - HOUR)}},
                                                                  QJsonObject{{"id", 2}, {"who", json(ME)}, {"text", "Fine"}, {"at", static_cast<qint64>(now - HOUR)}}}}};
        const std::vector<PlannedExercise> work{{"Romanian deadlift", 4}, {"Squat", 5}};
        world.seen["plans"] = list(std::vector<Plan>{{1, OMAR, "Legs with Omar", now + 2 * DAY, false, Sport::Run, 0, work, {OMAR, JONAS, ME}, true},
                                                     {2, ELIN, "Long run", now + 5 * DAY, true, Sport::Run, 15'000, {}, {ELIN, SARA}, false}});
        world.open();
        world.screen->setParentItem(window.contentItem());
        world.screen->setSize(size);
        const auto look = [&](const char* name) {
            INFO(name << " at " << scale << " on " << size.width());
            QStringList wrong = clashes(world.screen->page());
            // Long names give way.
            wrong.removeIf([](const QString& each) { return each.startsWith(QStringLiteral("cut: Max")) || each.startsWith(QStringLiteral("cut: You did")); });
            CHECK(wrong.join("; ").toStdString() == "");
            world.screen->page()->setOpacity(1);
            if (scale == 1) CHECK(Reader(window).wrong().join("; ").toStdString() == "");
        };
        look("feed");
        if (scale == 1) {
            const Reader reader(window);
            const QString row = "Elin ran 10.0 km, " + reader.names().filter("Elin ran").first().section(", ", 1);
            CHECK(row.endsWith("40 min ago, 2 comments"));
            CHECK(reader.act("Clap, 3 claps"));
            CHECK(reader.find("Clap, 4 claps")->state().checked);
            CHECK(reader.act(row));
            world.screen->page()->setOpacity(1);
            CHECK(reader.names().first() == "Back, Friends");
            CHECK(reader.names().filter("Omar, 1 h ago, How was the wind out there?").size() == 1);
            CHECK(reader.act("Back, Friends"));
            world.screen->page()->setOpacity(1);
        }
        world.press("7 days");
        look("board");
        world.press("New");
        look("challenge");
        world.screen->goBack();
        world.press("Plans");
        look("plans");
        world.press("New");
        look("plan form");
        world.press("Cardio");
        look("ride form");
        world.screen->goBack();
        world.screen->showPeople();
        look("people");
        world.screen->showSession(run.uid);
        look("run");
        world.screen->showSession(mine.uid);
        look("workout");
        world.screen->showPlan(1);
        look("plan");
    });
}

TEST_CASE("show a page", "[.show]") {
    const QString what = qEnvironmentVariable("SHOT", "feed");
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    World world;
    const bool many = qEnvironmentVariableIsSet("MANY");
    std::vector<Friend> people{ELIN, JONAS, OMAR, SARA, LONG};
    if (what == "one") people = {ELIN};
    if (many)
        for (int i = 0; i < 25; ++i) people.push_back({20 + i, QStringList{"Ida", "Noah", "Freja", "Emil", "Karla", "Bartholomew Vandersteen"}[i % 6] + QString(i / 6 ? " " + QString(QChar('A' + i / 6)) : QString())});
    SharedSession run = ran(ELIN, 10'020, 3'100'000, now - 40 * MINUTE);
    run.claps = 3;
    run.comments = 2;
    SharedSession pull = lifted(OMAR, "Pull", now - 2 * HOUR);
    pull.claps = 5;
    pull.clapped = true;
    pull.note = QStringLiteral("New bar, felt lighter than last week. Going for 165 next time.");
    SharedSession legs = lifted(JONAS, "Legs", now - 26 * HOUR);
    legs.muscles = {{Muscle::Quads, 9}, {Muscle::Glutes, 6}, {Muscle::Calves, 4}};
    SharedSession mine = lifted(ME, "Upper body and arms with a very long name, really", now - 30 * HOUR);
    mine.muscles = {{Muscle::Chest, 8}, {Muscle::Triceps, 5}, {Muscle::Biceps, 5}};
    mine.claps = 12;
    SharedSession ride = ran(LONG, 104'300, 13'500'000, now - 50 * HOUR);
    ride.sport = Sport::Ride;
    SharedSession bare = ran(SARA, 0, 1'498'000, now - 52 * HOUR);
    bare.route.clear();
    bare.splits.clear();
    std::vector<SharedSession> feed{run, pull, legs, mine, ride, bare};
    for (int i = 0; i < 12; ++i) feed.push_back(ran(i % 2 ? SARA : JONAS, 4000 + 777 * i, 1'400'000 + 230'000 * i, now - (60 + 20 * i) * HOUR));
    world.seen["friends"] = what == "first" ? QJsonArray() : list(people);
    world.seen["feed"] = what == "empty" ? QJsonArray() : list(feed);
    const auto comment = [&](qint64 id, const Friend& who, const QString& text, std::int64_t ago) {
        return QJsonObject{{"id", id}, {"who", json(who)}, {"text", text}, {"at", static_cast<qint64>(now - ago)}};
    };
    const QJsonArray said{comment(1, OMAR, "Nice pace", 30 * MINUTE), comment(2, LONG, "How was the wind out there? I turned back after the bridge yesterday, it was not worth it.", 20 * MINUTE),
                          comment(3, ME, "Saturday, all of us?", 5 * MINUTE)};
    world.seen["comments"] = QJsonObject{{run.uid, said}, {pull.uid, said}, {mine.uid, said}};
    const auto standing = [](const Friend& who, double value) { return QJsonObject{{"who", json(who)}, {"value", value}}; };
    QJsonArray time{standing(OMAR, 322.0 * MINUTE), standing(ME, 259.0 * MINUTE), standing(ELIN, 231.0 * MINUTE), standing(LONG, 88.0 * MINUTE)};
    if (many)
        for (int i = 0; i < 12; ++i) time.append(standing(people[static_cast<std::size_t>(5 + i)], (80.0 - 6 * i) * MINUTE));
    const QJsonArray self{standing(ELIN, 164), standing(ME, 112), standing(OMAR, 96), standing(LONG, 40)};
    world.seen["boards"] = what == "empty" ? QJsonObject() : QJsonObject{{"time", time}, {"self", self}};
    const auto challenge = [&](qint64 id, const QString& title, const char* measure, std::int64_t from, std::int64_t to, bool own, bool joined, const QJsonArray& standings) {
        return QJsonObject{{"id", id}, {"title", title}, {"measure", measure}, {"start", static_cast<qint64>(from)}, {"end", static_cast<qint64>(to)}, {"mine", own}, {"joined", joined}, {"standings", standings}};
    };
    if (what != "empty")
        world.seen["challenges"] = QJsonArray{challenge(1, "January hours", "time", now - 2 * DAY, now + 5 * DAY, true, true, time),
                                              challenge(2, "Who gets furthest before the end of the holidays without a bike", "self", now + 3 * DAY, now + 17 * DAY, false, false, {})};
    const std::vector<PlannedExercise> work{{"Squat", 5}, {"Leg press", 4}, {"Romanian deadlift", 4}, {"Leg curl", 3}, {"Calf raise", 4}};
    std::vector<Plan> plans{{1, OMAR, "Legs with Omar", now + 2 * DAY, false, Sport::Run, 0, work, {OMAR, JONAS, ME}, true},
                            {2, ELIN, "Long run", now + 5 * DAY, true, Sport::Run, 15'000, {}, {ELIN, SARA}, false},
                            {3, LONG, "Easy hike with everyone who has the time and the shoes", now + 12 * DAY, true, Sport::Hike, 0, {}, {LONG, SARA, OMAR, ELIN}, false},
                            {4, ELIN, "Travel workout", {}, false, Sport::Run, 0, {{"Push-up", 4}, {"Lunge", 3}, {"Plank", 3}}, {}, false},
                            {5, ME, "Push", {}, false, Sport::Run, 0, {{"Bench press", 4}, {"Dips", 3}}, {}, false}};
    if (what != "empty") world.seen["plans"] = list(plans);
    Server server;
    if (what == "name") {
        world.seen = {};
        serve(server, world.seen);
        server.answers["GET /v1/me"] = {{"id", 1}, {"name", ""}, {"code", ""}};
        server.answers["GET /v1/friends"] = {{"friends", QJsonArray()}};
    }
    const bool online = qEnvironmentVariableIsSet("ONLINE");
    if (online) {
        // Names as in a picture for others.
        QByteArray tidy = QJsonDocument(world.seen).toJson();
        tidy.replace("Maximiliana-Alexandrina Quist", "Freja").replace("Upper body and arms with a very long name, really", "Push")
            .replace("Who gets furthest before the end of the holidays without a bike", "Against ourselves").replace("Easy hike with everyone who has the time and the shoes", "Easy hike");
        world.seen = QJsonDocument::fromJson(tidy).object();
        QJsonArray feed = world.seen["feed"].toArray();
        for (int i = 0, gym = 0; i < feed.size(); ++i) {
            QJsonObject each = feed[i].toObject();
            if (each["grams"].toInteger() == 0 || gym++ == 0) continue;
            each["sets"] = 19 - gym;
            each["grams"] = 8'200'000 - 1'310'000 * gym + 95'000 * gym * gym;
            each["active"] = each["active"].toInteger() - (6 * gym + 1) * MINUTE;
            feed[i] = each;
        }
        world.seen["feed"] = feed;
        serve(server, world.seen);
        server.answers["GET /v1/sessions"] = {{"sessions", QJsonArray()}};
        for (const QString& uid : {run.uid, pull.uid}) server.answers["GET /v1/sessions/" + uid + "/comments"] = {{"comments", QJsonArray()}};
    }
    world.open(what != "signin", what == "name" || online ? server.url() : QUrl("http://127.0.0.1:1"));
    if (qEnvironmentVariableIsSet("LIGHT")) {
        ui::colors::useScheme(true);
        world.screen->showStart();
    }
    if (what == "board" || what == "self" || what == "challenge") world.press("7 days");
    if (what == "self") world.press("Against yourself");
    if (what == "challenge") world.press("New");
    if (what == "plans" || what == "newplan" || what == "newride") world.press("Plans");
    if (what == "newplan" || what == "newride") world.press("New");
    if (what == "newride") world.press("Cardio");
    if (what == "people" || what == "one") world.screen->showPeople();
    if (what == "run") world.screen->showSession(run.uid);
    if (what == "gym") world.screen->showSession(pull.uid);
    if (what == "mine") world.screen->showSession(mine.uid);
    if (what == "bare") world.screen->showSession(bare.uid);
    if (what == "plan") world.screen->showPlan(1);
    if (what == "copy") world.screen->showPlan(4);

    const QStringList size = qEnvironmentVariable("SIZE", "390x780").split('x');
    QQuickWindow window;
    window.setTitle("HermesFriends");
    window.setColor(ui::colors::Ground);
    window.resize(size[0].toInt(), size[1].toInt());
    world.screen->setParentItem(window.contentItem());
    std::vector<std::unique_ptr<gym::ShareRow>> rows;
    if (what == "share") {
        world.screen->setVisible(false);
        const QString day = QDate::currentDate().toString(Qt::ISODate);
        world.gym.save(day, world.gym.addExercise(world.gym.addWorkout("Push"), "Squat"), 1, {80'000, 8}, now);
        const auto row = [&](const QString& uid, const std::function<void()>& share) {
            rows.push_back(std::make_unique<gym::ShareRow>(*world.friends, uid, share, window.contentItem()));
            rows.back()->setPosition(QPointF(20, 20 + 70 * static_cast<double>(rows.size())));
            rows.back()->setSize(QSizeF(size[0].toInt() - 52, gym::ShareRow::high()));
        };
        row("another", {});
        row(world.gym.uid(day), {});
        row(mine.uid, {});
        world.friends->shareDay(day);
    }
    const auto fill = [&] { world.screen->setSize(QSizeF(window.size())); };
    QObject::connect(&window, &QQuickWindow::widthChanged, fill);
    QObject::connect(&window, &QQuickWindow::heightChanged, fill);
    fill();
    window.show();
    if (const int down = qEnvironmentVariableIntValue("DOWN")) {
        rest(300);
        for (QQuickItem* each : world.screen->page()->childItems())
            if (auto* view = qobject_cast<ui::ScrollView*>(each)) view->scrollTo(down);
    }
    if (const QString file = qEnvironmentVariable("GRAB"); !file.isEmpty()) {
        rest(1200);
        CHECK(window.grabWindow().save(file));
    } else {
        rest(20'000);
    }
    world.screen->setParentItem(nullptr);
}

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends.hpp"

#include "hermes/account.hpp"
#include "hermes/fix_store.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace hermes {

namespace {

constexpr int VERSION = 1;
constexpr int TIMEOUT_MS = 20'000;
constexpr std::int64_t LONGEST_WAIT_MS = 600'000;
/// The server takes 120 requests a minute from everything together, so many at once go out one by one.
constexpr int BURST = 20;
constexpr int CAUGHT_UP_AT_ONCE = 20;
/// Goes up when a run is written down differently, so what was shared before is looked at again.
constexpr int RUN_FORM = 1;
constexpr std::size_t KEPT_SESSIONS = 100;
constexpr const char* SHARE_ALL = "friends_share_all";
constexpr const char* HOME_CUT = "friends_home_cut";
/// The cut was changed while it was not known which runs the server has.
constexpr const char* CUT_DUE = "friends_cut_due";
/// Followed by the uid of a session the user took back.
constexpr const char* WITHDRAWN = "friends_withdrawn/";
constexpr int MOST_HOME_CUT = 5000;

constexpr int MOST_NAME = 30;
constexpr int CODE_LENGTH = 8;
constexpr int MOST_TITLE = 60;
constexpr int MOST_NOTE = 500;
constexpr std::size_t MOST_SPLITS = 200;
constexpr std::size_t MOST_LINES = 60;
constexpr int MOST_SETS_TEXT = 200;
constexpr std::size_t MOST_ROUTE = 20'000;
constexpr std::size_t ROUTE_POINTS = 500;
constexpr std::size_t MOST_PLANNED = 40;
constexpr std::int64_t MOST_ACTIVE_MS = 48LL * 3'600'000;

constexpr std::array SPORTS{"run", "ride", "walk", "hike"};
constexpr std::array MEASURES{"time", "distance", "lifted", "sessions", "self"};

QJsonValue num(std::int64_t value) { return QJsonValue(static_cast<qint64>(value)); }

template <std::size_t N>
QString word(const std::array<const char*, N>& words, int at) { return QString::fromLatin1(words.at(static_cast<std::size_t>(at))); }

template <typename T, std::size_t N>
T fromWord(const std::array<const char*, N>& words, const QJsonValue& value) {
    const auto at = std::ranges::find_if(words, [&](const char* each) { return value.toString() == QLatin1StringView(each); });
    return at == words.end() ? T{} : static_cast<T>(at - words.begin());
}

/// The server takes line breaks but no other control characters, and no halves of a character.
QString clean(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    for (QChar& each : text)
        if (each != QLatin1Char('\n') && each.category() == QChar::Other_Control) each = QLatin1Char(' ');
    return QString::fromUtf8(text.toUtf8()).trimmed();
}

QString hashOf(const QJsonObject& body) {
    const QByteArray text = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QCryptographicHash::hash(text, QCryptographicHash::Sha256).toBase64());
}

QString cut(const QString& text, int most) {
    QString left = clean(text).left(most);
    if (!left.isEmpty() && left.back().isHighSurrogate()) left.chop(1);
    return left;
}

template <typename T, typename Make>
QJsonArray array(const std::vector<T>& all, Make make) {
    QJsonArray result;
    for (const T& each : all) result.append(make(each));
    return result;
}

template <typename T, typename Read>
std::vector<T> listed(const QJsonValue& value, Read read) {
    std::vector<T> all;
    for (const QJsonValue& each : value.toArray())
        if (std::optional<T> one = read(each)) all.push_back(std::move(*one));
    return all;
}

QJsonObject toJson(const Friend& who) { return {{"id", num(who.id)}, {"name", who.name}}; }

std::optional<Friend> person(const QJsonValue& value) {
    const std::int64_t id = value["id"].toInteger();
    if (id <= 0) return std::nullopt;
    return Friend{id, value["name"].toString()};
}

QJsonObject sessionBody(const SharedSession& session) {
    QJsonObject muscles;
    for (const auto& [muscle, sets] : session.muscles) muscles[QString::number(static_cast<int>(muscle))] = sets;
    return {{"cardio", session.cardio},
            {"sport", word(SPORTS, static_cast<int>(session.sport))},
            {"start", num(session.startMs)},
            {"active", num(session.activeMs)},
            {"meters", session.meters},
            {"climb", session.climbMeters},
            {"sets", session.sets},
            {"grams", num(session.grams)},
            {"title", session.title},
            {"note", session.note},
            {"splits", array(session.splits, num)},
            {"route", QString::fromStdString(encodeLines(session.route))},
            {"lines", array(session.lines, [](const SharedSession::Line& line) {
                 return QJsonObject{{"exercise", line.exercise}, {"sets", line.sets}};
             })},
            {"muscles", muscles}};
}

SharedSession readBody(const QJsonValue& body) {
    SharedSession session;
    session.cardio = body["cardio"].toBool(true);
    session.sport = fromWord<Sport>(SPORTS, body["sport"]);
    session.startMs = body["start"].toInteger();
    session.activeMs = body["active"].toInteger();
    session.meters = body["meters"].toDouble();
    session.climbMeters = body["climb"].toDouble();
    session.sets = body["sets"].toInt();
    session.grams = body["grams"].toInteger();
    session.title = body["title"].toString();
    session.note = body["note"].toString();
    for (const QJsonValue& split : body["splits"].toArray()) session.splits.push_back(split.toInteger());
    session.route = decodeLines(body["route"].toString().toStdString());
    session.lines = listed<SharedSession::Line>(body["lines"], [](const QJsonValue& line) {
        return std::optional(SharedSession::Line{line["exercise"].toString(), line["sets"].toString()});
    });
    const QJsonObject muscles = body["muscles"].toObject();
    for (auto it = muscles.begin(); it != muscles.end(); ++it) {
        bool number = false;
        const int muscle = it.key().toInt(&number);
        if (number && muscle >= 0 && muscle < MUSCLES) session.muscles[static_cast<Muscle>(muscle)] = it->toDouble();
    }
    return session;
}

QJsonObject toJson(const SharedSession& session) {
    QJsonObject all = sessionBody(session);
    all["uid"] = session.uid;
    all["who"] = toJson(session.who);
    all["claps"] = session.claps;
    all["clapped"] = session.clapped;
    all["comments"] = session.comments;
    return all;
}

std::optional<SharedSession> readSession(const QJsonValue& value) {
    const auto who = person(value["who"]);
    if (!who || value["uid"].toString().isEmpty()) return std::nullopt;
    SharedSession session = readBody(value);
    session.uid = value["uid"].toString();
    session.who = *who;
    session.claps = std::max(0, value["claps"].toInt());
    session.clapped = value["clapped"].toBool();
    session.comments = std::max(0, value["comments"].toInt());
    return session;
}

QJsonObject toJson(const Comment& comment) {
    return {{"id", num(comment.id)}, {"who", toJson(comment.who)}, {"text", comment.text}, {"at", num(comment.atMs)}};
}

std::optional<Comment> readComment(const QJsonValue& value) {
    const auto who = person(value["who"]);
    if (!who || value["id"].toInteger() <= 0) return std::nullopt;
    return Comment{value["id"].toInteger(), *who, value["text"].toString(), value["at"].toInteger()};
}

QJsonObject toJson(const Standing& standing) { return {{"who", toJson(standing.who)}, {"value", standing.value}}; }

std::optional<Standing> readStanding(const QJsonValue& value) {
    const auto who = person(value["who"]);
    if (!who) return std::nullopt;
    return Standing{*who, value["value"].toDouble()};
}

QJsonObject toJson(const Challenge& challenge);
QJsonObject toJson(const Plan& plan);

template <typename T>
QJsonArray toArray(const std::vector<T>& all) {
    return array(all, [](const T& each) { return toJson(each); });
}

QJsonObject toJson(const Challenge& challenge) {
    return {{"id", num(challenge.id)}, {"title", challenge.title}, {"measure", word(MEASURES, static_cast<int>(challenge.measure))},
            {"start", num(challenge.startMs)}, {"end", num(challenge.endMs)}, {"mine", challenge.mine},
            {"joined", challenge.joined}, {"standings", toArray(challenge.standings)}};
}

std::optional<Challenge> readChallenge(const QJsonValue& value) {
    if (value["id"].toInteger() <= 0) return std::nullopt;
    return Challenge{value["id"].toInteger(), value["title"].toString(), fromWord<Measure>(MEASURES, value["measure"]),
                     value["start"].toInteger(), value["end"].toInteger(), value["mine"].toBool(), value["joined"].toBool(),
                     listed<Standing>(value["standings"], readStanding)};
}

QJsonObject planBody(const Plan& plan) {
    std::vector<PlannedExercise> exercises = plan.exercises;
    std::erase_if(exercises, [](const PlannedExercise& each) { return clean(each.name).isEmpty(); });
    if (exercises.size() > MOST_PLANNED) exercises.resize(MOST_PLANNED);
    return {{"title", cut(plan.title, MOST_TITLE)},
            {"at", plan.atMs ? num(*plan.atMs) : QJsonValue()},
            {"cardio", plan.cardio},
            {"sport", word(SPORTS, static_cast<int>(plan.sport))},
            {"meters", plan.meters},
            {"exercises", array(exercises, [](const PlannedExercise& each) {
                 return QJsonObject{{"name", cut(each.name, MOST_TITLE)}, {"sets", each.sets}};
             })}};
}

QJsonObject toJson(const Plan& plan) {
    QJsonObject all = planBody(plan);
    all["id"] = num(plan.id);
    all["who"] = toJson(plan.who);
    all["going"] = toArray(plan.going);
    all["me"] = plan.imGoing;
    return all;
}

std::optional<Plan> readPlan(const QJsonValue& value) {
    const auto who = person(value["who"]);
    if (!who || value["id"].toInteger() <= 0) return std::nullopt;
    Plan plan;
    plan.id = value["id"].toInteger();
    plan.who = *who;
    plan.title = value["title"].toString();
    if (value["at"].isDouble()) plan.atMs = value["at"].toInteger();
    plan.cardio = value["cardio"].toBool();
    plan.sport = fromWord<Sport>(SPORTS, value["sport"]);
    plan.meters = value["meters"].toDouble();
    plan.exercises = listed<PlannedExercise>(value["exercises"], [](const QJsonValue& each) {
        return std::optional(PlannedExercise{each["name"].toString(), std::clamp(each["sets"].toInt(4), 1, 100)});
    });
    plan.going = listed<Friend>(value["going"], person);
    plan.imGoing = value["me"].toBool();
    return plan;
}

/// What the server said last.
struct Picture {
    Friend me{.me = true};
    QString code;
    std::vector<Friend> friends;
    std::vector<SharedSession> feed;
    bool more = false;
    std::map<Measure, std::vector<Standing>> boards;
    std::vector<Challenge> challenges;
    std::vector<Plan> plans;
    std::map<QString, std::vector<Comment>> comments;
    /// Every session of mine the server is known to have, and when it started.
    std::map<QString, std::int64_t> shared;
    /// Whether that is all of them.
    bool listed = false;

    SharedSession* session(const QString& uid) {
        const auto at = std::ranges::find(feed, uid, &SharedSession::uid);
        return at == feed.end() ? nullptr : &*at;
    }
    void forgetSession(const QString& uid) {
        std::erase_if(feed, [&](const SharedSession& each) { return each.uid == uid; });
        comments.erase(uid);
        shared.erase(uid);
    }
    void sort() {
        std::ranges::stable_sort(feed, std::greater{}, &SharedSession::startMs);
    }
    /// Marks everyone who is me, under my latest name.
    void stamp() {
        const auto each = [this](Friend& who) {
            who.me = who.me || (me.id != 0 && who.id == me.id);
            if (who.me && !me.name.isEmpty()) who.name = me.name;
        };
        for (SharedSession& one : feed) each(one.who);
        for (auto& [measure, board] : boards)
            for (Standing& one : board) each(one.who);
        for (Challenge& challenge : challenges)
            for (Standing& one : challenge.standings) each(one.who);
        for (Plan& plan : plans) {
            each(plan.who);
            for (Friend& one : plan.going) each(one);
        }
        for (auto& [uid, list] : comments)
            for (Comment& one : list) each(one.who);
    }
};

QJsonObject toJson(const Picture& picture) {
    std::vector<SharedSession> feed = picture.feed;
    if (feed.size() > KEPT_SESSIONS) feed.resize(KEPT_SESSIONS);
    QJsonObject boards;
    for (const auto& [measure, board] : picture.boards) boards[word(MEASURES, static_cast<int>(measure))] = toArray(board);
    QJsonObject comments;
    for (const SharedSession& each : feed)
        if (const auto found = picture.comments.find(each.uid); found != picture.comments.end()) comments[each.uid] = toArray(found->second);
    QJsonObject shared;
    for (const auto& [uid, start] : picture.shared) shared[uid] = num(start);
    return {{"me", toJson(picture.me)}, {"code", picture.code}, {"friends", toArray(picture.friends)}, {"feed", toArray(feed)},
            {"more", picture.more || picture.feed.size() > KEPT_SESSIONS}, {"boards", boards},
            {"challenges", toArray(picture.challenges)}, {"plans", toArray(picture.plans)}, {"comments", comments}, {"shared", shared}, {"listed", picture.listed}};
}

std::map<Measure, std::vector<Standing>> readBoards(const QJsonValue& value) {
    std::map<Measure, std::vector<Standing>> boards;
    for (std::size_t i = 0; i < MEASURES.size(); ++i)
        boards[static_cast<Measure>(i)] = listed<Standing>(value[QLatin1StringView(MEASURES[i])], readStanding);
    return boards;
}

Picture readPicture(const QJsonObject& value) {
    Picture picture;
    if (const auto me = person(value["me"])) picture.me = {me->id, me->name, true};
    picture.code = value["code"].toString();
    picture.friends = listed<Friend>(value["friends"], person);
    picture.feed = listed<SharedSession>(value["feed"], readSession);
    picture.sort();
    picture.more = value["more"].toBool();
    picture.boards = readBoards(value["boards"]);
    picture.challenges = listed<Challenge>(value["challenges"], readChallenge);
    picture.plans = listed<Plan>(value["plans"], readPlan);
    const QJsonObject comments = value["comments"].toObject();
    for (auto it = comments.begin(); it != comments.end(); ++it) picture.comments[it.key()] = listed<Comment>(it.value(), readComment);
    const QJsonObject shared = value["shared"].toObject();
    for (auto it = shared.begin(); it != shared.end(); ++it) picture.shared[it.key()] = it->toInteger();
    picture.listed = value["listed"].toBool();
    return picture;
}

/// A session as it was last sent.
struct Sent {
    QString hash;
    /// Of what a run's body is made from, which is quicker to know than the body.
    QString from;
};

enum class Act { Name, Share, Unshare, Clap, Comment, RemoveComment, RemoveFriend, JoinChallenge, RemoveChallenge, JoinPlan, RemovePlan };
constexpr int ACTS = 11;

/// Something done here that the server may not know yet.
struct Op {
    std::int64_t number = 0;
    Act act = Act::Name;
    QString uid;
    /// Of the friend, challenge, plan or comment. A comment without an answer yet goes by its negative number.
    std::int64_t id = 0;
    bool on = false;
    QString text;
    std::int64_t atMs = 0;
    QJsonObject body;
    /// Sent before, so the server may have it although no answer came.
    bool tried = false;
    /// The newest comment known when this one was first sent.
    std::int64_t after = 0;

    int tries = 0;
    qint64 due = 0;

    bool sameThing(const Op& other) const { return act == other.act && uid == other.uid && id == other.id; }
    /// Ops of one lane are sent in their order.
    QString lane() const {
        switch (act) {
        case Act::Name: return QStringLiteral("me");
        case Act::RemoveFriend: return QStringLiteral("friend %1").arg(id);
        case Act::JoinChallenge:
        case Act::RemoveChallenge: return QStringLiteral("challenge %1").arg(id);
        case Act::JoinPlan:
        case Act::RemovePlan: return QStringLiteral("plan %1").arg(id);
        default: return QStringLiteral("session ") + uid;
        }
    }
    /// Whether a later one leaves nothing of this one.
    bool replacedBy(const Op& later) const {
        const auto sharing = [](const Op& op) { return op.act == Act::Share || op.act == Act::Unshare; };
        if (sharing(*this) && sharing(later)) return uid == later.uid;
        return sameThing(later) && (act == Act::Name || act == Act::Clap || act == Act::JoinChallenge || act == Act::JoinPlan);
    }
    bool deletes() const {
        return act == Act::Unshare || act == Act::RemoveComment || act == Act::RemoveFriend || act == Act::RemoveChallenge ||
               act == Act::RemovePlan;
    }
};

QJsonObject toJson(const Op& op) {
    return {{"number", num(op.number)}, {"act", static_cast<int>(op.act)}, {"uid", op.uid}, {"id", num(op.id)}, {"on", op.on},
            {"text", op.text}, {"at", num(op.atMs)}, {"body", op.body}, {"tried", op.tried}, {"after", num(op.after)}};
}

std::optional<Op> readOp(const QJsonValue& value) {
    const int act = value["act"].toInt(-1);
    if (act < 0 || act >= ACTS || value["number"].toInteger() <= 0) return std::nullopt;
    Op op;
    op.number = value["number"].toInteger();
    op.act = static_cast<Act>(act);
    op.uid = value["uid"].toString();
    op.id = value["id"].toInteger();
    op.on = value["on"].toBool();
    op.text = value["text"].toString();
    op.atMs = value["at"].toInteger();
    op.body = value["body"].toObject();
    op.tried = value["tried"].toBool();
    op.after = value["after"].toInteger();
    return op;
}

template <typename T>
bool hasId(const std::vector<T>& all, std::int64_t id) {
    return std::ranges::find(all, id, &T::id) != all.end();
}

template <typename T>
void eraseId(std::vector<T>& all, std::int64_t id) {
    std::erase_if(all, [id](const T& each) { return each.id == id; });
}

void eraseWho(std::vector<Standing>& all, std::int64_t id) {
    std::erase_if(all, [id](const Standing& each) { return each.who.id == id; });
}

void apply(Picture& picture, const Op& op) {
    switch (op.act) {
    case Act::Name: picture.me.name = op.text; break;
    case Act::Share: {
        SharedSession session = readBody(op.body);
        session.uid = op.uid;
        session.who = picture.me;
        const std::int64_t edge = picture.feed.empty() ? 0 : picture.feed.back().startMs;
        if (SharedSession* old = picture.session(op.uid)) {
            session.claps = old->claps;
            session.clapped = old->clapped;
            session.comments = old->comments;
            *old = std::move(session);
        } else if (!picture.more || session.startMs >= edge) {
            // One from further back would leave a hole before it; it comes with its own page.
            picture.feed.push_back(std::move(session));
        }
        picture.sort();
        picture.shared[op.uid] = op.body["start"].toInteger();
        break;
    }
    case Act::Unshare: picture.forgetSession(op.uid); break;
    case Act::Clap:
        if (SharedSession* session = picture.session(op.uid); session && session->clapped != op.on) {
            session->clapped = op.on;
            session->claps = std::max(0, session->claps + (op.on ? 1 : -1));
        }
        break;
    case Act::Comment: {
        std::vector<Comment>& list = picture.comments[op.uid];
        if (hasId(list, op.id)) break;
        list.push_back({op.id, picture.me, op.text, op.atMs});
        if (SharedSession* session = picture.session(op.uid)) ++session->comments;
        break;
    }
    case Act::RemoveComment:
        if (const auto list = picture.comments.find(op.uid);
            list != picture.comments.end() && hasId(list->second, op.id)) {
            eraseId(list->second, op.id);
            if (SharedSession* session = picture.session(op.uid)) session->comments = std::max(0, session->comments - 1);
        }
        break;
    case Act::RemoveFriend:
        eraseId(picture.friends, op.id);
        std::erase_if(picture.feed, [&](const SharedSession& each) { return each.who.id == op.id; });
        for (auto& [measure, board] : picture.boards) eraseWho(board, op.id);
        for (Challenge& challenge : picture.challenges) eraseWho(challenge.standings, op.id);
        std::erase_if(picture.plans, [&](const Plan& each) { return each.who.id == op.id; });
        for (Plan& plan : picture.plans) eraseId(plan.going, op.id);
        break;
    case Act::JoinChallenge:
        for (Challenge& challenge : picture.challenges) {
            if (challenge.id != op.id) continue;
            challenge.joined = op.on;
            if (!op.on) eraseWho(challenge.standings, picture.me.id);
        }
        break;
    case Act::RemoveChallenge: eraseId(picture.challenges, op.id); break;
    case Act::JoinPlan:
        for (Plan& plan : picture.plans) {
            if (plan.id != op.id || plan.imGoing == op.on) continue;
            plan.imGoing = op.on;
            eraseId(plan.going, picture.me.id);
            if (op.on) plan.going.push_back(picture.me);
        }
        break;
    case Act::RemovePlan: eraseId(picture.plans, op.id); break;
    }
}

enum class Part { Me, People, Feed, Boards, Challenges, Plans, Mine };
constexpr std::array PARTS{Part::Me, Part::People, Part::Feed, Part::Boards, Part::Challenges, Part::Plans, Part::Mine};

std::set<Part> touchedBy(Act act) {
    switch (act) {
    case Act::Name: return {Part::Me};
    case Act::Share:
    case Act::Unshare: return {Part::Feed, Part::Boards, Part::Challenges, Part::Mine};
    case Act::Clap:
    case Act::Comment:
    case Act::RemoveComment: return {Part::Feed};
    case Act::RemoveFriend: return {Part::People, Part::Feed, Part::Boards, Part::Challenges, Part::Plans};
    case Act::JoinChallenge:
    case Act::RemoveChallenge: return {Part::Challenges};
    case Act::JoinPlan:
    case Act::RemovePlan: return {Part::Plans};
    }
    return {};
}

bool good(const Account::Answer& answer) { return answer.status >= 200 && answer.status < 300; }
/// Nothing is wrong with what was sent; the same may work later.
bool passing(const Account::Answer& answer) {
    return answer.status < 200 || (answer.status >= 300 && answer.status < 400) || answer.status == 408 || answer.status == 429 ||
           answer.status >= 500;
}

QString refusal(const Op& op, const Account::Answer& answer) {
    const QString error = answer.error();
    if (error == QLatin1StringView("name") && op.act != Act::Name) return QStringLiteral("Choose a name first, then try again.");
    switch (op.act) {
    case Act::Name: return QStringLiteral("That name does not work. Try another one.");
    case Act::Share:
        if (answer.status == 409) return QStringLiteral("This session was already shared from another account.");
        return QStringLiteral("The session could not be shared.");
    case Act::Unshare: return QStringLiteral("The session could not be taken back.");
    case Act::Clap:
    case Act::Comment:
        if (answer.status == 404) return QStringLiteral("That session is no longer shared.");
        if (error == QLatin1StringView("full")) return QStringLiteral("There is no room for more comments here.");
        return op.act == Act::Clap ? QStringLiteral("The clap could not be sent.") : QStringLiteral("The comment could not be sent.");
    case Act::JoinChallenge: return QStringLiteral("That challenge is no longer there.");
    case Act::JoinPlan: return QStringLiteral("That plan is no longer there.");
    default: return QStringLiteral("That could not be removed.");
    }
}

QString troubleWith(const Account::Answer& answer) {
    if (answer.status == 429) return QStringLiteral("Too much at once. Try again in a few minutes.");
    return QStringLiteral("The server has a problem right now. Showing what was here last.");
}

Lines routeToShow(const Course& course, const std::vector<Fix>& fixes, int homeCut) {
    Lines lines = course.lines;
    if (homeCut > 0 && !fixes.empty()) {
        // Rounding moves a point by up to a metre.
        const double meters = homeCut + 1;
        lines = withoutEnds(lines, meters);
        // The run is measured without vague points and pauses, so the door can lie beyond its ends.
        lines.insert(lines.begin(), std::vector<Fix>{fixes.front()});
        lines.push_back(std::vector<Fix>{fixes.back()});
        lines = withoutEnds(lines, meters);
    }
    std::size_t most = ROUTE_POINTS;
    Lines shown = simplified(lines, most);
    while (most > 2 && encodeLines(shown).size() > MOST_ROUTE) shown = simplified(lines, most /= 2);
    if (encodeLines(shown).size() > MOST_ROUTE) shown.clear();
    return shown;
}

bool counts(const GymSet& set) { return set.kind != SetKind::WarmUp && (set.reps.value_or(0) > 0 || set.seconds.value_or(0) > 0); }

/// "80 kg × 8, 8 · 75 kg × 7"
QString setsText(const std::vector<GymSet>& sets) {
    QStringList groups;
    std::int64_t weight = -1;
    for (const GymSet& set : sets) {
        if (!counts(set)) continue;
        const int seconds = set.seconds.value_or(0);
        const QString done = set.reps.value_or(0) > 0
            ? QString::number(*set.reps)
            : QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
        const std::int64_t grams = std::max<std::int64_t>(0, set.grams.value_or(0));
        if (!groups.isEmpty() && grams == weight) {
            groups.back() += QStringLiteral(", ") + done;
        } else {
            groups << (grams > 0 ? QStringLiteral("%1 kg × %2").arg(QString::number(static_cast<double>(grams) / 1000, 'g', 9), done) : done);
        }
        weight = grams;
    }
    return cut(groups.join(QStringLiteral(" · ")), MOST_SETS_TEXT);
}

/// The workouts these exercises came from: the one with most of them, then any other of which half was done.
QString workoutNames(const GymStore& gym, std::set<QString> done) {
    QStringList names;
    auto workouts = gym.workouts();
    while (!done.empty() && !workouts.empty()) {
        std::size_t best = 0;
        std::size_t most = 0;
        std::size_t size = 0;
        for (std::size_t i = 0; i < workouts.size(); ++i) {
            const auto exercises = gym.exercises(workouts[i].id);
            const auto common = static_cast<std::size_t>(
                std::ranges::count_if(exercises, [&](const GymExercise& each) { return done.contains(each.name.toLower()); }));
            if (common > most || (common == most && common > 0 && exercises.size() < size)) {
                best = i;
                most = common;
                size = exercises.size();
            }
        }
        if (most == 0 || (!names.isEmpty() && most * 2 < size)) break;
        names << workouts[best].name;
        for (const GymExercise& each : gym.exercises(workouts[best].id)) done.erase(each.name.toLower());
        workouts.erase(workouts.begin() + static_cast<std::ptrdiff_t>(best));
    }
    return names.join(QStringLiteral(", "));
}

}  // namespace

struct Friends::Private {
    Friends& q;
    Account& account;
    FixStore& runs;
    GymStore& gym;
    QString path;
    std::int64_t firstWait;

    /// Answers to an earlier account are for nobody.
    int turn = 0;
    QString whose;
    Picture base;
    /// The base with everything that waits done to it; this is what shows.
    Picture shown;
    std::vector<Op> ops;
    /// Of my sessions, by uid.
    std::map<QString, Sent> sent;
    struct Looked {
        std::int64_t runs = 0;
        std::int64_t gym = 0;
        std::vector<QString> uids;
        bool operator==(const Looked&) const = default;
    };
    std::optional<Looked> caughtUp;
    std::int64_t lastNumber = 0;

    /// What was asked for, and whether the answer will be too old to use.
    std::map<Part, bool> asked;
    std::map<QString, bool> askedComments;
    std::set<QString> doing;
    bool loadingMore = false;
    /// The feed is from this start of the app and not from the file.
    bool feedSeen = false;
    bool missed = false;
    bool offline = false;
    bool unsaved = false;
    QString problem;

    std::int64_t sending = 0;
    std::set<Part> answeredMeanwhile;
    int failures = 0;
    qint64 heldUntil = 0;
    double burst = BURST;
    qint64 burstAt = 0;
    bool heldByServer = false;
    QElapsedTimer clock;
    QTimer retry;

    Private(Friends& friends, Account& a, FixStore& r, GymStore& g, QString p, int wait)
        : q(friends), account(a), runs(r), gym(g), path(std::move(p)), firstWait(std::max(1, wait)), whose(signedInAs()) {
        clock.start();
        retry.setSingleShot(true);
        connect(&retry, &QTimer::timeout, &q, [this] { pump(); });
        connect(&account, &Account::changed, &q, [this] { accountChanged(); });
        load();
    }

    QString signedInAs() const { return account.signedIn() ? account.email() : QString(); }

    void load() {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return;
        const QJsonObject kept = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        if (whose.isEmpty() || kept["version"].toInt() != VERSION || kept["account"].toString() != whose) {
            QFile::remove(path);
            return;
        }
        base = readPicture(kept["seen"].toObject());
        ops = listed<Op>(kept["waiting"], readOp);
        const QJsonObject before = kept["sent"].toObject();
        for (auto it = before.begin(); it != before.end(); ++it) sent[it.key()] = {it->toObject()["hash"].toString(), it->toObject()["from"].toString()};
        for (const Op& op : ops) lastNumber = std::max(lastNumber, op.number);
        // One can have been on its way when the app was closed.
        for (std::size_t i = 0; i < ops.size(); ++i) while (settleOn(ops[i])) {}
        rebuild();
        if (!ops.empty()) retry.start(0);
    }

    void store() {
        unsaved = false;
        if (whose.isEmpty()) return;
        QDir().mkpath(QFileInfo(path).path());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return;
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        QJsonObject last;
        for (const auto& [uid, each] : sent) last[uid] = QJsonObject{{"hash", each.hash}, {"from", each.from}};
        const QJsonObject all{{"version", VERSION}, {"account", whose}, {"seen", toJson(base)}, {"waiting", toArray(ops)}, {"sent", last}};
        file.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
        file.commit();
    }

    void rebuild() {
        shown = base;
        for (const Op& op : ops) apply(shown, op);
        shown.stamp();
    }

    void accountChanged() {
        const QString now = signedInAs();
        if (now == whose) return;
        ++turn;
        whose = now;
        base = {};
        ops.clear();
        sent.clear();
        caughtUp.reset();
        asked.clear();
        askedComments.clear();
        doing.clear();
        loadingMore = feedSeen = missed = offline = unsaved = heldByServer = false;
        problem.clear();
        sending = 0;
        failures = 0;
        heldUntil = 0;
        retry.stop();
        rebuild();
        QFile::remove(path);
        if (account.signedIn()) refresh();
        emit q.changed();
    }

    void request(const QByteArray& method, const QString& to, const QJsonObject& body, Account::Done done) {
        account.request(method, to, body, &q, [this, asking = turn, done = std::move(done)](const Account::Answer& answer) {
            if (asking == turn) done(answer);
        }, TIMEOUT_MS);
    }

    bool busy() const { return !asked.empty() || !askedComments.empty() || !doing.empty() || loadingMore; }

    // What friends did

    static QString pathOf(Part part) {
        switch (part) {
        case Part::Me: return QStringLiteral("/v1/me");
        case Part::People: return QStringLiteral("/v1/friends");
        case Part::Feed: return QStringLiteral("/v1/feed");
        case Part::Boards: return QStringLiteral("/v1/boards");
        case Part::Challenges: return QStringLiteral("/v1/challenges");
        case Part::Plans: return QStringLiteral("/v1/plans");
        case Part::Mine: return QStringLiteral("/v1/sessions");
        }
        return {};
    }

    void refresh() {
        if (!account.signedIn()) return;
        problem.clear();
        if (!heldByServer) heldUntil = 0;
        for (Op& op : ops) op.due = 0;
        for (const Part part : PARTS)
            if (!asked.contains(part)) ask(part);
        pump();
    }

    /// Something changed there, so an answer already on its way does not count.
    void askAgain(Part part) {
        if (const auto found = asked.find(part); found != asked.end()) found->second = true;
        else ask(part);
    }

    void ask(Part part) {
        asked[part] = false;
        request("GET", pathOf(part), {}, [this, part](const Account::Answer& answer) {
            const bool old = asked[part];
            const bool listed = base.listed;
            asked.erase(part);
            if (old) {
                ask(part);
                return;
            }
            if (sending != 0) answeredMeanwhile.insert(part);
            if (answer.status == 0) {
                missed = true;
            } else if (!good(answer) || !take(part, answer.body)) {
                problem = troubleWith(answer);
            } else {
                rebuild();
                unsaved = true;
            }
            if (answer.status != 0) connected();
            if (asked.empty()) {
                offline = std::exchange(missed, false);
                if (unsaved) store();
            }
            if (base.listed && !listed) firstListed();
            emit q.changed();
        });
    }

    /// What was decided about my sessions before it was known which of them the server has.
    void firstListed() {
        bool queue = false;
        const bool due = gym.setting(CUT_DUE, 0) != 0;
        std::map<QString, std::int64_t> known;
        if (due)
            for (const Recording& each : runs.finished()) known[each.uid] = each.id;
        for (const QString& uid : mine()) {
            const bool back = withdrawn(uid) && q.state(uid) == ShareState::Shared;
            if (back) unshare(uid);
            else if (const auto run = known.find(uid); run != known.end()) shareRun(run->second);
            else continue;
            queue = true;
        }
        if (due) gym.set(CUT_DUE, 0);
        if (queue) queued();
        catchUp();
    }

    static QByteArray withdrawnKey(const QString& uid) { return WITHDRAWN + uid.toUtf8(); }
    bool withdrawn(const QString& uid) const { return gym.setting(withdrawnKey(uid).constData(), 0) != 0; }
    void setWithdrawn(const QString& uid, bool on) {
        if (on != withdrawn(uid)) gym.set(withdrawnKey(uid).constData(), on ? 1 : 0);
    }

    /// False for an answer that does not read, which changes nothing.
    bool take(Part part, const QJsonObject& body) {
        switch (part) {
        case Part::Me:
            if (body["id"].toInteger() <= 0) return false;
            base.me = {body["id"].toInteger(), body["name"].toString(), true};
            base.code = body["code"].toString();
            learnShared();
            return true;
        case Part::People:
            if (!body["friends"].isArray()) return false;
            base.friends = listed<Friend>(body["friends"], person);
            dropStrangers();
            return true;
        case Part::Feed: return takeFeed(body);
        case Part::Boards:
            if (!body["boards"].isObject()) return false;
            base.boards = readBoards(body["boards"]);
            return true;
        case Part::Challenges:
            if (!body["challenges"].isArray()) return false;
            base.challenges = listed<Challenge>(body["challenges"], readChallenge);
            return true;
        case Part::Plans:
            if (!body["plans"].isArray()) return false;
            base.plans = listed<Plan>(body["plans"], readPlan);
            return true;
        case Part::Mine:
            if (!body["sessions"].isArray()) return false;
            base.shared.clear();
            for (const QJsonValue& each : body["sessions"].toArray())
                if (const QString uid = each["uid"].toString(); !uid.isEmpty()) base.shared[uid] = each["start"].toInteger();
            base.listed = true;
            return true;
        }
        return false;
    }

    bool takeFeed(const QJsonObject& body) {
        if (!body["sessions"].isArray()) return false;
        std::vector<SharedSession> page = listed<SharedSession>(body["sessions"], readSession);
        const bool more = body["more"].toBool() && !page.empty();
        std::int64_t edge = std::numeric_limits<std::int64_t>::min();
        bool joins = false;
        if (more) {
            const SharedSession& last = *std::ranges::min_element(page, {}, &SharedSession::startMs);
            edge = last.startMs;
            joins = base.session(last.uid) != nullptr;
        }
        std::set<QString> uids;
        for (const SharedSession& each : page) uids.insert(each.uid);
        std::erase_if(base.shared, [&](const auto& each) { return each.second > edge && !uids.contains(each.first); });

        std::vector<SharedSession> older;
        // Older pages stay only when nothing can be missing in between.
        if (joins && feedSeen)
            for (SharedSession& each : base.feed)
                if (each.startMs < edge && !uids.contains(each.uid)) older.push_back(std::move(each));
        if (older.empty()) base.more = more;
        feedSeen = true;
        base.feed = std::move(page);
        std::ranges::move(older, std::back_inserter(base.feed));
        base.sort();
        learnShared();
        return true;
    }

    void learnShared() {
        if (base.me.id == 0) return;
        for (const SharedSession& each : base.feed)
            if (each.who.id == base.me.id) base.shared[each.uid] = each.startMs;
    }

    void dropStrangers() {
        if (base.me.id == 0) return;
        std::set<std::int64_t> known{base.me.id};
        for (const Friend& each : base.friends) known.insert(each.id);
        std::erase_if(base.feed, [&](const SharedSession& each) { return !known.contains(each.who.id); });
    }

    void loadMore() {
        if (!account.signedIn() || loadingMore || !base.more || base.feed.empty()) return;
        loadingMore = true;
        problem.clear();
        const std::int64_t before = base.feed.back().startMs;
        request("GET", QStringLiteral("/v1/feed?before=%1").arg(before), {}, [this, before](const Account::Answer& answer) {
            loadingMore = false;
            if (answer.status == 0) {
                offline = true;
            } else if (!good(answer) || !answer.body["sessions"].isArray()) {
                problem = troubleWith(answer);
            } else if (!base.feed.empty() && base.feed.back().startMs == before) {
                const std::size_t had = base.feed.size();
                for (SharedSession& each : listed<SharedSession>(answer.body["sessions"], readSession))
                    if (!base.session(each.uid)) base.feed.push_back(std::move(each));
                base.more = answer.body["more"].toBool() && base.feed.size() > had;
                base.sort();
                learnShared();
                rebuild();
                store();
            }
            if (answer.status != 0) connected();
            emit q.changed();
        });
        emit q.changed();
    }

    void loadComments(const QString& uid) {
        if (!account.signedIn() || uid.isEmpty() || askedComments.contains(uid)) return;
        askedComments[uid] = false;
        request("GET", commentsPath(uid), {}, [this, uid](const Account::Answer& answer) {
            const bool old = askedComments[uid];
            askedComments.erase(uid);
            if (old) {
                loadComments(uid);
                return;
            }
            if (answer.status == 0) {
                offline = true;
            } else if (answer.status == 404) {
                base.forgetSession(uid);
                problem = QStringLiteral("That session is no longer shared.");
            } else if (!good(answer) || !answer.body["comments"].isArray()) {
                problem = troubleWith(answer);
            } else {
                takeComments(uid, answer.body);
            }
            if (answer.status != 0) connected();
            rebuild();
            store();
            emit q.commentsChanged(uid);
            emit q.changed();
        });
    }

    static QString commentsPath(const QString& uid) { return QStringLiteral("/v1/sessions/%1/comments").arg(uid); }

    void takeComments(const QString& uid, const QJsonObject& body) {
        constexpr int MOST = 200;
        std::vector<Comment>& list = base.comments[uid] = listed<Comment>(body["comments"], readComment);
        if (SharedSession* session = base.session(uid); session && list.size() < MOST) session->comments = static_cast<int>(list.size());
    }

    // What waits to be sent

    void connected() {
        offline = false;
        failures = 0;
        if (heldUntil == 0 || heldByServer) return;
        heldUntil = 0;
        pump();
    }

    Op& put(Op op) {
        op.number = ++lastNumber;
        ops.push_back(std::move(op));
        return ops.back();
    }

    void queued(const QString& commentsOf = {}) {
        problem.clear();
        rebuild();
        store();
        pump();
        if (!commentsOf.isEmpty()) emit q.commentsChanged(commentsOf);
        emit q.changed();
    }

    Op* waiting(const auto& matches) {
        const auto at = std::ranges::find_if(ops, [&](const Op& op) { return op.number != sending && matches(op); });
        return at == ops.end() ? nullptr : &*at;
    }

    void toggle(Op op, bool before) {
        if (!account.signedIn()) return;
        if (Op* old = waiting([&](const Op& each) { return each.sameThing(op); })) {
            op.tried = old->tried;
            std::erase_if(ops, [number = old->number](const Op& each) { return each.number == number; });
        }
        // What is on its way now decides what it will be.
        for (const Op& each : ops)
            if (each.sameThing(op)) before = each.on;
        if (op.tried || op.on != before) put(std::move(op));
        queued();
    }

    void removeThing(Act act, std::int64_t id) {
        if (!account.signedIn()) return;
        Op op{.act = act, .id = id};
        if (std::ranges::any_of(ops, [&](const Op& each) { return each.sameThing(op); })) return;
        std::erase_if(ops, [&](const Op& each) { return each.number != sending && each.lane() == op.lane(); });
        put(std::move(op));
        queued();
    }

    void share(const QString& uid, const QJsonObject& body, const QString& from = {}) {
        sent[uid] = {hashOf(body), from};
        Op op{.act = Act::Share, .uid = uid, .body = body};
        if (Op* old = waiting([&](const Op& each) { return op.replacedBy(each); })) {
            op.number = old->number;
            *old = std::move(op);
        } else {
            put(std::move(op));
        }
    }

    void unshare(const QString& uid) {
        sent.erase(uid);
        std::erase_if(ops, [&](const Op& each) { return each.number != sending && each.uid == uid; });
        if (!std::ranges::any_of(ops, [&](const Op& each) { return each.uid == uid && each.act == Act::Unshare; }))
            put({.act = Act::Unshare, .uid = uid});
    }

    std::int64_t waitAfter(int tries) const {
        return std::min(LONGEST_WAIT_MS, firstWait << std::min(tries, 20));
    }

    void pump() {
        if (sending != 0 || ops.empty() || !account.signedIn()) return;
        const qint64 now = clock.elapsed();
        if (heldUntil > now) {
            retry.start(static_cast<int>(heldUntil - now));
            return;
        }
        heldUntil = 0;
        heldByServer = false;
        std::set<QString> blocked;
        qint64 next = -1;
        for (Op& op : ops) {
            const QString lane = op.lane();
            if (blocked.contains(lane)) continue;
            if (op.due <= now) {
                // One a second by default, after the first few.
                const double gap = std::max(1.0, static_cast<double>(firstWait) / 2);
                burst = std::min<double>(BURST, burst + static_cast<double>(now - burstAt) / gap);
                burstAt = now;
                if (burst < 1) {
                    retry.start(static_cast<int>(std::ceil((1 - burst) * gap)));
                    return;
                }
                burst -= 1;
                send(op);
                return;
            }
            next = next < 0 ? op.due : std::min(next, op.due);
            blocked.insert(lane);
            // Without a name nothing else is accepted.
            if (op.act == Act::Name && base.me.name.isEmpty()) break;
        }
        retry.start(static_cast<int>(next - now));
    }

    void send(Op& op) {
        sending = op.number;
        answeredMeanwhile.clear();
        if (op.act == Act::Comment && op.tried) {
            lookForComment(op);
            return;
        }
        if (op.act == Act::Comment)
            for (const Comment& each : base.comments[op.uid]) op.after = std::max(op.after, each.id);
        if (!std::exchange(op.tried, true) && (op.act == Act::Comment || op.act == Act::Clap || op.act == Act::JoinChallenge || op.act == Act::JoinPlan))
            store();
        const auto [method, to, body] = requestFor(op);
        request(method, to, body, [this, number = op.number](const Account::Answer& answer) { settle(number, answer); });
    }

    struct Request {
        QByteArray method;
        QString path;
        QJsonObject body;
    };
    static Request requestFor(const Op& op) {
        const QByteArray toggled = op.on ? "PUT" : "DELETE";
        const QString session = QStringLiteral("/v1/sessions/") + op.uid;
        switch (op.act) {
        case Act::Name: return {"PUT", QStringLiteral("/v1/me"), {{"name", op.text}}};
        case Act::Share: return {"PUT", session, op.body};
        case Act::Unshare: return {"DELETE", session, {}};
        case Act::Clap: return {toggled, session + QStringLiteral("/clap"), {}};
        case Act::Comment: return {"POST", commentsPath(op.uid), {{"text", op.text}}};
        case Act::RemoveComment: return {"DELETE", QStringLiteral("/v1/comments/%1").arg(op.id), {}};
        case Act::RemoveFriend: return {"DELETE", QStringLiteral("/v1/friends/%1").arg(op.id), {}};
        case Act::JoinChallenge: return {toggled, QStringLiteral("/v1/challenges/%1/me").arg(op.id), {}};
        case Act::RemoveChallenge: return {"DELETE", QStringLiteral("/v1/challenges/%1").arg(op.id), {}};
        case Act::JoinPlan: return {toggled, QStringLiteral("/v1/plans/%1/me").arg(op.id), {}};
        case Act::RemovePlan: return {"DELETE", QStringLiteral("/v1/plans/%1").arg(op.id), {}};
        }
        return {};
    }

    /// The last try may have arrived although its answer did not.
    void lookForComment(const Op& op) {
        request("GET", commentsPath(op.uid), {}, [this, number = op.number](const Account::Answer& answer) {
            Op& op = *std::ranges::find(ops, number, &Op::number);
            if (!good(answer) || !answer.body["comments"].isArray()) {
                settle(number, good(answer) ? Account::Answer{500, {}} : answer);
                return;
            }
            constexpr std::int64_t CLOCKS_APART_MS = 600'000;
            for (const Comment& each : listed<Comment>(answer.body["comments"], readComment)) {
                const bool mine = base.me.id == 0 || each.who.id == base.me.id;
                const bool newer = op.after > 0 ? each.id > op.after : each.atMs > op.atMs - CLOCKS_APART_MS;
                if (!mine || !newer || each.text != op.text) continue;
                settle(number, {200, {{"id", num(each.id)}, {"at", num(each.atMs)}}});
                return;
            }
            op.tried = false;
            send(op);
        });
    }

    void settle(std::int64_t number, const Account::Answer& answer) {
        sending = 0;
        const auto at = std::ranges::find(ops, number, &Op::number);
        if (at == ops.end()) return;
        const bool unread = at->act == Act::Comment && good(answer) && answer.body["id"].toInteger() <= 0;
        if (answer.status != 0) {
            offline = false;
            failures = 0;
        }
        if (passing(answer) || unread) {
            tryLater(*at, answer);
            return;
        }
        Op op = std::move(*at);
        ops.erase(at);
        const bool comments = op.act == Act::Comment || op.act == Act::RemoveComment;
        if (good(answer) || (op.deletes() && answer.status == 404)) {
            accepted(op, answer);
        } else {
            refused(op, answer);
        }
        rebuild();
        store();
        pump();
        if (comments) emit q.commentsChanged(op.uid);
        emit q.changed();
    }

    /// The last word on the same thing goes out in the place of one that failed.
    bool settleOn(Op& op) {
        const auto after = std::ranges::find(ops, op.number, &Op::number) + 1;
        const auto later = std::find_if(after, ops.end(), [&](const Op& each) { return op.replacedBy(each); });
        if (later == ops.end()) return false;
        Op last = std::move(*later);
        last.tried = true;
        last.tries = op.tries;
        last.due = op.due;
        op = std::move(last);
        ops.erase(later);
        return true;
    }

    void tryLater(Op& op, const Account::Answer& answer) {
        const bool wasOffline = offline;
        if (answer.status == 0 || answer.status == 429) {
            constexpr int CALM = 5;
            heldByServer = answer.status == 429;
            offline = offline || answer.status == 0;
            heldUntil = clock.elapsed() + waitAfter(heldByServer ? CALM + op.tries++ : failures++);
        } else {
            op.due = clock.elapsed() + waitAfter(op.tries++);
        }
        if (settleOn(op)) store();
        pump();
        if (offline != wasOffline) emit q.changed();
    }

    void accepted(Op& op, const Account::Answer& answer) {
        if (op.act == Act::Comment) {
            const std::int64_t id = answer.body["id"].toInteger();
            for (Op& each : ops)
                if (each.act == Act::RemoveComment && each.id == op.id) each.id = id;
            op.id = id;
            op.atMs = answer.body["at"].toInteger(op.atMs);
        }
        apply(base, op);
        for (const Part part : touchedBy(op.act))
            if (asked.contains(part) || answeredMeanwhile.contains(part)) askAgain(part);
        if (const auto found = askedComments.find(op.uid); found != askedComments.end()) found->second = true;
        if (op.act == Act::JoinChallenge) askAgain(Part::Challenges);
        // The first name brings a code, and a removed friend loses the old one.
        if ((op.act == Act::Name && base.code.isEmpty()) || op.act == Act::RemoveFriend) askAgain(Part::Me);
    }

    void refused(const Op& op, const Account::Answer& answer) {
        problem = refusal(op, answer);
        if (op.act == Act::Comment)
            std::erase_if(ops, [&](const Op& each) { return each.act == Act::RemoveComment && each.id == op.id; });
        if (op.act == Act::Share && !base.shared.contains(op.uid))
            std::erase_if(ops, [&](const Op& each) { return each.uid == op.uid && each.act != Act::Share; });
        if (answer.status != 404) return;
        if (op.act == Act::Clap || op.act == Act::Comment) base.forgetSession(op.uid);
        if (op.act == Act::JoinChallenge) eraseId(base.challenges, op.id);
        if (op.act == Act::JoinPlan) eraseId(base.plans, op.id);
    }

    // What needs an answer at once

    void act(const QString& to, const QJsonObject& body, std::function<void(const QJsonObject&)> done,
             std::function<QString(const Account::Answer&)> why) {
        if (!account.signedIn() || !doing.insert(to).second) return;
        problem.clear();
        request("POST", to, body, [this, to, done = std::move(done), why = std::move(why)](const Account::Answer& answer) {
            doing.erase(to);
            if (good(answer)) {
                done(answer.body);
                rebuild();
                store();
            } else if (answer.status == 0) {
                problem = QStringLiteral("No connection. Try again when there is one.");
            } else if (answer.status >= 500 || answer.status < 400) {
                problem = QStringLiteral("The server has a problem right now. Try again later.");
            } else {
                problem = why(answer);
            }
            if (answer.status != 0) connected();
            emit q.changed();
        });
        emit q.changed();
    }

    void say(const QString& text) {
        problem = text;
        emit q.changed();
    }

    // What this phone shares

    bool mayShare() {
        if (!account.signedIn()) return false;
        if (shown.me.id == 0 || !shown.me.name.isEmpty()) return true;
        say(QStringLiteral("Choose a name first, then share again."));
        return false;
    }

    bool shareRun(std::int64_t id) {
        const auto recording = runs.recording(id);
        if (!recording || recording->uid.isEmpty()) return false;
        share(recording->uid, runBody(*recording), madeFrom(*recording));
        return true;
    }

    QString madeFrom(const Recording& recording) {
        const TrackReport total = runs.summary(recording.id);
        return hashOf({{"form", RUN_FORM}, {"cut", q.homeCut()}, {"sport", static_cast<int>(recording.sport)},
                       {"start", num(recording.startMs)}, {"title", recording.title}, {"note", recording.note},
                       {"meters", std::round(total.meters)}, {"moving", num(total.movingMs)}, {"climb", std::round(total.climbMeters)}});
    }

    QJsonObject runBody(const Recording& recording) const {
        const std::vector<Fix> fixes = runs.fixes(recording.id);
        const Course run = course(fixes, runs.pauses(recording.id), recording.sport, recording.autoPause);
        SharedSession session;
        session.sport = recording.sport;
        session.startMs = std::max<std::int64_t>(0, recording.startMs);
        session.activeMs = std::clamp<std::int64_t>(run.total.movingMs, 0, MOST_ACTIVE_MS);
        session.meters = std::round(run.total.meters);
        session.climbMeters = std::round(run.total.climbMeters);
        session.title = cut(recording.title, MOST_TITLE);
        session.note = cut(recording.note, MOST_NOTE);
        session.splits = splits(run);
        if (session.splits.size() > MOST_SPLITS) session.splits.resize(MOST_SPLITS);
        session.route = routeToShow(run, fixes, q.homeCut());
        return sessionBody(session);
    }

    bool shareDay(const QString& day) {
        const QString uid = gym.uid(day);
        if (uid.isEmpty()) return false;
        if (const auto body = dayBody(day, gym.history(std::numeric_limits<int>::max()))) {
            share(uid, *body);
        } else {
            if (q.state(uid) == ShareState::Private) return false;
            unshare(uid);
        }
        return true;
    }

    /// Nothing for a day without sets.
    std::optional<QJsonObject> dayBody(const QString& day, const std::vector<GymDay>& history) const {
        SharedSession session;
        session.cardio = false;
        std::set<QString> done;
        const auto found = std::ranges::find(history, day, &GymDay::day);
        if (found != history.end()) {
            for (const GymDay::Entry& entry : found->entries) {
                int sets = 0;
                for (const GymSet& set : entry.sets) {
                    if (!counts(set)) continue;
                    ++sets;
                    session.grams += liftedGrams(entry.name, set);
                }
                if (sets == 0) continue;
                session.sets += sets;
                done.insert(entry.name.toLower());
                if (session.lines.size() < MOST_LINES) session.lines.push_back({cut(entry.name, MOST_TITLE), setsText(entry.sets)});
                for (const Muscle muscle : gym.muscles(gym.exercise(entry.name))) session.muscles[muscle] += sets;
                if (const LibraryExercise* known = findExercise(entry.name.toStdString()))
                    for (const Muscle muscle : known->assisting) session.muscles[muscle] += sets / 2.0;
            }
        }
        if (session.sets == 0) return std::nullopt;
        session.startMs = gym.startedMs(day);
        if (session.startMs == 0) session.startMs = QDate::fromString(day, Qt::ISODate).startOfDay().addSecs(12 * 3600).toMSecsSinceEpoch();
        else session.activeMs = gym.activeMs(day);
        session.title = cut(gym.title(day), MOST_TITLE);
        if (session.title.isEmpty()) session.title = cut(workoutNames(gym, std::move(done)), MOST_TITLE);
        session.note = cut(gym.note(day), MOST_NOTE);
        return sessionBody(session);
    }

    /// Of my sessions shared or about to be, the newest first.
    std::vector<QString> mine() const {
        std::map<QString, std::int64_t> all = base.shared;
        for (const Op& op : ops)
            if (op.act == Act::Share) all[op.uid] = op.body["start"].toInteger();
        std::vector<QString> uids;
        for (const auto& [uid, start] : all)
            if (q.state(uid) != ShareState::Private) uids.push_back(uid);
        std::ranges::stable_sort(uids, std::greater{}, [&](const QString& uid) { return all[uid]; });
        return uids;
    }

    void catchUp() {
        if (!account.signedIn()) return;
        Looked now{runs.changes(), gym.changes(), mine()};
        if (now == caughtUp) return;
        std::map<QString, Recording> known;
        for (Recording& each : runs.finished()) known[each.uid] = std::move(each);
        std::optional<std::vector<GymDay>> history;
        bool noted = false;
        bool queue = false;
        int left = CAUGHT_UP_AT_ONCE;
        for (const QString& uid : now.uids) {
            if (left == 0) break;
            if (const auto run = known.find(uid); run != known.end()) {
                const QString from = madeFrom(run->second);
                const auto last = sent.find(uid);
                if (last != sent.end() && last->second.from == from) continue;
                noted = true;
                if (last == sent.end()) {
                    // Sent by another phone or before signing in again; only what changes from now on is known.
                    sent[uid] = {{}, from};
                    continue;
                }
                --left;
                const QJsonObject body = runBody(run->second);
                if (hashOf(body) == last->second.hash) {
                    last->second.from = from;
                } else {
                    share(uid, body, from);
                    queue = true;
                }
            } else if (runs.removed(uid) || gym.removed(uid)) {
                --left;
                unshare(uid);
                queue = true;
            } else if (const QString day = gym.dayOf(uid); !day.isEmpty()) {
                if (!history) history = gym.history(std::numeric_limits<int>::max());
                const auto body = dayBody(day, *history);
                const auto last = sent.find(uid);
                if (body && last == sent.end()) {
                    sent[uid] = {hashOf(*body), {}};
                    noted = true;
                } else if (!body || hashOf(*body) != last->second.hash) {
                    --left;
                    if (body) share(uid, *body);
                    else unshare(uid);
                    queue = true;
                }
            }
        }
        if (left > 0) caughtUp = Looked{runs.changes(), gym.changes(), mine()};
        if (queue) queued();
        else if (noted) store();
    }
};

Friends::Friends(Account& account, FixStore& runs, GymStore& gym, const QString& path, int firstWaitMs)
    : d_(std::make_unique<Private>(*this, account, runs, gym, path, firstWaitMs)) {}

Friends::~Friends() {
    if (d_->unsaved) d_->store();
}

bool Friends::signedIn() const { return d_->account.signedIn(); }
QString Friends::name() const { return d_->shown.me.name; }
QString Friends::code() const { return d_->shown.code; }
std::vector<Friend> Friends::friends() const { return d_->shown.friends; }
std::vector<SharedSession> Friends::feed() const { return d_->shown.feed; }

std::vector<Standing> Friends::board(Measure measure) const {
    const auto found = d_->shown.boards.find(measure);
    return found == d_->shown.boards.end() ? std::vector<Standing>() : found->second;
}

std::vector<Challenge> Friends::challenges() const { return d_->shown.challenges; }
std::vector<Plan> Friends::plans() const { return d_->shown.plans; }

std::vector<Comment> Friends::comments(const QString& uid) const {
    const auto found = d_->shown.comments.find(uid);
    return found == d_->shown.comments.end() ? std::vector<Comment>() : found->second;
}

bool Friends::busy() const { return d_->busy(); }

QString Friends::problem() const {
    if (!d_->problem.isEmpty() || !d_->offline) return d_->problem;
    return d_->base.me.id == 0 ? QStringLiteral("No connection. Your friends show here once there is one.")
                               : QStringLiteral("No connection. Showing what was here last.");
}

void Friends::refresh() {
    if (!signedIn()) return;
    d_->refresh();
    emit changed();
}

void Friends::loadMore() { d_->loadMore(); }
bool Friends::hasMore() const { return d_->base.more; }

void Friends::setName(const QString& name) {
    if (!signedIn()) return;
    const QString chosen = clean(name).simplified();
    if (chosen.isEmpty() || chosen.size() > MOST_NAME) {
        d_->say(QStringLiteral("Choose a name of 1 to 30 letters."));
        return;
    }
    if (chosen == d_->shown.me.name) return;
    std::erase_if(d_->ops, [this](const Op& each) { return each.act == Act::Name && each.number != d_->sending; });
    Op op{.act = Act::Name, .text = chosen};
    op.number = ++d_->lastNumber;
    // Before whatever needs a name, but after one on its way.
    const auto before = std::ranges::find_if(d_->ops, [](const Op& each) { return each.act != Act::Name; });
    d_->ops.insert(before, std::move(op));
    d_->queued();
}

void Friends::renewCode() {
    d_->act(QStringLiteral("/v1/me/code"), {}, [this](const QJsonObject& body) {
        if (const QString code = body["code"].toString(); !code.isEmpty()) d_->base.code = code;
        d_->askAgain(Part::Me);
    }, [](const Account::Answer&) { return QStringLiteral("There is no new code right now. Try again later."); });
}

void Friends::add(const QString& code) {
    if (!signedIn()) return;
    QString plain = code.toUpper();
    plain.removeIf([](QChar each) { return !each.isLetterOrNumber(); });
    if (d_->shown.me.id != 0 && d_->shown.me.name.isEmpty()) {
        d_->say(QStringLiteral("Choose a name first, so your friend knows who you are."));
    } else if (plain.size() != CODE_LENGTH) {
        d_->say(QStringLiteral("A code has 8 letters and digits. Check it with your friend."));
    } else if (plain == d_->shown.code.toUpper()) {
        d_->say(QStringLiteral("That is your own code. Give it to a friend, or type in theirs."));
    } else {
        d_->act(QStringLiteral("/v1/friends"), {{"code", plain}}, [this](const QJsonObject& body) {
            if (const auto fresh = person(body["friend"])) {
                std::erase_if(d_->ops, [&](const Op& each) {
                    return each.act == Act::RemoveFriend && each.id == fresh->id && each.number != d_->sending;
                });
                eraseId(d_->base.friends, fresh->id);
                d_->base.friends.push_back(*fresh);
                std::ranges::sort(d_->base.friends, [](const Friend& a, const Friend& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
            }
            for (const Part part : {Part::People, Part::Feed, Part::Boards, Part::Challenges, Part::Plans}) d_->askAgain(part);
        }, [](const Account::Answer& answer) {
            const QString error = answer.error();
            if (error == QLatin1StringView("self")) return QStringLiteral("That is your own code. Give it to a friend, or type in theirs.");
            if (error == QLatin1StringView("name")) return QStringLiteral("Your name is not saved yet. Try again in a moment.");
            if (error == QLatin1StringView("full")) return QStringLiteral("There is room for 100 friends, and one of you has that many.");
            if (answer.status == 429) return QStringLiteral("Too many tries. Wait an hour.");
            return QStringLiteral("Nobody has that code. Check it with your friend.");
        });
    }
}

void Friends::remove(std::int64_t friendId) { d_->removeThing(Act::RemoveFriend, friendId); }

ShareState Friends::state(const QString& uid) const {
    for (auto op = d_->ops.rbegin(); op != d_->ops.rend(); ++op) {
        if (op->uid != uid) continue;
        if (op->act == Act::Share) return ShareState::Waiting;
        if (op->act == Act::Unshare) return ShareState::Private;
    }
    if (d_->base.shared.contains(uid)) return ShareState::Shared;
    return d_->base.listed || !signedIn() ? ShareState::Private : ShareState::Unknown;
}

void Friends::shareRun(std::int64_t recording) {
    if (!d_->mayShare() || !d_->shareRun(recording)) return;
    d_->setWithdrawn(d_->runs.recording(recording)->uid, false);
    d_->queued();
}

void Friends::shareDay(const QString& day) {
    if (!d_->mayShare() || !d_->shareDay(day)) return;
    d_->setWithdrawn(d_->gym.uid(day), false);
    d_->queued();
}

void Friends::runEnded(std::int64_t recording) {
    const auto run = d_->runs.recording(recording);
    if (run && shareAll() && !d_->withdrawn(run->uid)) shareRun(recording);
}

void Friends::dayEnded(const QString& day) {
    if (shareAll() && !d_->withdrawn(d_->gym.uid(day))) shareDay(day);
}

void Friends::unshare(const QString& uid) {
    if (!signedIn() || uid.isEmpty()) return;
    d_->setWithdrawn(uid, true);
    d_->unshare(uid);
    d_->queued(uid);
}

void Friends::catchUp() { d_->catchUp(); }

bool Friends::shareAll() const { return d_->gym.setting(SHARE_ALL, 0) != 0; }

void Friends::setShareAll(bool on) {
    if (on == shareAll()) return;
    d_->gym.set(SHARE_ALL, on ? 1 : 0);
    emit changed();
}

int Friends::homeCut() const { return static_cast<int>(std::clamp<std::int64_t>(d_->gym.setting(HOME_CUT, 200), 0, MOST_HOME_CUT)); }

void Friends::setHomeCut(int meters) {
    const int wanted = std::clamp(meters, 0, MOST_HOME_CUT);
    if (wanted == homeCut()) return;
    d_->gym.set(HOME_CUT, wanted);
    bool any = false;
    const auto counts = [](ShareState state) { return state == ShareState::Shared || state == ShareState::Waiting; };
    if (!signedIn() || !d_->base.listed) d_->gym.set(CUT_DUE, 1);
    if (signedIn())
        for (const Recording& each : d_->runs.finished())
            if (!each.uid.isEmpty() && counts(state(each.uid))) any = d_->shareRun(each.id) || any;
    if (any) d_->queued();
    else emit changed();
}

void Friends::clap(const QString& uid, bool on) {
    if (uid.isEmpty()) return;
    const SharedSession* session = d_->base.session(uid);
    d_->toggle({.act = Act::Clap, .uid = uid, .on = on}, session && session->clapped);
}

void Friends::loadComments(const QString& uid) { d_->loadComments(uid); }

void Friends::comment(const QString& uid, const QString& text) {
    const QString said = clean(text);
    if (!signedIn() || uid.isEmpty() || said.isEmpty()) return;
    if (said.size() > MOST_NOTE) {
        d_->say(QStringLiteral("That is too long. A comment holds 500 letters."));
        return;
    }
    Op& op = d_->put({.act = Act::Comment, .uid = uid, .text = said, .atMs = QDateTime::currentMSecsSinceEpoch()});
    op.id = -op.number;
    d_->queued(uid);
}

void Friends::removeComment(const QString& uid, std::int64_t comment) {
    if (!signedIn() || comment == 0) return;
    Op op{.act = Act::RemoveComment, .uid = uid, .id = comment};
    if (std::ranges::any_of(d_->ops, [&](const Op& each) { return each.sameThing(op); })) return;
    if (comment < 0) {
        const auto unsent = std::ranges::find_if(d_->ops, [&](const Op& each) { return each.act == Act::Comment && each.id == comment; });
        if (unsent == d_->ops.end()) return;
        if (!unsent->tried && unsent->number != d_->sending) {
            d_->ops.erase(unsent);
            d_->queued(uid);
            return;
        }
    }
    d_->put(std::move(op));
    d_->queued(uid);
}

void Friends::createChallenge(const QString& title, Measure measure, std::int64_t startMs, std::int64_t endMs) {
    if (clean(title).isEmpty()) {
        d_->say(QStringLiteral("Give the challenge a name."));
        return;
    }
    d_->act(QStringLiteral("/v1/challenges"),
            {{"title", cut(title, MOST_TITLE)}, {"measure", word(MEASURES, static_cast<int>(measure))}, {"start", num(startMs)}, {"end", num(endMs)}},
            [this](const QJsonObject&) { d_->askAgain(Part::Challenges); },
            [](const Account::Answer& answer) {
                if (answer.error() == QLatin1StringView("name")) return QStringLiteral("Choose a name first, then try again.");
                if (answer.status == 409) return QStringLiteral("There is no room for more challenges. Remove one first.");
                if (answer.status == 400) return QStringLiteral("Check the dates. A challenge lasts 1 to 92 days and ends in the future.");
                return QStringLiteral("The challenge could not be made. Try again later.");
            });
}

void Friends::joinChallenge(std::int64_t challenge, bool on) {
    const auto found = std::ranges::find(d_->base.challenges, challenge, &Challenge::id);
    d_->toggle({.act = Act::JoinChallenge, .id = challenge, .on = on}, found != d_->base.challenges.end() && found->joined);
}

void Friends::removeChallenge(std::int64_t challenge) { d_->removeThing(Act::RemoveChallenge, challenge); }

void Friends::createPlan(const Plan& plan) {
    d_->act(QStringLiteral("/v1/plans"), planBody(plan), [this](const QJsonObject&) { d_->askAgain(Part::Plans); },
            [](const Account::Answer& answer) {
                if (answer.error() == QLatin1StringView("name")) return QStringLiteral("Choose a name first, then try again.");
                if (answer.status == 409) return QStringLiteral("There is no room for more plans. Remove one first.");
                return QStringLiteral("The plan could not be shared. Check it and try again.");
            });
}

void Friends::joinPlan(std::int64_t plan, bool on) {
    const auto found = std::ranges::find(d_->base.plans, plan, &Plan::id);
    d_->toggle({.act = Act::JoinPlan, .id = plan, .on = on}, found != d_->base.plans.end() && found->imGoing);
}

void Friends::removePlan(std::int64_t plan) { d_->removeThing(Act::RemovePlan, plan); }

}  // namespace hermes

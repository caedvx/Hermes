// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/coach.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

#include <algorithm>
#include <set>

namespace hermes {

namespace {

constexpr int DAYS = 21;
constexpr std::size_t TURNS = 12;
constexpr int TIMEOUT_MS = 90'000;
constexpr int MOST_TOKENS = 6000;
constexpr std::size_t MOST_EXERCISES = 30;
constexpr int MOST_SETS = 20;

constexpr char RULES[] =
    "You are the training help inside Hermes, a phone app for gym and cardio. Answer in the language of the question, "
    "in plain sentences without markdown, headings or emoji, and keep it under 120 words. Weights are in kg. Use the "
    "log below; say so when it does not hold enough to judge from.\n"
    "When asked to plan, change or reorder a workout, put the whole resulting workout in \"workouts\": id is the number "
    "of the workout it changes, or null for a new one, and exercises are all of its exercises in order, also those that "
    "stay the same. Take exercise names letter for letter from the library or from the user's own workouts. The user "
    "sees each suggestion with a button to accept it, so never say that something is changed already. Leave "
    "\"workouts\" empty when nothing should change. You cannot delete workouts or change logged sets.\n"
    "The app can: log sets with last time's numbers filled in, time the rest between sets, show trained muscles, build "
    "workouts from a library under Edit, show history, back up and restore under History, and record runs with GPS "
    "under Record. Do not invent other features.\n"
    "For pain, injury or illness: do not diagnose, advise to stop what hurts, and point to a doctor or "
    "physiotherapist.";

QJsonObject object(QJsonObject properties) {
    QJsonArray names;
    for (const QString& name : properties.keys()) names.append(name);
    return {{"type", "object"}, {"properties", properties}, {"required", names}, {"additionalProperties", false}};
}

QJsonObject list(const QJsonObject& items) { return {{"type", "array"}, {"items", items}}; }

QJsonObject schema() {
    const QJsonObject text{{"type", "string"}};
    const QJsonObject exercise = object({{"name", text}, {"sets", QJsonObject{{"type", "integer"}}}});
    const QJsonObject workout = object({{"id", QJsonObject{{"type", QJsonArray{"integer", "null"}}}},
                                        {"name", text}, {"exercises", list(exercise)}});
    return object({{"reply", text}, {"workouts", list(workout)}});
}

QString text(std::string_view view) { return QString::fromUtf8(view.data(), static_cast<qsizetype>(view.size())); }

QString setLine(const GymSet& set) {
    const QString reps = set.reps ? QString::number(*set.reps) : QStringLiteral("?");
    return set.grams ? QStringLiteral("%1x%2").arg(static_cast<double>(*set.grams) / 1000).arg(reps) : reps + QStringLiteral(" reps");
}

QJsonObject message(const char* role, const QString& content) { return {{"role", role}, {"content", content}}; }

QString planned(const WorkoutPlan& plan) {
    QStringList all;
    for (const PlannedExercise& each : plan.exercises) all << QStringLiteral("%1 x%2").arg(each.name).arg(each.sets);
    return QStringLiteral("\n[Suggested %1: %2]").arg(plan.name, all.join(QStringLiteral(", ")));
}

QString problemFor(int status, const QByteArray& body) {
    const QString code = QJsonDocument::fromJson(body)["error"]["code"].toString();
    if (status == 0) return QStringLiteral("No answer. Check the connection.");
    if (status == 401 || status == 403) return QStringLiteral("OpenAI refused the key.");
    if (code == QLatin1StringView("insufficient_quota")) return QStringLiteral("There is no credit left on the OpenAI account.");
    if (status == 429) return QStringLiteral("Too many questions at once. Try again in a minute.");
    if (status == 404) return QStringLiteral("This key has no access to the model.");
    return QStringLiteral("OpenAI has a problem right now (%1).").arg(status);
}

}  // namespace

QString CoachKey::read() const {
    QFile file(path_);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

bool CoachKey::write(const QString& key) const {
    if (key.trimmed().isEmpty()) return !QFile::exists(path_) || QFile::remove(path_);
    QDir().mkpath(QFileInfo(path_).path());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    file.write(key.trimmed().toUtf8());
    return file.commit();
}

Coach::Coach(GymStore& store, CoachKey key, QUrl endpoint)
    : store_(store), key_(std::move(key)), endpoint_(std::move(endpoint)) {}

bool Coach::setKey(const QString& key) {
    const bool stored = key_.write(key);
    problem_.clear();
    emit changed();
    return stored;
}

QString Coach::context(const GymStore& store, const QString& day) {
    QStringList lines{QStringLiteral("Today is %1.").arg(day), QStringLiteral("Workouts (id, name, exercises x sets):")};
    for (const GymWorkout& workout : store.workouts()) {
        QStringList exercises;
        for (const GymExercise& each : store.exercises(workout.id))
            exercises << QStringLiteral("%1 x%2").arg(each.name).arg(each.sets);
        lines << QStringLiteral("%1, %2: %3").arg(workout.id).arg(workout.name, exercises.join(QStringLiteral(", ")));
    }
    lines << QStringLiteral("Latest sessions (kg x reps):");
    for (const GymDay& session : store.history(DAYS)) {
        QStringList entries;
        for (const GymDay::Entry& entry : session.entries) {
            QStringList sets;
            for (const GymSet& set : entry.sets) sets << setLine(set);
            entries << entry.name + QLatin1Char(' ') + sets.join(QLatin1Char(' '));
        }
        lines << session.day + QStringLiteral(": ") + entries.join(QStringLiteral("; "));
    }
    QStringList muscles;
    const QString weekStart = QDate::fromString(day, Qt::ISODate).addDays(-6).toString(Qt::ISODate);
    for (const auto& [muscle, sets] : store.muscleSets(weekStart))
        muscles << QStringLiteral("%1 %2").arg(text(nameOf(muscle))).arg(sets);
    lines << QStringLiteral("Sets per muscle in the last 7 days: ") +
                 (muscles.empty() ? QStringLiteral("none") : muscles.join(QStringLiteral(", ")));
    QStringList library;
    for (const LibraryExercise& each : exerciseLibrary()) library << text(each.name);
    lines << QStringLiteral("Library: ") + library.join(QStringLiteral(", "));
    return lines.join(QLatin1Char('\n'));
}

void Coach::ask(const QString& question, const QString& day) {
    const QString asked = question.trimmed();
    if (waiting() || asked.isEmpty()) return;
    problem_.clear();
    unanswered_.clear();
    turns_.push_back({true, asked, {}});

    QJsonArray input;
    for (std::size_t i = turns_.size() > TURNS ? turns_.size() - TURNS : 0; i < turns_.size(); ++i) {
        const CoachTurn& turn = turns_[i];
        QString content = turn.text;
        for (const WorkoutPlan& plan : turn.plans) content += planned(plan);
        input.append(message(turn.mine ? "user" : "assistant", content));
    }
    const QJsonObject format{{"type", "json_schema"}, {"name", "answer"}, {"strict", true}, {"schema", schema()}};
    const QJsonObject body{{"model", "gpt-6-luna"},
                           {"store", false},
                           {"reasoning", QJsonObject{{"effort", "low"}}},
                           {"max_output_tokens", MOST_TOKENS},
                           {"instructions", QString::fromUtf8(RULES) + QStringLiteral("\n\n") + context(store_, day)},
                           {"input", input},
                           {"text", QJsonObject{{"format", format}}}};
    QNetworkRequest request(endpoint_);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", "Bearer " + key_.read().toUtf8());
    // The key goes to this address and no other.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(TIMEOUT_MS);
    reply_ = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply_, &QNetworkReply::finished, this, &Coach::finished);
    emit changed();
}

void Coach::finished() {
    QNetworkReply* reply = std::exchange(reply_, nullptr);
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (status == 200 && reply->error() == QNetworkReply::NoError) {
        read(QJsonDocument::fromJson(body).object());
    } else {
        problem_ = problemFor(status == 200 ? 0 : status, body);
    }
    if (!problem_.isEmpty()) {
        unanswered_ = turns_.back().text;
        turns_.pop_back();
    }
    emit changed();
}

void Coach::read(const QJsonObject& body) {
    QString answer;
    for (const QJsonValue& item : body["output"].toArray())
        for (const QJsonValue& part : item["content"].toArray()) {
            if (part["type"] == QLatin1StringView("refusal")) {
                turns_.push_back({false, part["refusal"].toString(), {}});
                return;
            }
            if (part["type"] == QLatin1StringView("output_text")) answer += part["text"].toString();
        }
    const QJsonObject parsed = QJsonDocument::fromJson(answer.toUtf8()).object();
    CoachTurn turn{false, parsed["reply"].toString().trimmed(), {}};
    const auto known = store_.workouts();
    for (const QJsonValue& each : parsed["workouts"].toArray()) {
        WorkoutPlan plan{each["id"].toInteger(0), each["name"].toString().simplified(), {}};
        if (plan.workout != 0 && std::ranges::find(known, plan.workout, &GymWorkout::id) == known.end()) plan.workout = 0;
        std::set<QString> seen;
        for (const QJsonValue& entry : each["exercises"].toArray()) {
            QString name = entry["name"].toString().simplified();
            if (const LibraryExercise* library = findExercise(name.toStdString())) name = text(library->name);
            if (name.isEmpty() || plan.exercises.size() >= MOST_EXERCISES || !seen.insert(name.toLower()).second) continue;
            plan.exercises.push_back({name, std::clamp(entry["sets"].toInt(4), 1, MOST_SETS)});
        }
        if (!plan.name.isEmpty() && !plan.exercises.empty()) turn.plans.push_back(std::move(plan));
    }
    if (turn.text.isEmpty() && turn.plans.empty()) {
        problem_ = QStringLiteral("The answer was cut off. Try again.");
        return;
    }
    turns_.push_back(std::move(turn));
}

std::int64_t Coach::apply(const WorkoutPlan& plan) { return store_.setWorkout(plan.workout, plan.name, plan.exercises); }

}  // namespace hermes

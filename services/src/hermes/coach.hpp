// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

class QJsonObject;

namespace hermes {

/// A workout the coach suggests. Nothing is stored until applyPlan().
struct WorkoutPlan {
    /// The workout it changes; 0 for a new one.
    std::int64_t workout = 0;
    QString name;
    std::vector<PlannedExercise> exercises;
    bool operator==(const WorkoutPlan&) const = default;
};

struct CoachTurn {
    bool mine;
    QString text;
    std::vector<WorkoutPlan> plans;
};

/// The key the user pays with, in a file of its own that only this app reads. It is never in the gym log, whose
/// backup leaves the app.
class CoachKey {
public:
    explicit CoachKey(QString path) : path_(std::move(path)) {}
    QString read() const;
    /// An empty key removes the file. False when it cannot be stored.
    bool write(const QString& key) const;

private:
    QString path_;
};

/// Questions about training, answered by OpenAI on the user's own key. It only ever suggests.
class Coach : public QObject {
    Q_OBJECT
public:
    Coach(GymStore& store, CoachKey key, QUrl endpoint = openAi());
    static QUrl openAi() { return QUrl(QStringLiteral("https://api.openai.com/v1/responses")); }

    bool hasKey() const { return !key_.read().isEmpty(); }
    bool setKey(const QString& key);
    void ask(const QString& question, const QString& day);
    bool waiting() const { return reply_ != nullptr; }
    const std::vector<CoachTurn>& turns() const { return turns_; }
    /// Why the last question got no answer; empty when it did.
    const QString& problem() const { return problem_; }
    /// The question that got no answer, to ask again.
    const QString& unanswered() const { return unanswered_; }
    /// Stores a suggestion; returns its workout, or 0 when the workout it was for is gone.
    std::int64_t apply(const WorkoutPlan& plan);

    /// Everything sent along with a question, as the model reads it.
    static QString context(const GymStore& store, const QString& day);

signals:
    void changed();

private:
    void finished();
    void read(const QJsonObject& body);

    GymStore& store_;
    CoachKey key_;
    QUrl endpoint_;
    QNetworkAccessManager network_;
    QNetworkReply* reply_ = nullptr;
    std::vector<CoachTurn> turns_;
    QString problem_;
    QString unanswered_;
};

}  // namespace hermes

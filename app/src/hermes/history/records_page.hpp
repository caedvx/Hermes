// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/track.hpp"

#include <functional>
#include <vector>

namespace hermes::gym {

/// One best of a sport, ready to show: "5 km", "24:31".
struct CardioRecord {
    Sport sport = Sport::Run;
    QString label;
    QString value;
    /// As gymDay() writes it.
    QString day;
    /// Makes the page of the session it comes from; `from` names where back leads.
    std::function<Page*(const QString& from, QQuickItem* parent)> open;
};

struct CardioRecords {
    std::vector<CardioRecord> list;
    /// False while older sessions are still being read.
    bool complete = true;
};

/// The bests of every sport and of every exercise trained.
class RecordsPage : public Page {
    Q_OBJECT
public:
    RecordsPage(const GymStore& store, const CardioRecords& cardio, const QString& today, QQuickItem* parent);

signals:
    void openExercise(qint64 exercise);
    void openRecord(const hermes::gym::CardioRecord& record);

protected:
    double lay(double width) override;

private:
    struct Block {
        QQuickItem* item;
        double above;
        double height;
    };
    void heading(const QString& text);
    void quiet(const QString& text);

    std::vector<Block> blocks_;
};

/// One exercise over time: its bests, the best of each session as a line, and the last sessions' sets.
class ExerciseHistoryPage : public Page {
    Q_OBJECT
public:
    ExerciseHistoryPage(const GymStore& store, std::int64_t exercise, const QString& today, QQuickItem* parent);

signals:
    void openDay(const QString& day);

protected:
    double lay(double width) override;

private:
    class Session;

    ui::Text* title_;
    ui::Text* empty_ = nullptr;
    std::vector<QQuickItem*> bests_;
    ui::Text* chartName_ = nullptr;
    ui::Text* chartHint_ = nullptr;
    QQuickItem* chart_ = nullptr;
    ui::Text* lastName_ = nullptr;
    std::vector<Session*> sessions_;
};

}  // namespace hermes::gym

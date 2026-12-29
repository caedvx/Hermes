// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"
#include "hermes/friends/tab_page.hpp"

#include <QDate>

#include <set>

namespace hermes::gym {
class Chip;
}

namespace hermes::friends {

/// Who did how much in the last seven days, and the challenges.
class BoardPage : public TabPage {
    Q_OBJECT
public:
    struct Board {
        Measure measure = Measure::Time;
        /// Best first.
        std::vector<Standing> standings;
        /// Everyone, also those without anything.
        std::vector<Friend> friends;
        std::vector<Challenge> challenges;
    };
    BoardPage(const Board& board, std::int64_t nowMs, QQuickItem* parent);
    void show(const Board& board, std::int64_t nowMs);

signals:
    void measured(hermes::Measure measure);
    void newChallenge();
    void joined(qint64 challenge, bool on);
    void removed(qint64 challenge);

private:
    void addChallenge(const Challenge& challenge);

    Board board_;
    std::int64_t nowMs_ = 0;
    bool laid_ = false;
    gym::Segments* measures_;
    /// The challenges shown with everyone in them.
    std::set<std::int64_t> whole_;
};

/// Makes a challenge.
class ChallengeForm : public StackPage {
    Q_OBJECT
public:
    ChallengeForm(QDate today, QQuickItem* parent);
    ui::TextField* field() const { return title_; }
    void setBusy(bool busy);

signals:
    void made(const QString& title, hermes::Measure measure, qint64 startMs, qint64 endMs);

private:
    void changed();
    QString name() const;
    QDate start() const;

    QDate today_;
    ui::TextField* title_;
    gym::Segments* measure_;
    gym::Segments* length_;
    gym::Segments* start_;
    ui::Text* summary_;
    ui::Button* make_;
};

}  // namespace hermes::friends

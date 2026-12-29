// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/parts.hpp"
#include "hermes/fix_store.hpp"
#include "hermes/recorder.hpp"

#include <QElapsedTimer>
#include <QQuickItem>
#include <QTimer>

#include <array>

namespace hermes::map {
class MapItem;
}

namespace hermes::ui {
class Button;
}

namespace hermes::gym {
class Figure;
class Page;
class Segments;
}

namespace hermes::run {

class HoldButton;

/// "0:12" and "Ahead of Sun"; nothing where the other run cannot tell.
struct Against {
    QString value;
    QString name;
};
std::optional<Against> against(const TrackReport& now, const Course& before, const QString& day);

/// The run under way over its map, or the way to start one. A run just finished opens on top.
class RunScreen : public QQuickItem {
    Q_OBJECT
public:
    RunScreen(FixStore& store, Recorder& recorder, QQuickItem* parent = nullptr);
    /// What the panel says in words, empty while the numbers say it all.
    QString message() const { return message_; }
    /// What the badge on the map says, empty without one.
    QString badge() const;
    QString primary() const;
    bool offersFinish() const;
    QStringList facts() const;
    void press();
    void finish();
    /// What the next recording is; everything the start shows is about this sport.
    void choose(Sport sport);
    Sport sport() const { return sport_; }
    /// Whether runs and rides stop counting while the phone stands still. On at first.
    void setAutoPause(bool on) { autoPause_ = on; }

    gym::Page* page() const { return page_; }
    bool canGoBack() const { return page_ != nullptr; }
    void goBack() { closePage(); }

signals:
    void openSettings();
    /// A run is under way: the screen wants the whole window.
    void immersed(bool on);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    struct Fact {
        ui::Text* value;
        ui::Text* name;
    };
    void refresh();
    void tick();
    void place();
    void lookBack();
    void begin();
    /// Of the recording under way, or of the next.
    Sport shownSport() const;
    void follow();
    void openPage(const Recording& run);
    void closePage();
    bool refused() const;
    bool silent() const;
    /// Running time up to this moment, between two points of the track too.
    std::int64_t clockMs() const;

    FixStore& store_;
    Recorder& recorder_;
    QTimer ticker_;
    QElapsedTimer sinceFix_;
    std::size_t fixes_ = 0;

    ui::Picture* glow_;
    /// Before the first run: what running trains, where the map will be.
    gym::Figure* figure_;
    ui::Text* empty_;
    map::MapItem* map_;
    ui::Text* credit_;
    ui::RoundedRect* badgeGround_;
    ui::Text* badge_;
    gym::Key* aim_;
    bool following_ = true;
    bool aimed_ = false;

    ui::RoundedRect* panel_;
    gym::Paragraph* words_ = nullptr;
    ui::Text* title_;
    ui::Text* week_;
    ui::Text* when_;
    ui::Text* big_;
    ui::Text* unit_;
    std::array<Fact, 3> facts_;
    gym::Segments* sports_;
    ui::Button* primary_;
    ui::Button* second_;
    HoldButton* finish_;
    QString message_;

    Sport sport_ = Sport::Run;
    bool autoPause_ = true;
    /// The last finished run of this sport, for the start.
    std::optional<Recording> last_;
    TrackReport shown_;
    std::vector<std::vector<Fix>> lastLines_;
    /// The one to run against: the newest that is long enough.
    Course before_;
    QString beforeDay_;
    double weekMeters_ = 0;
    int weekRuns_ = 0;
    gym::Page* page_ = nullptr;
    bool immersed_ = false;
};

}  // namespace hermes::run

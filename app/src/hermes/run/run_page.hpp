// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/history_entry.hpp"
#include "hermes/fix_store.hpp"

namespace hermes::map {
class MapItem;
}

namespace hermes::ui {
class RoundedRect;
}

namespace hermes::run {

class HoldButton;

/// A finished run: its line on the map, the totals and every kilometre.
class RunPage : public gym::Page {
    Q_OBJECT
public:
    /// `from` names where back leads.
    RunPage(FixStore& store, const Recording& run, const QString& from, QQuickItem* parent);

protected:
    double lay(double width) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    struct Fact {
        ui::Text* value;
        ui::Text* name;
    };
    struct Split {
        ui::Text* name;
        ui::RoundedRect* bar;
        ui::Text* time;
        /// Of the longest bar.
        double part;
    };
    map::MapItem* map_;
    ui::RoundedRect* shade_;
    ui::Text* credit_;
    ui::Text* title_;
    ui::Text* when_;
    std::vector<Fact> facts_;
    ui::Text* heading_ = nullptr;
    ui::Text* hint_ = nullptr;
    std::vector<Split> splits_;
    ui::Text* signal_;
    HoldButton* remove_;
};

/// Every finished run for the history, newest first.
std::vector<gym::HistoryEntry> historyEntries(FixStore& store);

/// The run's line alone on a square with cut corners; `side` pixels wide.
QImage routeThumb(const Course& course, int side);

}  // namespace hermes::run

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"
#include "hermes/gym/history_entry.hpp"
#include "hermes/run/records.hpp"

#include <functional>

namespace hermes::map {
class MapItem;
}

namespace hermes::ui {
class Button;
class RoundedRect;
}

namespace hermes::gym {
class Paragraph;
class Row;
}

namespace hermes::run {

class Chart;
class RunEditPage;

/// A finished run: its line on the map, the totals, how fast it went along the way and every kilometre.
/// events() tells of changes made here, also after the page is gone.
class RunPage : public gym::Page {
    Q_OBJECT
public:
    /// `from` names where back leads.
    RunPage(FixStore& store, const Recording& run, const QString& from, QQuickItem* parent);

    /// Makes the line that shares a run with friends, gym::ShareRow::high() high. Without one there is no such line.
    using ShareRowMaker = std::function<QQuickItem*(const Recording& run, QQuickItem* parent)>;
    static void setShareRowMaker(ShareRowMaker maker);

    void openEdit();
    void closeEdit();
    RunEditPage* editing() const { return edit_; }
    Chart* chart() const { return chart_; }

signals:
    /// The run was edited or deleted.
    void changed();
    void sendGpx(qint64 recording);

protected:
    double lay(double width) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    /// The phone's back key leaves the edit page first.
    bool eventFilter(QObject* watched, QEvent* event) override;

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
    struct Best {
        ui::Text* name;
        ui::Text* mark;
        ui::Text* time;
        ui::RoundedRect* line;
        std::size_t effort;
    };
    void build();
    void addChart(const Course& course);
    void addSplits(const Course& course);
    void addBests(const Course& course);
    void markBests();
    void showPlace(double meters);
    void remove();
    double layFacts(double y, double width);

    FixStore& store_;
    Recording run_;
    ui::RoundedRect* ground_;
    map::MapItem* map_;
    ui::RoundedRect* shade_;
    ui::Text* credit_;

    std::vector<std::vector<Fix>> lines_;
    /// How far along each point of lines_ is.
    std::vector<double> along_;
    double meters_ = 0;

    gym::Paragraph* title_ = nullptr;
    ui::Text* when_ = nullptr;
    gym::Paragraph* note_ = nullptr;
    std::vector<Fact> facts_;
    ui::Text* chartName_ = nullptr;
    ui::Text* chartWords_ = nullptr;
    Chart* chart_ = nullptr;
    ui::Text* heading_ = nullptr;
    ui::Text* hint_ = nullptr;
    std::vector<Split> splits_;
    ui::Text* bestsName_ = nullptr;
    std::vector<Best> bests_;
    ui::Text* signal_ = nullptr;
    QQuickItem* share_ = nullptr;
    gym::Row* gpx_ = nullptr;
    ui::Button* remove_ = nullptr;

    RunEditPage* edit_ = nullptr;
    /// What the edit page hides while it is open.
    std::vector<QQuickItem*> hidden_;
};

/// Every finished run for the history, newest first. A run not read before may come without its line on the picture;
/// whenKnown() tells when to ask again.
std::vector<gym::HistoryEntry> historyEntries(FixStore& store);

}  // namespace hermes::run

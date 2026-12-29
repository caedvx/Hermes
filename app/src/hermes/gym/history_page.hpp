// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/figure.hpp"
#include "hermes/gym/page.hpp"

#include <functional>
#include <vector>

namespace hermes {
class GymStore;
}

namespace hermes::ui {
class RoundedRect;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

class Row;

/// Something for the history that is no gym day, such as a run.
struct HistoryEntry {
    QString day;
    QString detail;
    QString right;
    QString rightDetail;
    QImage picture;
    /// Makes the page it opens.
    std::function<Page*(QQuickItem* parent)> open;
};
using HistoryEntries = std::vector<HistoryEntry>;

/// The last weeks' sets as bars, and every gym day and other entry, newest first.
class HistoryPage : public Page {
    Q_OBJECT
public:
    HistoryPage(const GymStore& store, const HistoryEntries& others, QQuickItem* parent);

signals:
    void openDay(const QString& day);
    void openEntry(const hermes::gym::HistoryEntry& entry);

protected:
    double lay(double width) override;

private:
    struct Week {
        ui::RoundedRect* bar;
        ui::Text* count;
        ui::Text* label;
        int sets;
    };
    ui::Text* title_;
    ui::Text* total_;
    ui::Text* empty_ = nullptr;
    std::vector<Week> weeks_;
    std::vector<Row*> rows_;
};

/// The history and the day opened from it.
class HistoryScreen : public QQuickItem {
    Q_OBJECT
public:
    /// `others` is asked for the entries that are no gym days, newest first, each time the list is built.
    explicit HistoryScreen(const GymStore& store, std::function<HistoryEntries()> others = {}, QQuickItem* parent = nullptr);
    Page* page() const { return page_; }
    void rebuild();
    void showDay(const QString& day);
    void showEntry(const HistoryEntry& entry);
    bool canGoBack() const { return inDay_; }
    void goBack() { rebuild(); }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void show(Page* page, bool day);

    const GymStore& store_;
    std::function<HistoryEntries()> others_;
    Page* page_ = nullptr;
    bool inDay_ = false;
    ui::Tween* enter_;
    double from_ = 0;
};

}  // namespace hermes::gym

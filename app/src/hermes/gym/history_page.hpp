// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/figure.hpp"
#include "hermes/gym/page.hpp"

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

/// The last weeks as bars and every gym day, newest first.
class HistoryPage : public Page {
    Q_OBJECT
public:
    HistoryPage(const GymStore& store, QQuickItem* parent);

signals:
    void openDay(const QString& day);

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
    explicit HistoryScreen(const GymStore& store, QQuickItem* parent = nullptr);
    Page* page() const { return page_; }
    void rebuild();
    void showDay(const QString& day);
    bool canGoBack() const { return inDay_; }
    void goBack() { rebuild(); }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void show(Page* page, bool day);

    const GymStore& store_;
    Page* page_ = nullptr;
    bool inDay_ = false;
    ui::Tween* enter_;
    double from_ = 0;
};

}  // namespace hermes::gym

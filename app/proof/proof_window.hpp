// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/parts.hpp"

#include <QQuickWindow>

#include <optional>
#include <vector>

namespace hermes::ui {
class RoundedRect;
}

namespace hermes::proof {

class TabButton;

/// Where a keyboard on screen starts. Some phones shrink the window or its safe area to make room, others lay the
/// keyboard over it, so the higher edge counts. Android also drops the safe area for a moment when focus moves.
double keyboardEdge(double height, double safeBottom, const QRectF& keyboard);

/// Where the keyboard starts, in window coordinates; nothing while it is hidden.
std::optional<double> keyboardTop(const QQuickWindow& window);

/// One page at a time above a row of tabs, inside the phone's safe area. The tabs keep the order they were added in.
class ProofWindow : public QQuickWindow {
    Q_OBJECT
public:
    ProofWindow();
    ~ProofWindow() override { clear(); }
    void addTab(const QString& name, gym::Sign sign, QQuickItem* page);
    /// The tabs step aside while this page shows and wants the whole window.
    void setImmersed(QQuickItem* page, bool on);
    void show(int tab);
    int shown() const { return shown_; }
    /// Drops every page and tab.
    void clear();

signals:
    /// After every layout, once the pages have their new size; in window coordinates.
    void laidOut(std::optional<double> keyboardTop);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void place();

    struct Tab {
        TabButton* button;
        QQuickItem* page;
        bool immersed = false;
    };
    std::vector<Tab> tabs_;
    ui::RoundedRect* line_;
    int shown_ = 0;
};

}  // namespace hermes::proof

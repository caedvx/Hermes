// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickWindow>

#include <optional>
#include <vector>

namespace hermes {
class Recorder;
}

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

/// One page at a time above a row of tabs, inside the phone's safe area. The Record tab is always there.
class ProofWindow : public QQuickWindow {
    Q_OBJECT
public:
    explicit ProofWindow(Recorder& recorder);
    void addTab(const QString& name, QQuickItem* page);
    void show(int tab);

signals:
    void openSettings();
    /// After every layout, once the pages have their new size; in window coordinates.
    void laidOut(std::optional<double> keyboardTop);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void place();

    struct Tab {
        TabButton* button;
        QQuickItem* page;
    };
    std::vector<Tab> tabs_;
    ui::RoundedRect* line_;
    int shown_ = 0;
};

}  // namespace hermes::proof

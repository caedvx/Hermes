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

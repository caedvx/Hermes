// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"

#include <vector>

namespace hermes {
class GymStore;
}

namespace hermes::gym {

/// Every gym day, newest first, with the backup under the title.
class HistoryPage : public Page {
    Q_OBJECT
public:
    explicit HistoryPage(GymStore& store, QQuickItem* parent = nullptr);
    void setNotice(const QString& text);
    void rebuild();

signals:
    void backUp();
    void restore();

protected:
    double lay(double width) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    struct Line {
        ui::Text* left;
        ui::Text* right;
        double before;
    };

    GymStore& store_;
    ui::Text* title_ = nullptr;
    ui::Button* save_ = nullptr;
    ui::Button* restore_ = nullptr;
    ui::Text* notice_ = nullptr;
    QString said_;
    std::vector<Line> lines_;
};

}  // namespace hermes::gym

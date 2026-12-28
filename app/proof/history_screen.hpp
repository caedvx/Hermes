// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <vector>

namespace hermes {
class GymStore;
}

namespace hermes::ui {
class Button;
class ScrollView;
class Text;
}  // namespace hermes::ui

namespace hermes::proof {

/// Every gym day, newest first, under the backup buttons.
class HistoryScreen : public QQuickItem {
    Q_OBJECT
public:
    explicit HistoryScreen(GymStore& store, QQuickItem* parent = nullptr);
    void setNotice(const QString& text);
    /// What is on screen, line by line.
    QStringList lines() const;
    void rebuild();

signals:
    void backUp();
    void restore();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void place();

    GymStore& store_;
    ui::ScrollView* view_;
    ui::Button* save_;
    ui::Button* restore_;
    ui::Text* notice_;
    std::vector<ui::Text*> lines_;
};

}  // namespace hermes::proof

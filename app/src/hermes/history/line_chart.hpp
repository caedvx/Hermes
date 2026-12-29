// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDate>
#include <QQuickItem>

#include <functional>
#include <vector>

namespace hermes::ui {
class Picture;
class Text;
}  // namespace hermes::ui

namespace hermes::gym {

/// Values over the days they come from, the best one marked. Its ends say the highest, the lowest and the dates.
class LineChart : public QQuickItem {
    Q_OBJECT
public:
    struct Point {
        QDate day;
        double value = 0;
    };
    /// Oldest first, two or more.
    LineChart(std::vector<Point> points, const std::function<QString(double)>& name, QQuickItem* parent);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void paint(const QRectF& plot);

    std::vector<Point> points_;
    double most_;
    double least_;
    ui::Picture* picture_;
    ui::Text* high_;
    ui::Text* low_;
    ui::Text* first_;
    ui::Text* last_;
};

}  // namespace hermes::gym

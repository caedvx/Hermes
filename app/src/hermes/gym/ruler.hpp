// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickPaintedItem>

#include <optional>

namespace hermes::ui {
class RoundedRect;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

/// A scale that slides under a needle to set a number. A tap beside the needle moves one step.
class Ruler : public QQuickPaintedItem {
    Q_OBJECT
public:
    struct Scale {
        double least;
        double most;
        double step;
        /// Pixels between two steps.
        double gap;
        /// Steps between two written numbers.
        int written;
        /// What a written number is divided by.
        double unit = 1;
        /// Seconds, written as "1:30".
        bool time = false;
    };
    Ruler(const Scale& scale, QQuickItem* parent);
    /// The height it needs for its words.
    static double high();
    /// Marked as last time's.
    void setMark(std::optional<double> mark);
    void setValue(double value, bool animated);
    double value() const { return value_; }
    void slideBy(double pixels);
    void tapAt(double x);
    void letGo();

    void paint(QPainter* painter) override;

signals:
    /// By hand, always to a whole step or the mark.
    void moved(double value);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    QString words() const;
    void stepBy(int way);
    double snapped(double value) const;
    void choose(double value);

    Scale scale_;
    std::optional<double> mark_;
    ui::RoundedRect* needle_;
    ui::Tween* slide_;
    double value_ = 0;
    /// What stands under the needle, between two steps while it moves.
    double shown_ = 0;
    bool held_ = false;
    bool dragging_ = false;
    double lastX_ = 0;
};

}  // namespace hermes::gym

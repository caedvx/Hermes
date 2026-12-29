// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/effort.hpp"

#include <QQuickItem>
#include <QTimer>

namespace hermes::ui {
class RoundedRect;
class Text;
}  // namespace hermes::ui

namespace hermes::run {

/// The value of a sampled line this far along; between two samples, on the straight line between them.
std::optional<double> valueAt(const std::vector<Sample>& samples, double meters);

/// The round values from `least` to `most` worth a line, at most `count`, `steps` being the distances to try,
/// smallest first.
std::vector<double> ticks(double least, double most, const std::vector<double>& steps, std::size_t count);

/// How fast along the way, over the shape of the ground. A finger on it reads the values there.
class Chart : public QQuickItem {
    Q_OBJECT
public:
    /// `rate` is in milliseconds per kilometre, drawn as kilometres an hour with `speed`.
    Chart(std::vector<Sample> rate, std::vector<Sample> ground, double meters, bool speed, QQuickItem* parent);
    /// The height it asks for.
    static double high();
    /// Reads this place as a finger would.
    void read(double meters);
    void leave();

signals:
    /// "3.21 km, 5:21, 34 m"
    void reading(double meters, const QString& words);
    void left();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;

private:
    struct Tick {
        double at;
        ui::RoundedRect* line;
        ui::Text* label;
    };
    double xOf(double meters) const;
    double yOf(double rate) const;
    void readAt(double x);
    QString rateWords(double rate) const;

    std::vector<Sample> rate_;
    std::vector<Sample> ground_;
    double meters_;
    bool speed_;
    double slow_ = 0;
    double fast_ = 1;
    double low_ = 0;
    double high_ = 1;
    std::vector<Tick> across_;
    std::vector<Tick> along_;
    ui::RoundedRect* cursor_;
    ui::RoundedRect* dot_;
    /// A finger that only scrolls past reads nothing.
    QTimer settle_;
    QTimer linger_;
    QPointF pressed_;
    bool held_ = false;
};

}  // namespace hermes::run

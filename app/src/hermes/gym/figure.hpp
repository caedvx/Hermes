// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/exercise_library.hpp"

#include "hermes/ui/scene/picture.hpp"

#include <QPointer>

#include <map>
#include <set>

namespace hermes::ui {
class Tween;
}

namespace hermes::gym {

enum class FigureLook { Sculpted, Flat };

struct FigureColours {
    /// Sets each muscle did lately.
    std::map<Muscle, double> sets;
    /// What the chosen workout trains: full colour once it did sets, the rest only a hint.
    std::set<Muscle> aimed;
    FigureLook look = FigureLook::Sculpted;
};

inline constexpr int FIGURE_WIDE = 324;
inline constexpr int FIGURE_HIGH = 850;

/// How strongly a muscle is coloured after that many sets: 0 for none, 1 from ten sets on.
double muscleLevel(double sets);

/// The figure turned by `frame` tenths of ten degrees; 0 faces the viewer. Slow enough to belong off the main thread.
QImage paintFigure(int frame, const FigureColours& colours);

/// A square of the figure round what `aimed` names, with its corners cut; `side` pixels wide.
QImage figureThumb(const FigureColours& colours, int side);

/// Where a figure let go at `angle` comes to rest: a multiple of 180, helped along by the way the finger went.
double restAngle(double angle, int direction);

/// The figure, turned by a finger; a tap turns it round.
class Figure : public ui::Picture {
    Q_OBJECT
public:
    explicit Figure(QQuickItem* parent);
    void setColours(const FigureColours& colours);
    /// Turns that side to the viewer.
    void showBack(bool back, bool animated = true);
    bool back() const;
    void setTurnable(bool turnable);

signals:
    /// Left its side, or came to rest on one.
    void turning();
    void rested();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void setAngle(double angle);
    void turnTo(double angle, bool animated);
    void paintNext();

    FigureColours colours_;
    ui::Tween* turn_;
    double angle_ = 0;
    double rest_ = 0;
    int frame_ = 0;
    bool painting_ = false;
    bool stale_ = true;
    bool held_ = false;
    bool dragging_ = false;
    int direction_ = 0;
    double pressX_ = 0;
    double lastX_ = 0;
    double pressAngle_ = 0;
};

}  // namespace hermes::gym

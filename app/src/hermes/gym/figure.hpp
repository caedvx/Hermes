// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/exercise_library.hpp"

#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QPointer>

#include <map>
#include <set>
#include <vector>

namespace hermes::ui {
class Tween;
}

namespace hermes::gym {

enum class FigureLook { Sculpted, Flat };

struct FigurePaint {
    bool light = ui::colors::light();
    QColor muscle = ui::colors::FigureMuscle;
    QColor skin = ui::colors::FigureSkin;
    QColor worked = ui::colors::Accent;
    QColor target = ui::colors::Target;
    QColor tile = ui::colors::Tile;
    bool operator==(const FigurePaint&) const = default;
};

struct FigureColours {
    /// Sets each muscle did lately.
    std::map<Muscle, double> sets;
    FigureLook look = FigureLook::Sculpted;
    /// Muscles still to train, in a colour of their own whatever they did lately.
    std::set<Muscle> targets = {};
    /// The colours of the scheme it was asked for in, since it is painted on other threads.
    FigurePaint paint = {};
    bool operator==(const FigureColours&) const = default;
};

inline constexpr int FIGURE_WIDE = 324;
inline constexpr int FIGURE_HIGH = 850;
/// Steps in a whole turn.
inline constexpr int FIGURE_FRAMES = 72;

/// How strongly a muscle is coloured after that many sets: 0 for none, 1 from ten sets on.
double muscleLevel(double sets);
/// The same as a colour, for a scale beside the figure.
QColor muscleColour(double sets);

/// The figure turned by `frame` steps; 0 faces the viewer. Slow enough to belong off the main thread.
QImage paintFigure(int frame, const FigureColours& colours);

/// A square of the figure round the muscles that did sets, with its corners cut; `side` pixels wide.
QImage figureThumb(const FigureColours& colours, int side);

/// Where a figure let go at `angle` comes to rest: a multiple of 180, helped along by the way the finger went.
double restAngle(double angle, int direction);

/// The figure, turned by a finger; a tap turns it round. While it can be seen and turned it keeps itself painted from
/// every side, some 80 MB, so that turning only has to show it.
class Figure : public ui::Picture {
    Q_OBJECT
public:
    explicit Figure(QQuickItem* parent);
    void setColours(const FigureColours& colours);
    /// Turns that side to the viewer.
    void showBack(bool back, bool animated = true);
    bool back() const;
    void setTurnable(bool turnable);
    /// The step it is turned to.
    int frame() const { return frame_; }
    /// How many sides are painted, and whether all of them are.
    int painted() const;
    bool ready() const { return painted() == FIGURE_FRAMES; }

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
    QString words() const;
    void setAngle(double angle);
    void turnTo(double angle, bool animated);
    /// The frame to paint next, or -1.
    int wanted() const;
    void paintNext();
    void show();
    void forget();

    FigureColours colours_;
    std::vector<QImage> frames_{FIGURE_FRAMES};
    std::vector<int> busy_;
    /// Raised by new colours, so that frames in the old ones are dropped on arrival.
    int edition_ = 0;
    int shown_ = -1;
    ui::Tween* turn_;
    double angle_ = 0;
    double rest_ = 0;
    int frame_ = 0;
    bool held_ = false;
    bool dragging_ = false;
    int direction_ = 0;
    double pressX_ = 0;
    double lastX_ = 0;
    double pressAngle_ = 0;
};

}  // namespace hermes::gym

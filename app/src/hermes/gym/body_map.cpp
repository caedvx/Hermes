// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/body_map.hpp"

#include "hermes/ui/theme/theme.hpp"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <vector>

namespace hermes::gym {

using namespace ui;

namespace {

/// One figure is 80 wide and 212 high; its middle is at x = 0 and shapes are given for its right half.
constexpr double WIDE = 80;
constexpr double TALL = 212;
constexpr double BETWEEN = 14;
/// The colour of the trail on the map: what the body did.
const QColor WORKED(0xF0, 0x71, 0x4F);

struct Shape {
    Muscle muscle;
    std::vector<QPointF> points;
};

QPainterPath outline(const std::vector<QPointF>& points, bool mirrored) {
    const auto at = [&](std::ptrdiff_t i) {
        const auto count = std::ssize(points);
        QPointF point = points[static_cast<std::size_t>((i % count + count) % count)];
        return mirrored ? QPointF(-point.x(), point.y()) : point;
    };
    constexpr double PULL = 0.16;
    QPainterPath path(at(0));
    for (std::ptrdiff_t i = 0; i < std::ssize(points); ++i)
        path.cubicTo(at(i) + (at(i + 1) - at(i - 1)) * PULL, at(i + 1) - (at(i + 2) - at(i)) * PULL, at(i + 1));
    path.closeSubpath();
    return path;
}

const std::vector<QPointF> TORSO{{-1, 25}, {5, 25}, {6, 30}, {14, 33}, {22, 36}, {27, 43}, {29, 55}, {32, 70},
                                 {35, 86}, {37, 100}, {38, 108}, {34, 111}, {31, 102}, {27, 87}, {23, 72}, {20, 57},
                                 {18, 66}, {14, 80}, {15, 91}, {19, 104}, {20, 122}, {17, 142}, {17, 157}, {16, 176},
                                 {11, 194}, {14, 203}, {6, 205}, {5, 194}, {4, 176}, {4, 158}, {3, 140}, {1, 114}, {-1, 110}};

const std::vector<Shape> FRONT{
    {Muscle::Traps, {{4, 28}, {12, 33.5}, {4, 35}}},
    {Muscle::Chest, {{1, 38}, {9, 37}, {17, 41}, {19, 49}, {13, 55}, {1, 54}}},
    {Muscle::FrontDelts, {{13, 35}, {19, 36.5}, {22, 43}, {20, 48}, {18, 41}}},
    {Muscle::SideDelts, {{21, 37}, {26, 43}, {27.5, 52}, {23.5, 50}, {23, 43}}},
    {Muscle::Biceps, {{21.5, 51}, {27, 54}, {29.5, 65}, {27, 71}, {23.5, 66}}},
    {Muscle::Forearms, {{25, 73}, {30.5, 70}, {34, 85}, {35.5, 99}, {32, 100}, {28, 87}}},
    {Muscle::Abs, {{1, 57}, {7.5, 57.5}, {8, 72}, {7, 89}, {1, 100}}},
    {Muscle::Obliques, {{9.5, 58}, {17, 54}, {15.5, 68}, {12, 80}, {13, 92}, {9, 94}}},
    {Muscle::Abductors, {{15, 94}, {18.5, 104}, {19, 116}, {15.5, 106}}},
    {Muscle::Adductors, {{1.8, 111}, {6, 109}, {5.5, 124}, {5.5, 138}, {3.5, 130}}},
    {Muscle::Quads, {{7.5, 105}, {14, 104}, {18.5, 122}, {15.5, 146}, {8, 148}, {7, 126}}},
    {Muscle::Calves, {{6, 158}, {14, 157}, {15, 172}, {11, 190}, {7, 188}, {5.5, 172}}},
};

const std::vector<Shape> BACK{
    {Muscle::Traps, {{1, 27}, {5, 28}, {13, 34}, {6, 42}, {1, 60}}},
    {Muscle::RearDelts, {{14, 35}, {20, 36.5}, {23, 43}, {21, 47}, {15, 43}}},
    {Muscle::SideDelts, {{21.5, 37}, {26, 43}, {27.5, 52}, {24, 49}}},
    {Muscle::UpperBack, {{8, 43}, {14, 45}, {18, 50}, {16, 55}, {5, 58}}},
    {Muscle::Lats, {{4, 61}, {17.5, 56}, {16, 68}, {12, 80}, {5, 76}}},
    {Muscle::Triceps, {{21.5, 50}, {27, 54}, {29.5, 65}, {27, 71}, {23.5, 65}}},
    {Muscle::Forearms, {{25, 73}, {30.5, 70}, {34, 85}, {35.5, 99}, {32, 100}, {28, 87}}},
    {Muscle::LowerBack, {{1, 72}, {5, 79}, {11, 83}, {12, 92}, {1, 94}}},
    {Muscle::Glutes, {{1, 97}, {12, 94}, {18, 104}, {17, 114}, {8, 117}, {1.5, 111}}},
    {Muscle::Adductors, {{2, 114}, {5, 119}, {5, 134}, {3.5, 130}}},
    {Muscle::Hamstrings, {{7, 119}, {18, 116}, {17.5, 134}, {15, 150}, {7, 151}, {6.5, 134}}},
    {Muscle::Calves, {{5.5, 157}, {15.5, 157}, {16, 170}, {12, 186}, {7, 184}, {5, 170}}},
};

QColor mix(const QColor& from, const QColor& to, double part) {
    const auto of = [part](int a, int b) { return static_cast<int>(a + (b - a) * part); };
    return QColor(of(from.red(), to.red()), of(from.green(), to.green()), of(from.blue(), to.blue()));
}

}  // namespace

double muscleLevel(double sets) { return sets <= 0 ? 0 : std::min(1.0, 0.15 + 0.85 * sets / 8); }

BodyMap::BodyMap(QQuickItem* parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void BodyMap::setSets(const std::map<Muscle, double>& sets) {
    sets_ = sets;
    update();
}

void BodyMap::paint(QPainter* painter) {
    const QColor skin(0x2B, 0x30, 0x33);
    const QColor idle(0x46, 0x4D, 0x51);
    painter->setRenderHint(QPainter::Antialiasing);
    const double scale = std::min(width() / (2 * WIDE + BETWEEN), height() / TALL);
    painter->translate((width() - (2 * WIDE + BETWEEN) * scale) / 2, (height() - TALL * scale) / 2);
    painter->scale(scale, scale);
    painter->setPen(Qt::NoPen);
    double middle = WIDE / 2;
    for (const std::vector<Shape>* side : {&FRONT, &BACK}) {
        painter->save();
        painter->translate(middle, 0);
        QPainterPath body;
        body.setFillRule(Qt::WindingFill);
        body.addEllipse(QPointF(0, 13), 8.5, 11);
        for (const bool mirrored : {false, true}) body = body.united(outline(TORSO, mirrored));
        painter->fillPath(body, skin);
        for (const Shape& shape : *side) {
            const auto found = sets_.find(shape.muscle);
            const double level = muscleLevel(found == sets_.end() ? 0 : found->second);
            for (const bool mirrored : {false, true})
                painter->fillPath(outline(shape.points, mirrored), level > 0 ? mix(idle, WORKED, level) : idle);
        }
        painter->restore();
        middle += WIDE + BETWEEN;
    }
}

}  // namespace hermes::gym

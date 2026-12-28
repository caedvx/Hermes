// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/body_map.hpp"

#include "hermes/ui/theme/theme.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <vector>

namespace hermes::gym {

using namespace ui;

namespace {

/// One figure is 98 wide and 212 high; its middle is at x = 0 and shapes are given for its right half.
constexpr double WIDE = 98;
constexpr double TALL = 212;
constexpr double BETWEEN = 8;
/// The colour of the trail on the map: what the body did.
const QColor WORKED(0xF0, 0x71, 0x4F);

struct Shape {
    Muscle muscle;
    std::vector<QPointF> points;
};

QPainterPath outline(const std::vector<QPointF>& points, bool mirrored, double pull = 0.13) {
    const auto at = [&](std::ptrdiff_t i) {
        const auto count = std::ssize(points);
        QPointF point = points[static_cast<std::size_t>((i % count + count) % count)];
        return mirrored ? QPointF(-point.x(), point.y()) : point;
    };
    QPainterPath path(at(0));
    for (std::ptrdiff_t i = 0; i < std::ssize(points); ++i)
        path.cubicTo(at(i) + (at(i + 1) - at(i - 1)) * pull, at(i + 1) - (at(i + 2) - at(i)) * pull, at(i + 1));
    path.closeSubpath();
    return path;
}

const std::vector<QPointF> HEAD{{0, 4.7}, {4.7, 6.2}, {6.3, 11.4}, {5.6, 16.6}, {3.2, 20.9}, {0, 22.2}, {-3.2, 20.9}, {-5.6, 16.6},
    {-6.3, 11.4}, {-4.7, 6.2}};
const std::vector<QPointF> BODY{{-1, 18}, {6.4, 19}, {8.4, 26.5}, {15.8, 31}, {24.6, 32.1}, {34.9, 35.2}, {41.1, 44.8}, {39.3, 55},
    {44.7, 64}, {44.2, 73}, {47.5, 81}, {47.6, 91}, {44.1, 101}, {45.6, 109}, {43.8, 118}, {39.8, 117.5},
    {38.6, 108}, {36.4, 100}, {33, 90}, {30.5, 80}, {28.4, 72}, {25.9, 62}, {24.6, 57}, {23.4, 65}, {20, 77},
    {16, 88}, {15.8, 95}, {19.9, 103}, {25.3, 115}, {27.5, 130}, {23.8, 145}, {19, 156}, {19.9, 164},
    {22.8, 172}, {19.5, 184}, {14, 196}, {14.4, 202}, {18.6, 208}, {8.4, 209.4}, {8.8, 198}, {8.2, 186},
    {6.1, 174}, {7, 162}, {6.8, 153}, {4.6, 140}, {1.9, 122}, {1.3, 115}, {-1, 113}};

const std::vector<Shape> FRONT{
    {Muscle::Traps, {{6.1, 25}, {8.8, 28}, {15.7, 32}, {20.8, 34}, {12.2, 35.4}, {5.2, 34}}},
    {Muscle::Chest, {{1, 37.4}, {9, 36.2}, {18, 36.4}, {20.2, 40.8}, {12, 44.4}, {1, 44}}},
    {Muscle::Chest, {{1, 45.4}, {12, 45.8}, {20.9, 42.2}, {22.8, 49}, {18, 56.6}, {9, 58.6}, {1, 55.4}}},
    {Muscle::FrontDelts, {{20.2, 35}, {27.8, 34.2}, {32.1, 40.6}, {29.3, 51}, {24.2, 49.5}, {21.7, 41}}},
    {Muscle::SideDelts, {{29.8, 34.5}, {37.2, 37.8}, {39.8, 46.5}, {36.7, 54.5}, {31, 52}, {34, 41.8}}},
    {Muscle::Biceps, {{32.8, 54.6}, {37.8, 57}, {42.8, 66}, {37.8, 74}, {35.2, 70}, {34.5, 62}}},
    {Muscle::Biceps, {{26.1, 52.4}, {31.2, 54.4}, {32.8, 63}, {33, 72.4}, {29.2, 69}, {26.7, 61}}},
    {Muscle::Forearms, {{39.1, 74}, {43.1, 73}, {46.7, 82}, {45.7, 92}, {42.4, 100}, {41, 89}}},
    {Muscle::Forearms, {{31.5, 75}, {37, 76}, {39.2, 90}, {40.4, 101}, {37.5, 99}, {34.2, 89}}},
    {Muscle::Abs, {{1, 60.4}, {7.4, 61}, {8.2, 67.4}, {1, 68}}},
    {Muscle::Abs, {{1, 69.4}, {8.2, 68.9}, {8.2, 76.6}, {1, 77.2}}},
    {Muscle::Abs, {{1, 78.6}, {8.2, 78.1}, {7.6, 86.4}, {1, 87.2}}},
    {Muscle::Abs, {{1, 88.6}, {7.4, 87.9}, {6.2, 97}, {1.1, 106}}},
    {Muscle::Obliques, {{9.8, 61}, {18, 58}, {22, 57.4}, {16.5, 64}, {10, 66.4}}},
    {Muscle::Obliques, {{9.8, 68.2}, {16, 65.8}, {20.4, 64.8}, {15, 72}, {9.9, 74.4}}},
    {Muscle::Obliques, {{9.8, 76.2}, {15, 73.6}, {18, 73}, {14.6, 84}, {14.8, 93}, {8.7, 99}, {9.2, 87}}},
    {Muscle::Abductors, {{16, 97}, {20.2, 104}, {24, 114}, {19.3, 109}}},
    {Muscle::Adductors, {{2.2, 114}, {7.7, 110.4}, {10.5, 121}, {8.8, 134}, {4.5, 127}}},
    {Muscle::Quads, {{9.6, 107}, {14.8, 103.6}, {18.5, 118}, {17.1, 136}, {13.9, 141}, {12.3, 127}}},
    {Muscle::Quads, {{17.7, 108}, {23.6, 117}, {26.1, 130}, {22.6, 143}, {18, 149}, {18.6, 133}, {20.2, 119}}},
    {Muscle::Quads, {{11.1, 127}, {13, 140.5}, {15.7, 147}, {10.5, 153}, {7.2, 146}, {7.8, 136}}},
    {Muscle::Calves, {{14.7, 160.6}, {18.8, 164.6}, {21.4, 172}, {18, 184}, {14.1, 191}, {14.7, 175}}},
    {Muscle::Calves, {{8.4, 161}, {11.8, 166}, {12.6, 180}, {10.6, 191}, {8.9, 184}, {7.5, 173}}},
};

const std::vector<Shape> BACK{
    {Muscle::Traps, {{1.1, 24}, {6.5, 25}, {8.7, 28.6}, {20.2, 34}, {11, 36.6}, {1, 37}}},
    {Muscle::Traps, {{1, 38.4}, {10.4, 38}, {8, 48}, {4.6, 58}, {1, 68}}},
    {Muscle::RearDelts, {{21, 35}, {29.3, 34.6}, {34.1, 41.2}, {30.9, 49.6}, {23.8, 47}, {19.8, 40}}},
    {Muscle::SideDelts, {{31.2, 34.8}, {37.7, 38.3}, {39.9, 47.6}, {36.4, 55}, {32.7, 50.6}, {36, 42.4}}},
    {Muscle::UpperBack, {{12, 38}, {18.6, 39.6}, {22.6, 47.6}, {19.4, 51.6}, {9.6, 47.4}}},
    {Muscle::UpperBack, {{9, 48.8}, {19, 53}, {23.8, 49.8}, {24.2, 56}, {15, 58}, {6, 58.4}}},
    {Muscle::Lats, {{5.4, 59.9}, {15, 59.6}, {24, 57.8}, {22.6, 66}, {18.8, 77}, {14.8, 87}, {8, 80}, {2.4, 69}}},
    {Muscle::LowerBack, {{1, 71}, {6.4, 80.4}, {13.8, 89}, {13.6, 94}, {1, 97}}},
    {Muscle::Triceps, {{25, 51.6}, {30.8, 52}, {33, 62}, {32.7, 72.4}, {28.6, 69}, {26.2, 61}}},
    {Muscle::Triceps, {{32.5, 53}, {37.5, 57}, {42.8, 66}, {37.8, 74}, {35.4, 69}, {34.6, 61}}},
    {Muscle::Forearms, {{39.1, 74}, {43.1, 73}, {46.7, 82}, {45.7, 92}, {42.4, 100}, {41, 89}}},
    {Muscle::Forearms, {{31.5, 75}, {37, 76}, {39.2, 90}, {40.4, 101}, {37.5, 99}, {34.2, 89}}},
    {Muscle::Glutes, {{1, 98.4}, {10, 95.4}, {17.6, 99}, {23.5, 110}, {21.1, 118.6}, {9.3, 120.4}, {1.1, 114.6}}},
    {Muscle::Adductors, {{2.5, 118.6}, {7, 122}, {7.1, 136}, {4.9, 134}}},
    {Muscle::Hamstrings, {{16.3, 121.6}, {24.9, 118.6}, {26.2, 131}, {22.7, 144}, {18.1, 154}, {16.7, 138}}},
    {Muscle::Hamstrings, {{8.9, 122.2}, {14.7, 122}, {15.1, 138}, {14.8, 150}, {8.7, 154}, {7.8, 139}}},
    {Muscle::Calves, {{14, 158}, {18.5, 161}, {21.9, 171}, {19, 180}, {14.1, 184.4}}},
    {Muscle::Calves, {{12.5, 158}, {8.1, 161}, {6.7, 171}, {8.3, 181}, {12.6, 184.4}}},
    {Muscle::Calves, {{9.3, 185.6}, {17.8, 183.6}, {13.4, 197}, {9.8, 197}}},
};

QColor mix(const QColor& from, const QColor& to, double part) {
    const auto of = [part](int a, int b) { return static_cast<int>(a + (b - a) * part); };
    return QColor(of(from.red(), to.red()), of(from.green(), to.green()), of(from.blue(), to.blue()));
}

}  // namespace

double muscleLevel(double sets) { return sets <= 0 ? 0 : std::min(1.0, 0.4 + 0.6 * sets / 8); }

BodyMap::BodyMap(QQuickItem* parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void BodyMap::setSets(const std::map<Muscle, double>& sets) {
    sets_ = sets;
    update();
}

void BodyMap::paint(QPainter* painter) {
    const QColor skin(0x24, 0x29, 0x2C);
    const QColor head(0x33, 0x39, 0x3D);
    const QColor idle(0x52, 0x5B, 0x60);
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
        for (const bool mirrored : {false, true}) body = body.united(outline(BODY, mirrored, 0.16));
        painter->fillPath(body, skin);
        painter->fillPath(outline(HEAD, false, 0.17), head);
        for (const Shape& shape : *side) {
            const auto found = sets_.find(shape.muscle);
            const double level = muscleLevel(found == sets_.end() ? 0 : found->second);
            const QColor colour = mix(idle, WORKED, level);
            for (const bool mirrored : {false, true}) {
                const QPainterPath path = outline(shape.points, mirrored);
                // Light from above, so every muscle bulges.
                QLinearGradient light(0, path.boundingRect().top(), 0, path.boundingRect().bottom());
                light.setColorAt(0, mix(colour, Qt::white, 0.14));
                light.setColorAt(1, mix(colour, Qt::black, 0.2));
                painter->fillPath(path, light);
            }
        }
        painter->restore();
        middle += WIDE + BETWEEN;
    }
}

}  // namespace hermes::gym

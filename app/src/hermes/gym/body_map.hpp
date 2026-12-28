// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/exercise_library.hpp"

#include <QQuickPaintedItem>

#include <map>

namespace hermes::gym {

/// How strongly a muscle is coloured after that many sets: 0 for none, 1 from eight sets on.
double muscleLevel(double sets);

/// A body from the front and from behind, each muscle coloured by the sets it did.
class BodyMap : public QQuickPaintedItem {
    Q_OBJECT
public:
    explicit BodyMap(QQuickItem* parent);
    void setSets(const std::map<Muscle, double>& sets);
    void paint(QPainter* painter) override;

private:
    std::map<Muscle, double> sets_;
};

}  // namespace hermes::gym

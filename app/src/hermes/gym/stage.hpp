// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/figure.hpp"

namespace hermes {
class GymStore;
}

namespace hermes::gym {

/// The light behind the figure, falling off to the page's ground at every edge.
const QImage& stageLight();

/// The ground of a rest: the level's top, and its foot, which the small rest bar has too.
QColor levelTop();
QColor levelFoot();

/// The look chosen in the settings.
FigureLook figureLook(const GymStore& store);
void setFigureLook(GymStore& store, FigureLook look);

}  // namespace hermes::gym

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QColor>
#include <Qt>

namespace hermes::map {

enum class MapStyle { Night, Day };

MapStyle styleFor(Qt::ColorScheme scheme);
QByteArray styleJson(MapStyle style);

struct RouteColors {
    QColor line;
    QColor casing;
};
RouteColors routeColors(MapStyle style);

}  // namespace hermes::map

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/map/map_style.hpp"

#include <QFile>

namespace hermes::map {

MapStyle styleFor(Qt::ColorScheme scheme) {
    return scheme == Qt::ColorScheme::Dark ? MapStyle::Night : MapStyle::Day;
}

QByteArray styleJson(MapStyle style) {
    QFile file(style == MapStyle::Night ? QStringLiteral(":/map/night.json") : QStringLiteral(":/map/day.json"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

RouteColors routeColors(MapStyle style) {
    if (style == MapStyle::Night) return {QColor(0xF0, 0x71, 0x4F), QColor(0x0C, 0x0D, 0x0E)};
    return {QColor(0xD3, 0x40, 0x1F), Qt::white};
}

}  // namespace hermes::map

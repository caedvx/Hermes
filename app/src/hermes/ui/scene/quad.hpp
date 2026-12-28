// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QRectF>
#include <QSGGeometry>

namespace hermes::ui {

/// A rectangle as two triangles, each corner carrying its position relative to `local`'s top-left in the texture
/// coordinate, so a shader knows where in the shape every pixel is.
void setQuad(QSGGeometry& geometry, const QRectF& rect, const QPointF& localOrigin);

}  // namespace hermes::ui

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/picture.hpp"

#include <QQuickWindow>
#include <QSGImageNode>

#include <utility>

namespace hermes::ui {

void Picture::setImage(const QImage& image) {
    image_ = image;
    fresh_ = true;
    update();
}

QSGNode* Picture::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGImageNode*>(old);
    if (image_.isNull()) return node;
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        fresh_ = true;
    }
    if (std::exchange(fresh_, false)) node->setTexture(window()->createTextureFromImage(image_));
    node->setRect(boundingRect());
    return node;
}

}  // namespace hermes::ui

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickItem>

namespace hermes::ui {

/// An image stretched over the item.
class Picture : public QQuickItem {
    Q_OBJECT
public:
    explicit Picture(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
    void setImage(const QImage& image);
    const QImage& image() const { return image_; }

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QImage image_;
    bool fresh_ = false;
};

}  // namespace hermes::ui

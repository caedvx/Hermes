// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QQuickItem>
#include <QStringList>

namespace hermes::ui {

/// One line of text, elided with "…" when wider than the item's width (0 = never elide). Its implicit size is the
/// text's own, so a parent can lay it out. Text enlarged by its owner is made smaller again before it is elided.
class Text : public QQuickItem {
    Q_OBJECT

public:
    explicit Text(QQuickItem* parent = nullptr);
    Text(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent = nullptr);

    void setText(const QString& text);
    void setFont(const QFont& font);
    void setColor(const QColor& color);
    const QString& text() const { return text_; }
    /// Sets the width. Text enlarged by its owner goes on over up to `most` lines instead of being cut. Returns the
    /// height, which is then the implicit one too.
    double fit(double width, int most = 3);
    /// Whether some of it is left out with "…".
    bool cut() const;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void measure();
    struct Lines {
        QFont font;
        QStringList text;
    };
    /// The lines for this width and their size, the last one cut where even they are too few.
    Lines broken(double width) const;

    QString text_;
    QFont font_;
    QColor color_ = Qt::white;
    int most_ = 1;
};

}  // namespace hermes::ui

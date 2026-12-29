// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

class QQuickTextEdit;

namespace hermes::ui {

class RoundedRect;
class Text;

/// Entry over several lines, growing with its text. Stops at `most` characters.
class TextArea : public QQuickItem {
    Q_OBJECT
public:
    TextArea(const QString& hint, int most, QQuickItem* parent = nullptr);
    QString text() const;
    void setText(const QString& text);
    void focusField();
    /// Gives up focus, which also hides the phone keyboard.
    void leave();
    bool focused() const;
    /// The height the text asks for at this width.
    double wrap(double width);

signals:
    void edited(const QString& text);
    void focusChanged(bool focused);
    /// The text asks for another height now.
    void grown();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    int most_;
    double asked_ = 0;
    RoundedRect* ground_;
    QQuickTextEdit* input_;
    Text* hint_;
};

}  // namespace hermes::ui

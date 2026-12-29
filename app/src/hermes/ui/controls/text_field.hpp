// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

class QQuickTextInput;

namespace hermes::ui {

class RoundedRect;
class Text;

/// Single-line entry on Qt's private text input, which brings the cursor, selection, phone keyboard and clipboard.
/// Taking focus selects everything, so typing replaces the old number.
class TextField : public QQuickItem {
    Q_OBJECT
public:
    explicit TextField(QQuickItem* parent = nullptr);
    QString text() const;
    void setText(const QString& text);
    void focusField();
    /// Gives up focus, which also hides the phone keyboard.
    void leave();
    void setInputHints(Qt::InputMethodHints hints);
    /// Reads as a heading, large and left, and shows it is a field only while it is typed in.
    void setHeading();
    /// The one number of a page: very large, with no ground until it is typed in.
    void setBig(double px);
    /// The same, left aligned.
    void setHero(double px);
    /// Left aligned, with a hint while it is empty.
    void setSearch(const QString& hint);
    /// The text's own width.
    double textWidth() const;
    bool focused() const;

signals:
    void edited(const QString& text);
    void submitted();
    void focusChanged(bool focused);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    RoundedRect* ground_;
    QQuickTextInput* input_;
    Text* hint_ = nullptr;
    bool heading_ = false;
    bool bare_ = false;
};

}  // namespace hermes::ui

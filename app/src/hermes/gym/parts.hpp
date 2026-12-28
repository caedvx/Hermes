// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"

#include <vector>

class QTimer;

namespace hermes::gym {

enum class Sign { Left, Right, Up, Down, Plus, Minus, Cross, Check };

/// A small line drawing, sharp at any size.
class Glyph : public QQuickItem {
public:
    Glyph(Sign sign, double side, const QColor& color, QQuickItem* parent);
};

/// A square key with a sign. A repeating one goes on for as long as it is held.
class Key : public ui::Pressable {
    Q_OBJECT
public:
    Key(Sign sign, bool repeats, QQuickItem* parent);
    /// The sign alone, for keys that stand in a list.
    void setBare();
    /// Dimmed and dead, where the key can do nothing.
    void setDead();

signals:
    void struck();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    ui::RoundedRect* ground_;
    Glyph* glyph_;
    QTimer* repeat_ = nullptr;
    bool repeated_ = false;
    bool bare_ = false;
    void colour(bool pressed);
};

/// A tappable line: a name, a quieter line under it, and something on the right.
class Row : public ui::Pressable {
    Q_OBJECT
public:
    Row(const QString& title, const QString& detail, const QString& right, QQuickItem* parent);
    void setHairline(bool shown);
    void setChevron();
    void setChecked(bool checked);
    /// Free space kept at the right for keys the caller puts there.
    void setInset(double left, double right);
    QString title() const { return title_->text(); }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();
    ui::RoundedRect* ground_;
    ui::RoundedRect* line_;
    ui::Text* title_;
    ui::Text* detail_;
    ui::Text* right_;
    Glyph* mark_ = nullptr;
    double insetLeft_ = 0;
    double insetRight_ = 0;
};

/// A choice that is on or off.
class Chip : public ui::Pressable {
    Q_OBJECT
public:
    Chip(const QString& label, QQuickItem* parent);
    void setOn(bool on);
    bool on() const { return on_; }
    QString label() const { return label_->text(); }
    double textWidth() const { return label_->implicitWidth(); }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    ui::RoundedRect* ground_;
    ui::Text* label_;
    bool on_ = false;
};

/// Lines the chips up in rows as wide as `width`; returns the height they take.
double flow(const std::vector<Chip*>& chips, double y, double width);

/// Text over as many lines as its width asks for.
class Paragraph : public QQuickItem {
public:
    Paragraph(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent);
    /// Breaks the lines for this width and returns the height they take.
    double wrap(double width);
    const QString& text() const { return text_; }

private:
    QString text_;
    QFont font_;
    QColor color_;
    double wrapped_ = -1;
};

/// The largest size from `most` down to `least` at which the text fits.
double fitted(const QString& text, double width, double most, double least);

}  // namespace hermes::gym

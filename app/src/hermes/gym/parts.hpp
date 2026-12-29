// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"

#include <array>
#include <vector>

class QTimer;

namespace hermes::gym {

enum class Sign { Left, Right, Up, Down, Plus, Minus, Cross, Check, Grip, Sliders, Day, Lines, Route, Streets, Aim, Friends, Clap, Chat, Share, Pencil, Bin, More, Trophy };

/// A small line drawing, sharp at any size.
class Glyph : public QQuickItem {
public:
    Glyph(Sign sign, double side, const QColor& color, QQuickItem* parent);
    void setColor(const QColor& color);

private:
    std::vector<ui::RoundedRect*> filled_;
    std::vector<ui::RoundedRect*> ringed_;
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
    void setChevron() { setSign(Sign::Right); }
    void setSign(Sign sign);
    /// The right side matters as much as the name.
    void setRightStrong();
    /// The right side goes beside the quieter line, so the name has the whole width.
    void setRightLow();
    /// Raised while a finger carries it.
    void setLifted(bool lifted);
    void setChecked(bool checked);
    /// Free space kept at the right for keys the caller puts there.
    void setInset(double left, double right);
    void setTitle(const QString& title);
    void setDetail(const QString& detail);
    /// A picture at the left, as high as it is wide.
    void setPicture(const QImage& image, double side);
    /// A second, quieter line at the right.
    void setRightDetail(const QString& detail);
    QString title() const { return title_->text(); }
    /// The height it asks for at this width: `least`, unless larger text needs more.
    double tall(double width, double least);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();
    /// Puts the words in place from the top down and returns how high they stand.
    double arrange(double width);
    ui::RoundedRect* ground_;
    ui::RoundedRect* line_;
    ui::Text* title_;
    ui::Text* detail_;
    ui::Text* right_;
    ui::Text* below_ = nullptr;
    ui::Picture* picture_ = nullptr;
    ui::RoundedRect* frame_ = nullptr;
    Glyph* mark_ = nullptr;
    bool lifted_ = false;
    bool low_ = false;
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
    /// Without a rim of its own while it is off, for a chip in a row that has one.
    void setQuiet();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    ui::RoundedRect* ground_;
    ui::Text* label_;
    bool on_ = false;
    bool quiet_ = false;
};

/// One choice of a few, side by side; more than fit slide under the finger.
class Segments : public QQuickItem {
    Q_OBJECT
public:
    Segments(const QStringList& labels, QQuickItem* parent);
    void select(int index);
    int selected() const { return selected_; }

signals:
    void chosen(int index);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    bool childMouseEventFilter(QQuickItem* item, QEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;

private:
    void place();
    void slideTo(double offset);
    void reveal(const Chip& chip);

    ui::RoundedRect* ground_;
    QQuickItem* window_;
    QQuickItem* strip_;
    /// Over the left and right ends while more is hidden there.
    std::array<ui::RoundedRect*, 2> fades_{};
    std::vector<Chip*> chips_;
    int selected_ = -1;
    double offset_ = 0;
    double most_ = 0;
    double pressX_ = 0;
    double pressOffset_ = 0;
    bool sliding_ = false;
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

/// The largest size from `most`, in the owner's size, down to `least` at which the text fits, for type::exact().
double fitted(const QString& text, double width, double most, double least);

}  // namespace hermes::gym

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"
#include "hermes/gym/figure.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"

namespace hermes::friends {

inline constexpr double THUMB = 64;

/// Does its deed on the second of two taps, and forgets the first after a while.
class TwiceButton : public ui::Button {
    Q_OBJECT
public:
    TwiceButton(const QString& label, const QString& again, QQuickItem* parent);
    /// Room for the wider of its two labels.
    double widest() const { return widest_; }
    /// It changes width with its label, and keeps its right end where it is, or its middle.
    void keepMiddle() { kept_ = 0.5; }

signals:
    void confirmed();

private:
    QString first_;
    QString again_;
    void say(const QString& text);
    QTimer* forget_;
    double widest_ = 0;
    double kept_ = 1;
    bool asked_ = false;
};

/// Clapping hands and how many clapped.
class ClapKey : public ui::Pressable {
    Q_OBJECT
public:
    explicit ClapKey(QQuickItem* parent);
    void show(int claps, bool clapped, bool mine);

signals:
    void clapped(bool on);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();
    ui::RoundedRect* ground_;
    gym::Glyph* sign_;
    ui::Text* count_;
    bool on_ = false;
};

/// The small square at the left of a row: a route, the worked muscles, or a distance.
class Thumb : public QQuickItem {
    Q_OBJECT
public:
    explicit Thumb(QQuickItem* parent);
    void showRoute(const Lines& route);
    void showMuscles(const std::map<Muscle, double>& muscles, gym::FigureLook look);
    void showWords(const QString& big, const QString& small);
    void showSign(gym::Sign sign);
    const QImage& image() const { return picture_->image(); }

private:
    void blank();
    ui::RoundedRect* ground_;
    ui::Picture* picture_;
    ui::RoundedRect* frame_;
    QQuickItem* words_ = nullptr;
    /// Raised by every change, so a figure painted late for an earlier one is dropped.
    int edition_ = 0;
};

/// The route as a line in a square, without a ground.
QImage routeImage(const Lines& route, int side);
bool hasLine(const Lines& route);
/// The most worked muscle in full colour, the others against it.
gym::FigureColours coloursOf(const std::map<Muscle, double>& muscles, gym::FigureLook look);
/// The muscles these exercises train, as sets.
std::map<Muscle, double> musclesOf(const std::vector<PlannedExercise>& exercises);

/// Text over as many lines as it needs, also when a word is longer than a line.
class Words : public gym::Paragraph {
public:
    Words(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent);
};

}  // namespace hermes::friends

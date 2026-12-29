// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

namespace hermes::ui {
class Button;
class ScrollView;
class Text;
}  // namespace hermes::ui

namespace hermes::gym {

class Glyph;

/// One screen of the gym part: a way back on the left, one action on the right, and a scrolling column below.
/// Subclasses fill the column in lay(), which runs again whenever the width changes.
class Page : public QQuickItem {
    Q_OBJECT
public:
    explicit Page(QQuickItem* parent);
    /// Space at the bottom something else covers.
    void setCovered(double height);
    /// What is named on screen, for tests: every text in the column that shows, whole however its lines break.
    QStringList texts() const;
    void press(const QString& label);

signals:
    void back();
    void action();

protected:
    void setBack(const QString& label);
    void setAction(const QString& label);
    /// A quiet word at the right of the header.
    void setNote(const QString& note);
    QQuickItem* column() const;
    double columnWidth() const;
    /// What the column can be high without scrolling.
    double viewHeight() const;
    /// Puts everything in place for this width and returns the column's height.
    virtual double lay(double width) = 0;
    void relay();
    /// Drops everything in the column. Safe from a click inside it.
    void clear();
    void scrollToTop();
    void scrollToEnd();
    /// Room at the foot that stays put; placeFoot() fills it.
    void setFoot(double height) { foot_ = height; }
    double footTop() const { return height() - covered_ - foot_; }
    virtual void placeFoot() {}
    /// Something between the header and the column that does not scroll; `height` is how much it takes.
    void setPinned(double height);
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void placeHeader();

    ui::Button* back_ = nullptr;
    Glyph* chevron_ = nullptr;
    ui::Button* action_ = nullptr;
    ui::Text* note_ = nullptr;
    ui::ScrollView* view_;
    double covered_ = 0;
    double pinned_ = 0;
    double foot_ = 0;
};

}  // namespace hermes::gym

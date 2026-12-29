// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends/stack_page.hpp"

class QTimer;

namespace hermes::gym {
class Key;
class Segments;
}  // namespace hermes::gym

namespace hermes::friends {

enum class Tab { Feed, Board, Plans };

/// The start of the friends part: its name, the way to the people, and the three tabs over the column. Pulled down it
/// asks for news.
class TabPage : public StackPage {
    Q_OBJECT
public:
    TabPage(Tab tab, QQuickItem* parent);
    /// News are on their way; said only when that takes a while.
    void setBusy(bool busy);
    /// How far down it is scrolled.
    double offset() const;
    void scrollBack(double offset);

signals:
    void chose(hermes::friends::Tab tab);
    void openPeople();
    void pulled();
    /// The end of the column is near.
    void nearEnd();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    double lay(double width) override;

private:
    void moved();
    ui::Text* title_;
    ui::Text* news_;
    gym::Key* people_;
    gym::Segments* tabs_;
    QTimer* late_;
    double high_ = 0;
    bool pulled_ = false;
};

}  // namespace hermes::friends

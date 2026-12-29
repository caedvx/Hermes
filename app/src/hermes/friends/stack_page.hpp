// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/ui/controls/button.hpp"

#include <QColor>

#include <functional>
#include <vector>

namespace hermes::ui {
class TextField;
}

namespace hermes::friends {

/// A page whose column is a list of things below each other, with the last problem as a line on top.
class StackPage : public gym::Page {
    Q_OBJECT
public:
    explicit StackPage(QQuickItem* parent) : Page(parent) {}
    void setProblem(const QString& problem);
    void showProblem() { scrollToTop(); }
    virtual void setTyping(bool) {}

protected:
    /// Gives an item its size for this width and says how high it is.
    using Place = std::function<double(double width)>;

    /// Empties the column but for these, which are to be added again.
    void restart(const std::vector<QQuickItem*>& keep = {});
    void add(QQuickItem* item, double before, Place place);
    /// Text over several lines.
    void say(const QString& text, const QFont& font, const QColor& color, double before);
    void say(const QString& text, double before);
    /// A heading that shrinks for a long word.
    void title(const QString& text, double before = 0);
    void heading(const QString& text, double before);
    /// A heading with a quiet key at its right end.
    ui::Button* headingWith(const QString& text, const QString& label, double before);
    /// Across the page, or in the middle and only as wide as it needs for a plain one.
    template <typename Made>
    Made* button(Made* made, double before) {
        addButton(made, before);
        return made;
    }
    void addField(ui::TextField* field, double before);
    /// Shares the width evenly.
    void beside(const std::vector<ui::Button*>& buttons, double before);

    double lay(double width) override;

private:
    struct Item {
        QQuickItem* item;
        double before;
        Place place;
    };
    void addButton(ui::Button* button, double before);

    std::vector<Item> items_;
    QString problem_;
    QQuickItem* problemLine_ = nullptr;
};

}  // namespace hermes::friends

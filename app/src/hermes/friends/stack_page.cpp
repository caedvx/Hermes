// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/stack_page.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

void drop(QQuickItem* item, QObject* listener) {
    item->disconnect(listener);
    item->setVisible(false);
    item->setParentItem(nullptr);
    item->deleteLater();
}

}  // namespace

void StackPage::setProblem(const QString& problem) {
    if (problem == problem_) return;
    problem_ = problem;
    if (problemLine_) drop(std::exchange(problemLine_, nullptr), this);
    if (!problem.isEmpty()) problemLine_ = new Words(problem, type::text(15), colors::Ink2, column());
    announce(window(), problem);
    relay();
}

void StackPage::restart(const std::vector<QQuickItem*>& keep) {
    for (const Item& each : std::exchange(items_, {}))
        if (std::ranges::find(keep, each.item) == keep.end()) drop(each.item, this);
}

void StackPage::add(QQuickItem* item, double before, Place place) { items_.push_back({item, before, std::move(place)}); }

void StackPage::say(const QString& text, const QFont& font, const QColor& color, double before) {
    auto* words = new Words(text, font, color, column());
    add(words, before, [words](double width) { return words->wrap(width); });
}

void StackPage::say(const QString& text, double before) { say(text, type::text(16), colors::Ink2, before); }

void StackPage::title(const QString& text, double before) {
    auto* holder = new QQuickItem(column());
    add(holder, before, [holder, text](double width) {
        if (holder->width() == width) return holder->height();
        qDeleteAll(holder->childItems());
        double size = type::sized(29);
        for (const QString& word : text.split(QLatin1Char(' '))) size = std::min(size, gym::fitted(word, width, 29, 19));
        auto* words = new Words(text, type::exact(size, QFont::Bold), colors::Ink, holder);
        speakAsHeading(words);
        holder->setSize(QSizeF(width, words->wrap(width)));
        return holder->height();
    });
}

void StackPage::heading(const QString& text, double before) {
    auto* made = new Text(text, type::text(20, QFont::Bold), colors::Ink, column());
    speakAsHeading(made);
    add(made, before, [made](double width) {
        return made->fit(width);
    });
}

Button* StackPage::headingWith(const QString& text, const QString& label, double before) {
    auto* line = new QQuickItem(column());
    auto* words = new Text(text, type::text(20, QFont::Bold), colors::Ink, line);
    auto* made = new Button(label, Button::Kind::Plain, line);
    speakAsHeading(words);
    speakAbout(made, text);
    add(line, before, [line, words, made](double width) {
        made->setSize(QSizeF(made->implicitWidth(), touch::TARGET));
        made->setPosition(QPointF(width - made->width() + 12, 0));
        const double high = std::max(touch::TARGET, words->fit(width - made->width()));
        words->setPosition(QPointF(0, (high - words->implicitHeight()) / 2));
        made->setY((high - touch::TARGET) / 2);
        line->setSize(QSizeF(width, high));
        return high;
    });
    return made;
}

void StackPage::addButton(Button* button, double before) {
    if (auto* twice = dynamic_cast<TwiceButton*>(button)) twice->keepMiddle();
    add(button, before, [button](double width) {
        const bool plain = button->kind() == Button::Kind::Plain;
        button->setSize(plain ? QSizeF(std::min(width, button->implicitWidth()), touch::TARGET) : QSizeF(width, 56));
        button->setX(plain ? (width - button->width()) / 2 : 0);
        return button->height();
    });
}

void StackPage::addField(TextField* field, double before) {
    add(field, before, [field](double width) {
        field->setSize(QSizeF(width, 52));
        return 52.0;
    });
}

void StackPage::beside(const std::vector<Button*>& buttons, double before) {
    auto* line = new QQuickItem(column());
    for (Button* each : buttons) each->setParentItem(line);
    add(line, before, [line, buttons](double width) {
        constexpr double GAP = 10;
        const double each = (width + GAP) / static_cast<double>(buttons.size()) - GAP;
        for (std::size_t i = 0; i < buttons.size(); ++i) {
            buttons[i]->setPosition(QPointF((each + GAP) * static_cast<double>(i), 0));
            buttons[i]->setSize(QSizeF(each, 52));
        }
        line->setSize(QSizeF(width, 52));
        return 52.0;
    });
}

double StackPage::lay(double width) {
    double y = 0;
    if (auto* line = static_cast<Words*>(problemLine_)) y = line->wrap(width) + 12;
    bool first = true;
    for (const Item& each : items_) {
        if (!std::exchange(first, false)) y += each.before;
        const double high = each.place(width);
        each.item->setY(y);
        y += high;
    }
    return y;
}

}  // namespace hermes::friends

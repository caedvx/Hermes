// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <cstdint>
#include <optional>
#include <vector>

namespace hermes::ui {
class Button;
class RoundedRect;
class ScrollView;
class Text;
class TextField;
}  // namespace hermes::ui

namespace hermes::proof {

/// The scroll offset that puts a field (its edges as they are now, in the view) 12 px clear of the keyboard and of
/// the view's top. Unchanged when it is clear already.
double offsetToClear(double offset, double fieldTop, double fieldBottom, std::optional<double> keyboardTop);

/// "82,5" and "82.5" alike; nothing for text that is no weight from 0 to 9999 kg.
std::optional<std::int64_t> parseGrams(const QString& text);

/// Six exercises with four sets each, typed in the way a gym session will be.
class SetsScreen : public QQuickItem {
    Q_OBJECT
public:
    explicit SetsScreen(QQuickItem* parent = nullptr);
    ui::TextField* weightField(int set) const { return sets_[static_cast<std::size_t>(set)].weight; }
    std::int64_t grams(int set) const { return sets_[static_cast<std::size_t>(set)].grams; }
    /// In this item's coordinates.
    void setKeyboardTop(std::optional<double> top);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    struct Set {
        ui::TextField* weight;
        ui::TextField* reps;
        std::int64_t grams;
        int count;
    };
    void addSet(double y, int number, std::int64_t grams, int count);
    void wire(ui::TextField* field);
    void step(int by);
    void reveal(ui::TextField* field);
    void followKeyboard();
    void place();

    ui::ScrollView* view_;
    QQuickItem* bar_;
    ui::RoundedRect* barGround_;
    ui::Button* previous_;
    ui::Button* next_;
    ui::Button* done_;
    std::vector<Set> sets_;
    std::vector<ui::TextField*> order_;
    ui::TextField* current_ = nullptr;
    std::optional<double> keyboardTop_;
};

}  // namespace hermes::proof

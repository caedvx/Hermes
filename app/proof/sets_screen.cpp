// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sets_screen.hpp"

#include "proof_window.hpp"

#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <QInputMethod>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <cmath>

namespace hermes::proof {

using namespace hermes::ui;

namespace {

constexpr double CLEAR = 12;
constexpr double ROW = 56;
constexpr double HEAD = 64;
constexpr double GAP = 20;
constexpr double BAR = 60;
constexpr double LAST_X = 32;
constexpr double WEIGHT_X = 150;
constexpr double FIELD_GAP = 12;

struct Exercise {
    const char* name;
    std::array<std::int64_t, 4> grams;
    std::array<int, 4> counts;
};

constexpr std::array<Exercise, 6> ROUTINE{{
    {"Squat", {80'000, 90'000, 100'000, 100'000}, {8, 6, 5, 5}},
    {"Bench press", {60'000, 70'000, 75'000, 75'000}, {8, 6, 5, 5}},
    {"Barbell row", {60'000, 65'000, 65'000, 65'000}, {10, 8, 8, 8}},
    {"Overhead press", {35'000, 40'000, 42'500, 42'500}, {8, 6, 5, 5}},
    {"Romanian deadlift", {80'000, 90'000, 90'000, 90'000}, {10, 8, 8, 8}},
    {"Pull-up", {0, 5'000, 5'000, 0}, {8, 6, 6, 8}},
}};

QString kilos(std::int64_t grams) { return QString::number(static_cast<double>(grams) / 1000, 'g', 7); }

}  // namespace

double offsetToClear(double offset, double fieldTop, double fieldBottom, std::optional<double> keyboardTop) {
    if (!keyboardTop) return offset;
    if (fieldBottom > *keyboardTop - CLEAR) return offset + fieldBottom - (*keyboardTop - CLEAR);
    if (fieldTop < CLEAR) return offset + fieldTop - CLEAR;
    return offset;
}

std::optional<std::int64_t> parseGrams(const QString& text) {
    static const QRegularExpression weight(QStringLiteral(R"(\A[0-9]{1,4}([.,][0-9]{0,3})?\z)"));
    QString trimmed = text.trimmed();
    if (!weight.match(trimmed).hasMatch()) return std::nullopt;
    return std::llround(trimmed.replace(QLatin1Char(','), QLatin1Char('.')).toDouble() * 1000);
}

SetsScreen::SetsScreen(QQuickItem* parent)
    : QQuickItem(parent),
      view_(new ScrollView(this)),
      bar_(new QQuickItem(this)),
      barGround_(new RoundedRect(bar_)),
      previous_(new Button(QStringLiteral("Previous"), Button::Kind::Neutral, bar_)),
      next_(new Button(QStringLiteral("Next"), Button::Kind::Neutral, bar_)),
      done_(new Button(QStringLiteral("Done"), Button::Kind::Primary, bar_)) {
    view_->setGutter(touch::GUTTER);
    barGround_->setColor(colors::Panel);
    bar_->setVisible(false);

    double y = 0;
    for (const Exercise& exercise : ROUTINE) {
        auto* name = new Text(QLatin1StringView(exercise.name), type::text(20, QFont::Bold), colors::Ink, view_->content());
        name->setPosition(QPointF(0, y + 12));
        for (const auto& [label, x] : {std::pair{"Last", LAST_X}, std::pair{"kg", WEIGHT_X}, std::pair{"Reps", -1.0}}) {
            auto* head = new Text(QLatin1StringView(label), type::text(14), colors::Ink3, view_->content());
            head->setObjectName(QLatin1StringView(label));
            head->setPosition(QPointF(x, y + 42));
        }
        y += HEAD;
        for (std::size_t i = 0; i < 4; ++i, y += ROW)
            addSet(y, static_cast<int>(i) + 1, exercise.grams[i], exercise.counts[i]);
        y += GAP;
    }
    view_->setContentHeight(y);

    connect(previous_, &Pressable::clicked, this, [this] { step(-1); });
    connect(next_, &Pressable::clicked, this, [this] { step(1); });
    connect(done_, &Pressable::clicked, this, [this] {
        if (current_) current_->leave();
    });
    const QInputMethod* input = QGuiApplication::inputMethod();
    connect(input, &QInputMethod::keyboardRectangleChanged, this, &SetsScreen::followKeyboard);
    connect(input, &QInputMethod::visibleChanged, this, &SetsScreen::followKeyboard);
}

void SetsScreen::addSet(double y, int number, std::int64_t grams, int count) {
    QQuickItem* content = view_->content();
    const auto label = [&](const QString& text, double x) {
        auto* item = new Text(text, type::text(16), colors::Ink3, content);
        item->setPosition(QPointF(x, y + (ROW - item->implicitHeight()) / 2));
    };
    label(QString::number(number), 0);
    label(QStringLiteral("%1 × %2").arg(kilos(grams)).arg(count), LAST_X);

    auto* weight = new TextField(content);
    auto* reps = new TextField(content);
    weight->setInputHints(Qt::ImhFormattedNumbersOnly);
    reps->setInputHints(Qt::ImhDigitsOnly);
    weight->setText(kilos(grams));
    reps->setText(QString::number(count));
    weight->setPosition(QPointF(WEIGHT_X, y + (ROW - touch::TARGET) / 2));
    reps->setY(y + (ROW - touch::TARGET) / 2);

    const std::size_t at = sets_.size();
    sets_.push_back({weight, reps, grams, count});
    connect(weight, &TextField::edited, this, [this, at](const QString& text) {
        if (const auto typed = parseGrams(text)) sets_[at].grams = *typed;
    });
    connect(reps, &TextField::edited, this, [this, at](const QString& text) {
        bool ok = false;
        const int typed = text.trimmed().toInt(&ok);
        if (ok && typed >= 0 && typed <= 999) sets_[at].count = typed;
    });
    connect(weight, &TextField::focusChanged, this, [this, at](bool focused) {
        if (!focused) sets_[at].weight->setText(kilos(sets_[at].grams));
    });
    connect(reps, &TextField::focusChanged, this, [this, at](bool focused) {
        if (!focused) sets_[at].reps->setText(QString::number(sets_[at].count));
    });
    wire(weight);
    wire(reps);
}

void SetsScreen::wire(TextField* field) {
    order_.push_back(field);
    connect(field, &TextField::submitted, this, [this] { step(1); });
    connect(field, &TextField::focusChanged, this, [this, field](bool focused) {
        if (focused) {
            current_ = field;
            reveal(field);
        } else if (current_ == field) {
            current_ = nullptr;
        }
    });
}

void SetsScreen::step(int by) {
    const auto at = std::ranges::find(order_, current_);
    if (at == order_.end()) return;
    const auto next = at - order_.begin() + by;
    if (next < 0) return;
    if (next >= std::ssize(order_)) return current_->leave();
    order_[static_cast<std::size_t>(next)]->focusField();
}

void SetsScreen::reveal(TextField* field) {
    if (!keyboardTop_) return;
    // Measured from where the content rests, so a glide still under way does not add up.
    const double top = field->y() - view_->offset();
    view_->scrollTo(offsetToClear(view_->offset(), top, top + field->height(), *keyboardTop_ - BAR), true);
}

void SetsScreen::followKeyboard() {
    if (!window() || !isVisible()) return;
    const auto top = keyboardTop(*window());
    setKeyboardTop(top ? std::optional(mapFromScene(QPointF(0, *top)).y()) : std::nullopt);
}

void SetsScreen::setKeyboardTop(std::optional<double> top) {
    keyboardTop_ = top;
    place();
    if (current_) reveal(current_);
}

void SetsScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void SetsScreen::place() {
    view_->setSize(size());
    view_->setPadding(0, keyboardTop_ ? std::max(0.0, height() - *keyboardTop_ + BAR + CLEAR) : CLEAR);
    const double wide = width() - 2 * touch::GUTTER;
    const double field = (wide - WEIGHT_X - FIELD_GAP) / 2;
    for (const Set& set : sets_) {
        set.weight->setWidth(field);
        set.reps->setWidth(field);
        set.reps->setX(WEIGHT_X + field + FIELD_GAP);
    }
    for (QQuickItem* child : view_->content()->childItems())
        if (child->objectName() == QLatin1StringView("Reps")) child->setX(WEIGHT_X + field + FIELD_GAP);

    bar_->setVisible(keyboardTop_.has_value());
    if (!keyboardTop_) return;
    bar_->setPosition(QPointF(0, *keyboardTop_ - BAR));
    bar_->setSize(QSizeF(width(), BAR));
    barGround_->setSize(bar_->size());
    double x = touch::GUTTER;
    for (Button* button : {previous_, next_, done_}) {
        button->setSize(QSizeF((wide - 16) / 3, touch::TARGET));
        button->setPosition(QPointF(x, (BAR - touch::TARGET) / 2));
        x += button->width() + 8;
    }
}

}  // namespace hermes::proof

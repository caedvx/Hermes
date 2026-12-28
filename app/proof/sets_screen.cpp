// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sets_screen.hpp"

#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <map>

namespace hermes::proof {

using namespace hermes::ui;

namespace {

/// No selection handles and no Cut and Copy menu over the numbers.
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double CLEAR = 12;
constexpr double ROW = 56;
constexpr double HEAD = 72;
constexpr double GAP = 20;
constexpr double BAR = 60;
constexpr double LAST_X = 32;
constexpr double WEIGHT_X = 150;
constexpr double FIELD_GAP = 12;

constexpr int SETS = 4;

QString kilos(std::int64_t grams) { return QString::number(static_cast<double>(grams) / 1000, 'g', 7); }

QString lastTime(const GymSet& set) {
    if (set.grams && set.reps) return QStringLiteral("%1 \u00d7 %2").arg(kilos(*set.grams)).arg(*set.reps);
    if (set.grams) return QStringLiteral("%1 kg").arg(kilos(*set.grams));
    if (set.reps) return QStringLiteral("%1 reps").arg(*set.reps);
    return QStringLiteral("\u2013");
}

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

SetsScreen::SetsScreen(GymStore& store, const QString& day, QQuickItem* parent)
    : QQuickItem(parent),
      store_(store),
      day_(day),
      view_(new ScrollView(this)),
      add_(new Button(QStringLiteral("Add exercise"), Button::Kind::Neutral, view_->content())),
      bar_(new QQuickItem(this)),
      barGround_(new RoundedRect(bar_)),
      previous_(new Button(QStringLiteral("Previous"), Button::Kind::Neutral, bar_)),
      next_(new Button(QStringLiteral("Next"), Button::Kind::Neutral, bar_)),
      done_(new Button(QStringLiteral("Done"), Button::Kind::Primary, bar_)) {
    view_->setGutter(touch::GUTTER);
    barGround_->setColor(colors::Panel);
    bar_->setVisible(false);

    for (const GymExercise& exercise : store_.exercises()) append(exercise);
    load();

    connect(add_, &Pressable::clicked, this, &SetsScreen::addExercise);
    connect(previous_, &Pressable::clicked, this, [this] { step(-1); });
    connect(next_, &Pressable::clicked, this, [this] { step(1); });
    connect(done_, &Pressable::clicked, this, [this] {
        if (current_) current_->leave();
    });
}

void SetsScreen::append(const GymExercise& exercise) {
    auto* name = new TextField(view_->content());
    name->setHeading();
    name->setInputHints(Qt::ImhNoPredictiveText | PLAIN);
    name->setText(exercise.name);
    name->setPosition(QPointF(0, end_));
    names_.push_back(name);
    const auto keep = [this, name, id = exercise.id] {
        if (const QString typed = name->text().trimmed(); !typed.isEmpty()) store_.rename(id, typed);
    };
    connect(name, &TextField::edited, this, keep);
    connect(name, &TextField::submitted, name, &TextField::leave);
    connect(name, &TextField::focusChanged, this, [this, name, keep, id = exercise.id](bool focused) {
        if (focused) return;
        keep();
        name->setText(store_.name(id));
    });
    track(name);

    for (const auto& [label, x] : {std::pair{"Last", LAST_X}, std::pair{"kg", WEIGHT_X}, std::pair{"Reps", -1.0}}) {
        auto* head = new Text(QLatin1StringView(label), type::text(14), colors::Ink3, view_->content());
        head->setObjectName(QLatin1StringView(label));
        head->setPosition(QPointF(x, end_ + 50));
    }
    end_ += HEAD;
    for (int number = 1; number <= SETS; ++number) addSet(exercise.id, number);
    end_ += GAP;
    add_->setY(end_);
    view_->setContentHeight(end_ + touch::TARGET + GAP);
}

void SetsScreen::addSet(std::int64_t exercise, int number) {
    QQuickItem* content = view_->content();
    auto* index = new Text(QString::number(number), type::text(16), colors::Ink3, content);
    index->setPosition(QPointF(0, end_ + (ROW - index->height()) / 2));
    auto* last = new Text(QStringLiteral("0"), type::text(16), colors::Ink2, content);
    last->setPosition(QPointF(LAST_X, end_ + (ROW - last->height()) / 2));

    auto* weight = new TextField(content);
    auto* reps = new TextField(content);
    weight->setInputHints(Qt::ImhFormattedNumbersOnly | PLAIN);
    reps->setInputHints(Qt::ImhDigitsOnly | PLAIN);
    weight->setPosition(QPointF(WEIGHT_X, end_ + (ROW - touch::TARGET) / 2));
    reps->setY(weight->y());
    end_ += ROW;

    const std::size_t at = sets_.size();
    sets_.push_back({exercise, number, last, weight, reps, {}});
    const auto keep = [this, at] {
        const Set& set = sets_[at];
        store_.save(day_, set.exercise, set.number, set.done);
    };
    connect(weight, &TextField::edited, this, [this, at, keep](const QString& text) {
        const auto typed = parseGrams(text);
        if (!typed && !text.trimmed().isEmpty()) return;
        sets_[at].done.grams = typed;
        keep();
    });
    connect(reps, &TextField::edited, this, [this, at, keep](const QString& text) {
        bool ok = false;
        const int typed = text.trimmed().toInt(&ok);
        ok = ok && typed >= 0 && typed <= 999;
        if (!ok && !text.trimmed().isEmpty()) return;
        sets_[at].done.reps = ok ? std::optional(typed) : std::nullopt;
        keep();
    });
    for (TextField* field : {weight, reps}) {
        connect(field, &TextField::focusChanged, this, [this, at](bool focused) {
            if (!focused) show(sets_[at]);
        });
        wire(field);
    }
}

void SetsScreen::show(const Set& set) {
    set.weight->setText(set.done.grams ? kilos(*set.done.grams) : QString());
    set.reps->setText(set.done.reps ? QString::number(*set.done.reps) : QString());
}

void SetsScreen::load() {
    std::map<std::int64_t, std::pair<GymSets, GymSets>> stored;
    for (Set& set : sets_) {
        auto found = stored.find(set.exercise);
        if (found == stored.end())
            found = stored.emplace(set.exercise, std::pair{store_.sets(day_, set.exercise),
                                                           store_.lastBefore(day_, set.exercise)}).first;
        const auto& [now, before] = found->second;
        const auto of = [&](const GymSets& sets) {
            const auto it = sets.find(set.number);
            return it == sets.end() ? GymSet{} : it->second;
        };
        set.done = of(now);
        set.last->setText(lastTime(of(before)));
        show(set);
    }
}

void SetsScreen::setDay(const QString& day) {
    if (day_ == day) return;
    day_ = day;
    load();
}

QString SetsScreen::lastText(int set) const { return sets_[static_cast<std::size_t>(set)].last->text(); }

void SetsScreen::addExercise() {
    const QString name = QStringLiteral("New exercise");
    append({store_.addExercise(name), name});
    load();
    place();
    names_.back()->focusField();
}

void SetsScreen::wire(TextField* field) {
    order_.push_back(field);
    connect(field, &TextField::submitted, this, [this] { step(1); });
    track(field);
}

void SetsScreen::track(TextField* field) {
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
    if (!current_) return;
    auto at = std::ranges::find(order_, current_);
    // From a name, on to the numbers under it or back to the ones above.
    if (at == order_.end()) {
        at = std::ranges::find_if(order_, [this](const TextField* field) { return field->y() > current_->y(); });
        if (by > 0) --by;
    }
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

void SetsScreen::setKeyboardTop(std::optional<double> top) {
    if (keyboardTop_ == top) return;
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
    add_->setSize(QSizeF(wide, touch::TARGET));
    for (TextField* name : names_) name->setWidth(wide);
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

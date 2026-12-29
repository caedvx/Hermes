// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/controls/text_area.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QtQuick/private/qquicktextedit_p.h>

#include <algorithm>

namespace hermes::ui {

namespace {
constexpr double PAD = 14;
constexpr double LEAST = 56;
}  // namespace

TextArea::TextArea(const QString& hint, int most, QQuickItem* parent)
    : QQuickItem(parent),
      most_(most),
      ground_(new RoundedRect(this)),
      input_(new QQuickTextEdit(this)),
      hint_(new Text(hint, type::text(17), colors::Ink3, this)) {
    ground_->setColor(colors::Raised);
    ground_->setRadius(12);
    ground_->setBorder(colors::Edge, 1);
    input_->setFont(type::text(17));
    input_->setColor(colors::Ink);
    input_->setSelectionColor(colors::white(0.28));
    input_->setSelectedTextColor(colors::Ink);
    input_->setTextFormat(QQuickTextEdit::PlainText);
    input_->setWrapMode(QQuickTextEdit::Wrap);
    input_->setRenderType(QQuickTextEdit::QtRendering);
    input_->setPadding(PAD);
    hint_->setPosition(QPointF(PAD, PAD));
    connect(input_, &QQuickTextEdit::textChanged, this, [this] {
        const QString typed = input_->text();
        if (typed.size() > most_) return input_->remove(most_, static_cast<int>(typed.size()));
        hint_->setVisible(typed.isEmpty());
        emit edited(typed);
        if (const double asks = wrap(width()); asks != asked_) {
            asked_ = asks;
            emit grown();
        }
    });
    connect(input_, &QQuickItem::activeFocusChanged, this, [this](bool focused) {
        ground_->setBorder(focused ? colors::Ink : colors::Edge, focused ? 2 : 1);
        emit focusChanged(focused);
    });
    speak(this, [this] {
        return Speech{.name = hint_->text(), .role = QAccessible::EditableText, .value = text(), .press = [this] { focusField(); }};
    });
}

QString TextArea::text() const { return input_->text(); }
void TextArea::setText(const QString& text) { input_->setText(text.left(most_)); }
void TextArea::focusField() { input_->forceActiveFocus(Qt::TabFocusReason); }
void TextArea::leave() { input_->setFocus(false); }
bool TextArea::focused() const { return input_->hasActiveFocus(); }

double TextArea::wrap(double width) {
    input_->setWidth(width);
    return std::max(type::high(LEAST), input_->implicitHeight());
}

void TextArea::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    ground_->setSize(next.size());
    hint_->setWidth(next.width() - 2 * PAD);
    input_->setSize(next.size());
}

}  // namespace hermes::ui

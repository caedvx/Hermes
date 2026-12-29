// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/controls/text_field.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QtQuick/private/qquicktextinput_p.h>

namespace hermes::ui {

namespace {

/// How far the ground reaches out past a heading, so the words stay in line with the rest of the page.
constexpr double HEADING_INSET = 10;

}  // namespace

TextField::TextField(QQuickItem* parent)
    : QQuickItem(parent), ground_(new RoundedRect(this)), input_(new QQuickTextInput(this)) {
    ground_->setColor(colors::Raised);
    ground_->setRadius(10);
    ground_->setBorder(colors::Edge, 1);
    input_->setFont(type::text(18, QFont::DemiBold));
    input_->setColor(colors::Ink);
    input_->setSelectionColor(colors::white(0.28));
    input_->setSelectedTextColor(colors::Ink);
    input_->setRenderType(QQuickTextInput::QtRendering);
    input_->setHAlign(QQuickTextInput::AlignHCenter);
    input_->setVAlign(QQuickTextInput::AlignVCenter);
    input_->setClip(true);
    connect(input_, &QQuickTextInput::textEdited, this, [this] { emit edited(input_->text()); });
    connect(input_, &QQuickTextInput::accepted, this, &TextField::submitted);
    connect(input_, &QQuickItem::activeFocusChanged, this, [this](bool focused) {
        ground_->setBorder(focused ? colors::Ink : colors::Edge, focused ? 2 : 1);
        ground_->setVisible(focused || !bare_);
        // After the tap that gave focus has placed the cursor.
        if (focused) QMetaObject::invokeMethod(input_, &QQuickTextInput::selectAll, Qt::QueuedConnection);
        emit focusChanged(focused);
    });
    setImplicitSize(84, touch::TARGET);
    speak(this, [this] {
        return Speech{.name = hint_ ? hint_->text() : QString(), .role = QAccessible::EditableText, .value = text(), .press = [this] { focusField(); }};
    });
}

QString TextField::text() const { return input_->text(); }
void TextField::setText(const QString& text) { input_->setText(text); }
void TextField::focusField() { input_->forceActiveFocus(Qt::TabFocusReason); }
void TextField::leave() { input_->setFocus(false); }
void TextField::setInputHints(Qt::InputMethodHints hints) { input_->setInputMethodHints(hints); }
void TextField::setHeading() {
    heading_ = bare_ = true;
    ground_->setX(-HEADING_INSET);
    ground_->setVisible(focused());
    input_->setFont(type::text(20, QFont::Bold));
    input_->setHAlign(QQuickTextInput::AlignLeft);
}
void TextField::setBig(double px) {
    bare_ = true;
    ground_->setVisible(focused());
    input_->setFont(type::exact(px, QFont::Bold));
}
void TextField::setHero(double px) {
    heading_ = true;
    ground_->setX(-HEADING_INSET);
    ground_->setSize(size() + QSizeF(2 * HEADING_INSET, 0));
    ground_->setRadius(16);
    input_->setHAlign(QQuickTextInput::AlignLeft);
    setBig(px);
}
void TextField::setSearch(const QString& hint) {
    input_->setHAlign(QQuickTextInput::AlignLeft);
    input_->setFont(type::text(17));
    input_->setLeftPadding(16);
    hint_ = new Text(hint, type::text(17), colors::Ink3, this);
    hint_->setX(16);
    connect(input_, &QQuickTextInput::textChanged, this, [this] { hint_->setVisible(input_->text().isEmpty()); });
}
double TextField::textWidth() const { return input_->contentWidth(); }
bool TextField::focused() const { return input_->hasActiveFocus(); }

void TextField::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    ground_->setSize(next.size() + QSizeF(heading_ ? 2 * HEADING_INSET : 0, 0));
    input_->setSize(next.size());
    if (!hint_) return;
    hint_->setWidth(next.width() - 2 * hint_->x());
    hint_->setY((next.height() - hint_->implicitHeight()) / 2);
}

}  // namespace hermes::ui

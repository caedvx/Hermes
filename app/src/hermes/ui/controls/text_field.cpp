// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/controls/text_field.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QtQuick/private/qquicktextinput_p.h>

namespace hermes::ui {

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
        // After the tap that gave focus has placed the cursor.
        if (focused) QMetaObject::invokeMethod(input_, &QQuickTextInput::selectAll, Qt::QueuedConnection);
        emit focusChanged(focused);
    });
    setImplicitSize(84, touch::TARGET);
}

QString TextField::text() const { return input_->text(); }
void TextField::setText(const QString& text) { input_->setText(text); }
void TextField::focusField() { input_->forceActiveFocus(Qt::TabFocusReason); }
void TextField::leave() { input_->setFocus(false); }
void TextField::setInputHints(Qt::InputMethodHints hints) { input_->setInputMethodHints(hints); }
bool TextField::focused() const { return input_->hasActiveFocus(); }

void TextField::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    ground_->setSize(next.size());
    input_->setSize(next.size());
}

}  // namespace hermes::ui

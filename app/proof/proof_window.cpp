// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <QInputMethod>

#include <algorithm>

namespace hermes::proof {

using namespace hermes::ui;

namespace {
/// As high as its words need.
double barHigh() { return 64 + 16 * (type::sized(12) / 12 - 1); }
}

double keyboardEdge(double height, double safeBottom, const QRectF& keyboard) {
    const double clear = height - safeBottom;
    return keyboard.isEmpty() ? clear : std::min(clear, keyboard.top());
}

std::optional<double> keyboardTop(const QQuickWindow& window) {
    const QInputMethod* input = QGuiApplication::inputMethod();
    if (!input->isVisible()) return std::nullopt;
    QRectF rect = input->keyboardRectangle();
#ifdef Q_OS_ANDROID
    // Android's come in physical pixels, against the documentation.
    const double ratio = window.devicePixelRatio();
    rect = QRectF(rect.topLeft() / ratio, rect.size() / ratio);
#endif
    return keyboardEdge(window.height(), window.safeAreaMargins().bottom(), rect);
}

class TabButton : public Pressable {
public:
    TabButton(const QString& name, gym::Sign sign, QQuickItem* parent)
        : Pressable(parent),
          sign_(new gym::Glyph(sign, 22, colors::Ink3, this)),
          label_(new Text(name, type::text(12, QFont::DemiBold), colors::Ink3, this)) {
        speak(this, [this] {
            return Speech{.name = label_->text(), .role = QAccessible::RadioButton, .on = shown_, .press = [this] { emit clicked(); }};
        });
    }
    void setShown(bool shown) {
        shown_ = shown;
        label_->setColor(shown ? colors::Ink : colors::Ink3);
        sign_->setColor(shown ? colors::Ink : colors::Ink3);
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        sign_->setPosition(QPointF((next.width() - sign_->width()) / 2, 11));
        if (type::scale() > 1) label_->setWidth(std::min(label_->implicitWidth(), std::max(1.0, next.width() - 4)));
        label_->setPosition(QPointF((next.width() - (label_->width() > 0 ? label_->width() : label_->implicitWidth())) / 2, 38));
    }

private:
    gym::Glyph* sign_;
    Text* label_;
    bool shown_ = false;
};

ProofWindow::ProofWindow() : line_(new RoundedRect(contentItem())) {
    setTitle(qEnvironmentVariable("HERMES_TITLE", QStringLiteral("Hermes")));
    setColor(colors::Ground);
    setFlag(Qt::ExpandedClientAreaHint);
    line_->setColor(colors::Line);
    makeReadable(this);
    connect(this, &QWindow::safeAreaMarginsChanged, this, &ProofWindow::place);
    const QInputMethod* input = QGuiApplication::inputMethod();
    connect(input, &QInputMethod::keyboardRectangleChanged, this, &ProofWindow::place);
    connect(input, &QInputMethod::visibleChanged, this, &ProofWindow::place);
}

void ProofWindow::addTab(const QString& name, gym::Sign sign, QQuickItem* page) {
    const int index = static_cast<int>(tabs_.size());
    page->setParentItem(contentItem());
    auto* button = new TabButton(name, sign, contentItem());
    connect(button, &Pressable::clicked, this, [this, index] { show(index); });
    tabs_.push_back({button, page});
    show(shown_);
    place();
}

void ProofWindow::clear() {
    for (const Tab& each : tabs_) {
        delete each.button;
        delete each.page;
    }
    tabs_.clear();
    setColor(colors::Ground);
    line_->setColor(colors::Line);
}

void ProofWindow::show(int tab) {
    if (tab != shown_) QGuiApplication::inputMethod()->hide();
    shown_ = tab;
    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
        const Tab& each = tabs_[static_cast<std::size_t>(i)];
        each.button->setShown(i == tab);
        each.page->setVisible(i == tab);
    }
    place();
}

void ProofWindow::setImmersed(QQuickItem* page, bool on) {
    for (Tab& each : tabs_)
        if (each.page == page) each.immersed = on;
    place();
}

void ProofWindow::resizeEvent(QResizeEvent* event) {
    QQuickWindow::resizeEvent(event);
    place();
}

void ProofWindow::place() {
    // While it is filled again the shown tab may still be to come.
    if (shown_ >= static_cast<int>(tabs_.size())) return;
    const QMarginsF safe = safeAreaMargins();
    const double wide = width() - safe.left() - safe.right();
    // While typing the page gets the tabs' room.
    const std::optional<double> keyboard = keyboardTop(*this);
    const double barTop = height() - safe.bottom() - barHigh();
    const bool immersed = tabs_[static_cast<std::size_t>(shown_)].immersed;
    const bool bar = !keyboard && !immersed;
    const double pageBottom = keyboard.value_or(immersed ? height() - safe.bottom() : barTop);
    line_->setVisible(bar);
    line_->setPosition(QPointF(0, barTop));
    line_->setSize(QSizeF(width(), 1));
    const double each = wide / static_cast<double>(tabs_.size());
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        tabs_[i].page->setPosition(QPointF(safe.left(), safe.top()));
        tabs_[i].page->setSize(QSizeF(wide, pageBottom - safe.top()));
        tabs_[i].button->setVisible(bar);
        tabs_[i].button->setPosition(QPointF(safe.left() + each * static_cast<double>(i), barTop));
        tabs_[i].button->setSize(QSizeF(each, barHigh()));
    }
    emit laidOut(keyboard);
}

}  // namespace hermes::proof

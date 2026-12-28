// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include "record_screen.hpp"

#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <QInputMethod>

#include <algorithm>

namespace hermes::proof {

using namespace hermes::ui;

namespace {
constexpr double BAR = 60;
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
    TabButton(const QString& name, QQuickItem* parent)
        : Pressable(parent),
          mark_(new RoundedRect(this)),
          label_(new Text(name, type::text(15, QFont::DemiBold), colors::Ink3, this)) {
        mark_->setColor(colors::Ink);
        mark_->setRadius(1.5);
        mark_->setVisible(false);
    }
    void setShown(bool shown) {
        label_->setColor(shown ? colors::Ink : colors::Ink3);
        mark_->setVisible(shown);
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        label_->setPosition(
            QPointF((next.width() - label_->implicitWidth()) / 2, (next.height() - label_->implicitHeight()) / 2));
        mark_->setPosition(QPointF((next.width() - 28) / 2, 0));
        mark_->setSize(QSizeF(28, 3));
    }

private:
    RoundedRect* mark_;
    Text* label_;
};

ProofWindow::ProofWindow(Recorder& recorder) : line_(new RoundedRect(contentItem())) {
    setTitle(QStringLiteral("Hermes proof"));
    setColor(colors::Ground);
    setFlag(Qt::ExpandedClientAreaHint);
    line_->setColor(colors::Line);
    auto* record = new RecordScreen(recorder);
    connect(record, &RecordScreen::openSettings, this, &ProofWindow::openSettings);
    addTab(QStringLiteral("Record"), record);
    connect(this, &QWindow::safeAreaMarginsChanged, this, &ProofWindow::place);
    const QInputMethod* input = QGuiApplication::inputMethod();
    connect(input, &QInputMethod::keyboardRectangleChanged, this, &ProofWindow::place);
    connect(input, &QInputMethod::visibleChanged, this, &ProofWindow::place);
}

void ProofWindow::addTab(const QString& name, QQuickItem* page) {
    const int index = static_cast<int>(tabs_.size());
    page->setParentItem(contentItem());
    auto* button = new TabButton(name, contentItem());
    connect(button, &Pressable::clicked, this, [this, index] { show(index); });
    tabs_.push_back({button, page});
    show(shown_);
    place();
}

void ProofWindow::show(int tab) {
    if (tab != shown_) QGuiApplication::inputMethod()->hide();
    shown_ = tab;
    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
        const Tab& each = tabs_[static_cast<std::size_t>(i)];
        each.button->setShown(i == tab);
        each.page->setVisible(i == tab);
    }
}

void ProofWindow::resizeEvent(QResizeEvent* event) {
    QQuickWindow::resizeEvent(event);
    place();
}

void ProofWindow::place() {
    const QMarginsF safe = safeAreaMargins();
    const double wide = width() - safe.left() - safe.right();
    // While typing the page gets the tabs' room.
    const std::optional<double> keyboard = keyboardTop(*this);
    const double barTop = height() - safe.bottom() - BAR;
    const double pageBottom = keyboard.value_or(barTop);
    line_->setVisible(!keyboard);
    line_->setPosition(QPointF(0, barTop));
    line_->setSize(QSizeF(width(), 1));
    const double each = wide / static_cast<double>(tabs_.size());
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        tabs_[i].page->setPosition(QPointF(safe.left(), safe.top()));
        tabs_[i].page->setSize(QSizeF(wide, pageBottom - safe.top()));
        tabs_[i].button->setVisible(!keyboard);
        tabs_[i].button->setPosition(QPointF(safe.left() + each * static_cast<double>(i), barTop));
        tabs_[i].button->setSize(QSizeF(each, BAR));
    }
    emit laidOut(keyboard);
}

}  // namespace hermes::proof

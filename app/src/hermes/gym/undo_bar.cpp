// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/undo_bar.hpp"

#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QPointer>
#include <QQuickWindow>
#include <QTimer>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr double HIGH = 60;
constexpr double WIDEST = 420;
/// Clear of the tabs, which grow with their words.
double foot() { return 76 + 16 * (type::sized(12) / 12 - 1); }

class UndoBar : public QQuickItem {
public:
    UndoBar(QQuickWindow* window, const QString& what, std::function<void()> undo)
        : QQuickItem(window->contentItem()),
          undo_(std::move(undo)),
          ground_(new RoundedRect(this)),
          text_(new Text(what, type::text(16, QFont::DemiBold), colors::Ink, this)),
          button_(new Button(QStringLiteral("Undo"), Button::Kind::Neutral, this)) {
        setZ(100);
        ground_->setColor(colors::Raised);
        ground_->setBorder(colors::Edge, 1);
        ground_->setRadius(16);
        connect(button_, &Pressable::clicked, this, &UndoBar::take);
        const auto place = [this, window] {
            const QMarginsF safe = window->safeAreaMargins();
            const double wide = std::min(WIDEST, window->width() - 2 * touch::GUTTER);
            const double high = std::max(HIGH, text_->fit(wide - 94 - 30, 2) + 20);
            setSize(QSizeF(wide, high));
            setPosition(QPointF((window->width() - wide) / 2, window->height() - safe.bottom() - foot() - high));
            ground_->setSize(size());
            button_->setSize(QSizeF(88, touch::TARGET));
            button_->setPosition(QPointF(wide - 94, (high - touch::TARGET) / 2));
            text_->setPosition(QPointF(18, (high - text_->implicitHeight()) / 2));
        };
        place();
        connect(window, &QWindow::widthChanged, this, place);
        connect(window, &QWindow::heightChanged, this, place);
        // Whoever has to find it by ear gets longer.
        QTimer::singleShot(QAccessible::isActive() ? 5 * UNDO_MS : UNDO_MS, this, &QObject::deleteLater);
        announce(window, what);
    }
    void take() {
        const auto undo = std::exchange(undo_, {});
        setVisible(false);
        deleteLater();
        if (undo) undo();
    }

private:
    std::function<void()> undo_;
    RoundedRect* ground_;
    Text* text_;
    Button* button_;
};

QPointer<UndoBar>& shown() {
    static QPointer<UndoBar> bar;
    return bar;
}

}  // namespace

void offerUndo(const QQuickItem* from, const QString& what, std::function<void()> undo) {
    delete shown().data();
    if (from->window()) shown() = new UndoBar(from->window(), what, std::move(undo));
}

bool takeUndo() {
    if (!shown()) return false;
    shown()->take();
    shown().clear();
    return true;
}

}  // namespace hermes::gym

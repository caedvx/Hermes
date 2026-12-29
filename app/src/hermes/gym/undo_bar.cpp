// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/undo_bar.hpp"

#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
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
/// Clear of the tabs.
constexpr double FOOT = 76;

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
            setSize(QSizeF(wide, HIGH));
            setPosition(QPointF((window->width() - wide) / 2, window->height() - safe.bottom() - FOOT - HIGH));
            ground_->setSize(size());
            button_->setSize(QSizeF(88, touch::TARGET));
            button_->setPosition(QPointF(wide - 94, (HIGH - touch::TARGET) / 2));
            text_->setPosition(QPointF(18, (HIGH - text_->implicitHeight()) / 2));
            text_->setWidth(wide - 94 - 30);
        };
        place();
        connect(window, &QWindow::widthChanged, this, place);
        connect(window, &QWindow::heightChanged, this, place);
        QTimer::singleShot(UNDO_MS, this, &QObject::deleteLater);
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

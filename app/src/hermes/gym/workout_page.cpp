// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/workout_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCursor>
#include <QDateTime>
#include <QMouseEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double HANDLE = 48;
}  // namespace

/// Two bars to drag a row by. It takes the finger at once, before the page can scroll.
class Handle : public QQuickItem {
public:
    Handle(std::function<void(double)> drag, std::function<void()> drop, QQuickItem* parent)
        : QQuickItem(parent), glyph_(new Glyph(Sign::Grip, 20, colors::Ink3, this)), drag_(std::move(drag)), drop_(std::move(drop)) {
        setAcceptedMouseButtons(Qt::LeftButton);
        setCursor(Qt::SizeVerCursor);
        glyph_->setOpacity(0.75);
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        glyph_->setPosition(QPointF(next.width() - glyph_->width(), (next.height() - glyph_->height()) / 2));
    }
    void mousePressEvent(QMouseEvent* event) override {
        setKeepMouseGrab(true);
        lastY_ = event->scenePosition().y();
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        const double y = event->scenePosition().y();
        drag_(y - std::exchange(lastY_, y));
    }
    void mouseReleaseEvent(QMouseEvent*) override { end(); }
    void mouseUngrabEvent() override { end(); }

private:
    void end() {
        setKeepMouseGrab(false);
        drop_();
    }
    Glyph* glyph_;
    std::function<void(double)> drag_;
    std::function<void()> drop_;
    double lastY_ = 0;
};

WorkoutPage::WorkoutPage(GymStore& store, const QString& day, const GymWorkout& workout, bool premium, QQuickItem* parent)
    : Page(parent), store_(store), workout_(workout) {
    setBack(QStringLiteral("Today"));
    setAction(QStringLiteral("Edit"));
    QQuickItem* in = column();
    title_ = new Text(workout.name, type::text(29, QFont::Bold), colors::Ink, in);
    speakAsHeading(title_);
    int done = 0;
    int planned = 0;
    bool begun = false;
    std::int64_t open = 0;
    const std::vector<GymExercise> exercises = store.exercises(workout.id);
    for (const GymExercise& each : exercises) {
        const GymSets now = store.sets(day, each.id);
        const int finished = static_cast<int>(working(now).size());
        const int count = std::max(each.sets, finished);
        done += finished;
        planned += count;
        if (!open && finished < count) open = each.id;
        const QString sets = count == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(count);
        begun = begun || !now.empty();
        const QString last = setsText(store.lastBefore(day, each.id));
        const QString state = finished >= count ? setsText(now)
                              : finished        ? QStringLiteral("%1 of %2 done").arg(finished).arg(sets)
                              : last.isEmpty()  ? sets
                                                : QStringLiteral("%1, last %2").arg(sets, last);
        auto* row = new Row(each.name, state, QString(), in);
        if (finished >= count) {
            row->setChecked(true);
            speak(row, [row] { return Speech{.name = QStringLiteral("%1, done").arg(wordsOn(row)), .role = QAccessible::Button, .press = [row] { emit row->clicked(); }}; });
        }
        row->setInset(0, HANDLE - 6);
        connect(row, &Pressable::clicked, this, [this, id = each.id] { emit openExercise(id); });
        const std::size_t index = lines_.size();
        auto* handle = new Handle([this, id = each.id](double by) {
            const auto at = std::ranges::find(lines_, id, &Line::exercise) - lines_.begin();
            drag(static_cast<std::size_t>(at), by);
        }, [this] { drop(); }, row);
        speak(handle, [this, id = each.id, name = each.name] {
            const auto at = std::ranges::find(lines_, id, &Line::exercise) - lines_.begin();
            return Speech{.name = QStringLiteral("Place of %1").arg(name),
                          .role = QAccessible::Slider,
                          .value = QStringLiteral("%1 of %2").arg(at + 1).arg(lines_.size()),
                          .step = [this, at](int by) {
                              if (at + by < 0 || at + by >= std::ssize(lines_)) return;
                              drag(static_cast<std::size_t>(at), by * row_);
                              drop();
                          }};
        });
        lines_.push_back({each.id, row, handle, new Tween(0, [row](double y) { row->setY(y); }, this)});
        row->setHairline(index + 1 < exercises.size());
    }
    const QString last = store.lastDay(workout.id);
    const QString since = sessionText(store.startedMs(day), QDateTime::currentMSecsSinceEpoch()).toLower();
    const QString far = QStringLiteral("%1 of %2 sets").arg(done).arg(planned);
    detail_ = new Text(begun               ? (since.isEmpty() ? far : QStringLiteral("%1, %2").arg(far, since))
                       : exercises.empty() ? QStringLiteral("No exercises yet")
                       : last.isEmpty()    ? QStringLiteral("%1 sets").arg(planned)
                                           : QStringLiteral("%1 sets, last done %2").arg(planned).arg(inSentence(dayText(last, day))),
                       type::text(15), colors::Ink2, in);
    add_ = new Row(QStringLiteral("Add exercise"), QString(), QString(), in);
    add_->setSign(Sign::Plus);
    connect(add_, &Pressable::clicked, this, &WorkoutPage::addExercises);
    ask_ = new Row(QStringLiteral("Ask for changes"), QString(), premium ? QString() : QStringLiteral("Premium"), in);
    ask_->setChevron();
    ask_->setHairline(false);
    connect(ask_, &Pressable::clicked, this, &WorkoutPage::ask);

    start_ = new Button(exercises.empty() ? QStringLiteral("Add exercises")
                        : !open           ? QStringLiteral("See how it went")
                        : begun           ? QStringLiteral("Resume")
                                          : QStringLiteral("Start"),
                        Button::Kind::Primary, this);
    if (begun && open) {
        finish_ = new Button(QStringLiteral("Finish"), Button::Kind::Neutral, this);
        connect(finish_, &Pressable::clicked, this, &WorkoutPage::finished);
    }
    setFoot(76);
    connect(start_, &Pressable::clicked, this, [this, open, empty = exercises.empty()] {
        if (empty) return emit addExercises();
        if (open) return emit openExercise(open);
        emit finished();
    });
}

void WorkoutPage::drag(std::size_t index, double pixels) {
    if (held_ < 0) {
        held_ = from_ = static_cast<std::ptrdiff_t>(index);
        lines_[index].row->setZ(1);
        lines_[index].row->setLifted(true);
    }
    Row* row = lines_[static_cast<std::size_t>(held_)].row;
    const double bottom = top_ + row_ * static_cast<double>(lines_.size() - 1);
    const double y = std::clamp(row->y() + pixels, top_ - 12, bottom + 12);
    lines_[static_cast<std::size_t>(held_)].slide->jump(y);
    const auto to = std::clamp<std::ptrdiff_t>(std::lround((y - top_) / row_), 0, std::ssize(lines_) - 1);
    if (to == held_) return;
    const auto at = lines_.begin() + held_;
    const auto target = lines_.begin() + to;
    to > held_ ? std::rotate(at, at + 1, target + 1) : std::rotate(target, at, at + 1);
    held_ = to;
    settle(true);
}

void WorkoutPage::drop() {
    if (held_ < 0) return;
    const Line& line = lines_[static_cast<std::size_t>(held_)];
    line.row->setZ(0);
    line.row->setLifted(false);
    if (held_ != from_) store_.move(workout_.id, line.exercise, static_cast<int>(held_ - from_));
    held_ = from_ = -1;
    settle(true);
}

void WorkoutPage::settle(bool animated) {
    for (std::ptrdiff_t i = 0; i < std::ssize(lines_); ++i) {
        const Line& line = lines_[static_cast<std::size_t>(i)];
        line.row->setHairline(i + 1 < std::ssize(lines_));
        if (i == held_) continue;
        const double y = top_ + row_ * static_cast<double>(i);
        if (!animated) line.slide->jump(y);
        else if (line.slide->target() != y) line.slide->to(y, motion::MOVE);
    }
}

double WorkoutPage::lay(double width) {
    double y = title_->fit(width);
    detail_->setPosition(QPointF(0, y));
    y += detail_->fit(width) + 10;
    top_ = y;
    // All as high as the highest, so they can be told apart by it while one is dragged.
    row_ = 68;
    for (const Line& line : lines_) row_ = std::max(row_, line.row->tall(width, row_));
    for (const Line& line : lines_) {
        line.row->setSize(QSizeF(width, row_));
        line.handle->setPosition(QPointF(width - HANDLE, 0));
        line.handle->setSize(QSizeF(HANDLE, row_));
        y += row_;
    }
    settle(false);
    y += 10;
    for (Row* row : {add_, ask_}) {
        row->setPosition(QPointF(0, y));
        row->setSize(QSizeF(width, row->tall(width, 54)));
        y += row->height();
    }
    return y;
}

void WorkoutPage::placeFoot() {
    double left = touch::GUTTER;
    double wide = columnWidth();
    if (finish_) {
        const double third = (wide - 10) * 0.38;
        finish_->setPosition(QPointF(left, footTop() + 6));
        finish_->setSize(QSizeF(third, 58));
        left += third + 10;
        wide -= third + 10;
    }
    start_->setPosition(QPointF(left, footTop() + 6));
    start_->setSize(QSizeF(wide, 58));
}

}  // namespace hermes::gym

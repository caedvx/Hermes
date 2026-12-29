// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/figure.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QThreadPool>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace hermes::gym {

namespace {

constexpr int TURN_MS = 520;
/// Frames painted at the same time.
constexpr std::size_t PAINTERS = 3;
/// Degrees a finger turns the figure by per pixel.
constexpr double PER_PIXEL = 1.1;
constexpr double TAP = 5;

using Rgb = std::array<float, 3>;

/// The order the frames number the muscle groups in; the first one is skin.
constexpr std::array GROUPS{Muscle::Traps,     Muscle::FrontDelts, Muscle::SideDelts, Muscle::RearDelts, Muscle::Chest,
                            Muscle::Triceps,   Muscle::Biceps,     Muscle::Forearms,  Muscle::Lats,      Muscle::UpperBack,
                            Muscle::LowerBack, Muscle::Abs,        Muscle::Obliques,  Muscle::Glutes,    Muscle::Abductors,
                            Muscle::Adductors, Muscle::Quads,      Muscle::Hamstrings, Muscle::Calves};
constexpr int ABS = 12;

Rgb mix(const Rgb& a, const Rgb& b, double part) {
    Rgb out{};
    for (std::size_t i = 0; i < 3; ++i) out[i] = static_cast<float>(a[i] + (b[i] - a[i]) * part);
    return out;
}

/// The muscle group of every piece number; piece 0 is none.
const std::array<int, 256>& groups() {
    static const std::array<int, 256> all = [] {
        std::array<int, 256> read{};
        QFile file(QStringLiteral(":/figure/pieces.txt"));
        if (!file.open(QIODevice::ReadOnly)) qFatal("the figure is missing");
        std::size_t piece = 1;
        for (const QByteArray& group : file.readAll().simplified().split(' ')) read.at(piece++) = group.toInt();
        return read;
    }();
    return all;
}

QImage load(const QString& name) {
    QImage image(QStringLiteral(":/figure/") + name);
    if (image.isNull()) qFatal("%s is missing", qPrintable(name));
    return image.convertToFormat(QImage::Format_Grayscale8);
}

}  // namespace

double muscleLevel(double sets) { return sets <= 0 ? 0 : std::min(1.0, 0.18 + 0.82 * sets / 10); }

QColor muscleColour(double sets) {
    const double level = muscleLevel(sets);
    const QColor idle(0x4A, 0x51, 0x56);
    const auto of = [&](int from, int to) { return static_cast<int>(std::lround(from + (to - from) * level)); };
    const QColor worked = ui::colors::Accent;
    return {of(idle.red(), worked.red()), of(idle.green(), worked.green()), of(idle.blue(), worked.blue())};
}

double restAngle(double angle, int direction) { return std::round((angle + direction * 40) / 180) * 180 + 0.0; }

QImage paintFigure(int frame, const FigureColours& colours) {
    const int k = ((frame % FIGURE_FRAMES) + FIGURE_FRAMES) % FIGURE_FRAMES;
    const auto number = QStringLiteral("%1").arg(k, 2, 10, QLatin1Char('0'));
    const QImage light = load(QStringLiteral("light%1.jpg").arg(number));
    const QImage parts = load(QStringLiteral("parts%1.png").arg(number));
    const bool flat = colours.look == FigureLook::Flat;
    const Rgb idle = flat ? Rgb{104, 114, 120} : Rgb{112, 122, 129};
    const Rgb worked{static_cast<float>(ui::colors::Accent.red()), static_cast<float>(ui::colors::Accent.green()),
                     static_cast<float>(ui::colors::Accent.blue())};

    const Rgb target{static_cast<float>(ui::colors::Target.red()), static_cast<float>(ui::colors::Target.green()),
                     static_cast<float>(ui::colors::Target.blue())};

    std::array<Rgb, GROUPS.size() + 1> group{flat ? Rgb{72, 80, 85} : Rgb{84, 92, 98}};
    for (std::size_t i = 0; i < GROUPS.size(); ++i) {
        const auto found = colours.sets.find(GROUPS[i]);
        const double level = muscleLevel(found == colours.sets.end() ? 0 : found->second);
        group[i + 1] = colours.targets.contains(GROUPS[i]) ? target : mix(idle, worked, level);
    }
    std::array<Rgb, 256> piece{};
    for (std::size_t i = 0; i < piece.size(); ++i) piece[i] = group[static_cast<std::size_t>(groups()[i])];

    QImage out(FIGURE_WIDE, FIGURE_HIGH, QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    const auto lightAt = [&](int x, int y) {
        return static_cast<float>(light.constScanLine(std::clamp(y, 0, FIGURE_HIGH - 1))[std::clamp(x, 0, FIGURE_WIDE - 1)]) / 255;
    };
    // Where two pieces meet, for the flat look's lines.
    const auto meets = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= FIGURE_WIDE - 1 || y >= FIGURE_HIGH - 1) return false;
        const uchar here = parts.constScanLine(2 * y)[2 * x];
        const uchar right = parts.constScanLine(2 * y)[std::min(2 * x + 3, 2 * FIGURE_WIDE - 1)];
        const uchar below = parts.constScanLine(std::min(2 * y + 3, 2 * FIGURE_HIGH - 1))[2 * x];
        return here && ((right && right != here) || (below && below != here));
    };
    for (int y = 0; y < FIGURE_HIGH; ++y) {
        const uchar* shine = light.constScanLine(y);
        const uchar* cover = parts.constScanLine(2 * FIGURE_HIGH + y);
        const uchar* upper = parts.constScanLine(2 * y);
        const uchar* lower = parts.constScanLine(2 * y + 1);
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < FIGURE_WIDE; ++x) {
            const int alpha = cover[x];
            if (alpha == 0) continue;
            // The mean colour of the four samples under the pixel keeps the muscles' edges smooth.
            Rgb colour{};
            float count = 0;
            for (const uchar sample : {upper[2 * x], upper[2 * x + 1], lower[2 * x], lower[2 * x + 1]}) {
                if (!sample) continue;
                for (std::size_t i = 0; i < 3; ++i) colour[i] += piece[sample][i];
                ++count;
            }
            if (count == 0) colour = group[0], count = 1;
            const float l = static_cast<float>(shine[x]) / 255;
            float times = 0.12F + 1.75F * l;
            float plus = std::max(0.0F, l - 0.56F) * 150;
            if (flat) {
                times = 0.80F + 0.24F * std::clamp((l - 0.17F) / 0.05F, 0.0F, 1.0F);
                plus = 0;
                if (groups()[upper[2 * x]] == ABS) {
                    const float crease = (lightAt(x - 6, y) + lightAt(x + 6, y) + lightAt(x, y - 6) + lightAt(x, y + 6)) / 4 - l;
                    if (crease > 0.018F) times *= 1 - std::min(0.8F, (crease - 0.018F) * 16);
                }
                const float edge = (meets(x, y) ? 0.55F : 0) + 0.13F * static_cast<float>(meets(x - 1, y) + meets(x + 1, y) +
                                                                                       meets(x, y - 1) + meets(x, y + 1));
                times *= 1 - std::min(1.0F, edge);
                plus = 13 * std::min(1.0F, edge);
            }
            std::array<int, 3> value{};
            for (std::size_t i = 0; i < 3; ++i)
                value[i] = std::clamp(static_cast<int>(colour[i] / count * times + plus), 0, 255) * alpha / 255;
            line[x] = qRgba(value[0], value[1], value[2], alpha);
        }
    }
    return out;
}

QImage figureThumb(const FigureColours& colours, int side) {
    int behind = 0;
    int legs = 0;
    for (const auto& [muscle, sets] : colours.sets) {
        behind += seenFromBehind(muscle) ? 1 : -1;
        const bool leg = muscle == Muscle::Quads || muscle == Muscle::Hamstrings || muscle == Muscle::Calves ||
                         muscle == Muscle::Glutes || muscle == Muscle::Adductors || muscle == Muscle::Abductors;
        legs += leg ? 1 : -1;
    }
    constexpr int WIDE = 300;
    const QImage part = paintFigure(behind > 0 ? FIGURE_FRAMES / 2 : 0, colours).copy(12, legs > 0 ? 374 : 94, WIDE, WIDE);
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath frame;
    frame.addRoundedRect(QRectF(0, 0, side, side), side * 12 / 52.0, side * 12 / 52.0);
    painter.fillPath(frame, QColor(0x1F, 0x23, 0x26));
    painter.setClipPath(frame);
    painter.drawImage(QRectF(0, 0, side, side), part.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    return out;
}

Figure::Figure(QQuickItem* parent) : Picture(parent), turn_(new ui::Tween(0, [this](double angle) { setAngle(angle); }, this)) {
    setAcceptedMouseButtons(Qt::LeftButton);
}

void Figure::setTurnable(bool turnable) {
    setAcceptedMouseButtons(turnable ? Qt::LeftButton : Qt::NoButton);
    if (!turnable) forget();
}

void Figure::setColours(const FigureColours& colours) {
    if (edition_ && colours == colours_) return;
    colours_ = colours;
    ++edition_;
    busy_.clear();
    frames_.assign(FIGURE_FRAMES, {});
    shown_ = -1;
    paintNext();
}

int Figure::painted() const {
    return static_cast<int>(std::ranges::count_if(frames_, [](const QImage& each) { return !each.isNull(); }));
}

bool Figure::back() const { return std::lround(std::abs(rest_) / 180) % 2 == 1; }

void Figure::showBack(bool back, bool animated) {
    if (back != this->back()) turnTo(rest_ + 180, animated);
}

void Figure::turnTo(double angle, bool animated) {
    rest_ = angle;
    if (!animated || !window()) return turn_->jump(angle);
    turn_->jump(angle_);
    if (angle_ != angle) emit turning();
    turn_->to(angle, TURN_MS);
}

void Figure::setAngle(double angle) {
    angle_ = angle;
    const int step = static_cast<int>(std::lround(angle / (360.0 / FIGURE_FRAMES)));
    frame_ = ((step % FIGURE_FRAMES) + FIGURE_FRAMES) % FIGURE_FRAMES;
    show();
    paintNext();
    if (!held_ && angle == rest_) emit rested();
}

void Figure::show() {
    for (int away = 0; away <= FIGURE_FRAMES / 2; ++away)
        for (const int step : {frame_ + away, frame_ - away + FIGURE_FRAMES}) {
            const int frame = step % FIGURE_FRAMES;
            const QImage& image = frames_[static_cast<std::size_t>(frame)];
            if (image.isNull()) continue;
            if (std::exchange(shown_, frame) != frame) setImage(image);
            return;
        }
}

void Figure::forget() {
    for (int i = 0; i < FIGURE_FRAMES; ++i)
        if (i != frame_) frames_[static_cast<std::size_t>(i)] = {};
}

int Figure::wanted() const {
    const bool turnable = acceptedMouseButtons() != Qt::NoButton;
    // The side in view first, then its neighbours both ways round.
    for (int away = 0; away <= (turnable ? FIGURE_FRAMES / 2 : 0); ++away)
        for (const int step : {frame_ + away, frame_ - away + FIGURE_FRAMES}) {
            const int frame = step % FIGURE_FRAMES;
            if (frames_[static_cast<std::size_t>(frame)].isNull() && !std::ranges::contains(busy_, frame)) return frame;
        }
    return -1;
}

void Figure::paintNext() {
    if (!edition_ || !window() || !isVisible()) return;
    while (busy_.size() < PAINTERS) {
        const int frame = wanted();
        if (frame < 0) return;
        busy_.push_back(frame);
        QThreadPool::globalInstance()->start([self = QPointer(this), frame, edition = edition_, colours = colours_] {
            QImage image = paintFigure(frame, colours);
            QMetaObject::invokeMethod(qApp, [self, frame, edition, image = std::move(image)] {
                if (!self || self->edition_ != edition) return;
                std::erase(self->busy_, frame);
                self->frames_[static_cast<std::size_t>(frame)] = image;
                if (!self->isVisible()) self->forget();
                self->show();
                self->paintNext();
            }, Qt::QueuedConnection);
        });
    }
}

void Figure::itemChange(ItemChange change, const ItemChangeData& data) {
    Picture::itemChange(change, data);
    if (change == ItemVisibleHasChanged && !data.boolValue) forget();
    if ((change == ItemSceneChange && data.window) || (change == ItemVisibleHasChanged && data.boolValue))
        QMetaObject::invokeMethod(this, &Figure::paintNext, Qt::QueuedConnection);
}

void Figure::mousePressEvent(QMouseEvent* event) {
    held_ = true;
    dragging_ = false;
    direction_ = 0;
    pressX_ = lastX_ = event->scenePosition().x();
    turn_->jump(angle_);
    pressAngle_ = angle_;
    event->accept();
}

void Figure::mouseMoveEvent(QMouseEvent* event) {
    if (!held_) return;
    const double x = event->scenePosition().x();
    if (!dragging_ && std::abs(x - pressX_) < TAP) return;
    if (!std::exchange(dragging_, true)) {
        setKeepMouseGrab(true);
        emit turning();
    }
    if (x != lastX_) direction_ = x > lastX_ ? 1 : -1;
    lastX_ = x;
    turn_->jump(pressAngle_ + (x - pressX_) * PER_PIXEL);
}

void Figure::mouseReleaseEvent(QMouseEvent*) {
    if (!std::exchange(held_, false)) return;
    setKeepMouseGrab(false);
    turnTo(dragging_ ? restAngle(angle_, direction_) : rest_ + 180, true);
}

void Figure::mouseUngrabEvent() {
    if (!std::exchange(held_, false)) return;
    setKeepMouseGrab(false);
    turnTo(restAngle(angle_, 0), true);
}

}  // namespace hermes::gym

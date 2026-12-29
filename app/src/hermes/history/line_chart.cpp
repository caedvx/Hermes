// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/line_chart.hpp"

#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QGuiApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {

/// Room for the dots at the edges.
constexpr double EDGE = 6;

QString dateText(const QDate& day, bool year) {
    return QLocale(QLocale::English).toString(day, year ? QStringLiteral("d MMM yyyy") : QStringLiteral("d MMM"));
}

}  // namespace

LineChart::LineChart(std::vector<Point> points, const std::function<QString(double)>& name, QQuickItem* parent)
    : QQuickItem(parent),
      points_(std::move(points)),
      most_(std::ranges::max(points_, {}, &Point::value).value),
      least_(std::ranges::min(points_, {}, &Point::value).value),
      picture_(new Picture(this)),
      high_(new Text(name(most_), type::text(14, QFont::DemiBold), colors::Ink, this)),
      low_(new Text(most_ > least_ ? name(least_) : QString(), type::text(14), colors::Ink3, this)) {
    const bool years = points_.front().day.year() != points_.back().day.year();
    first_ = new Text(dateText(points_.front().day, years), type::text(13), colors::Ink3, this);
    last_ = new Text(dateText(points_.back().day, years), type::text(13), colors::Ink3, this);
    const QString words = QStringLiteral("From %1 on %2 to %3 on %4, %5 at most")
                              .arg(name(points_.front().value), first_->text(), name(points_.back().value), last_->text(), high_->text());
    speak(this, [words] { return Speech{.name = words, .role = QAccessible::Graphic}; });
}

void LineChart::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    const double names = std::max(high_->implicitWidth(), low_->implicitWidth()) + 12;
    const double foot = first_->implicitHeight() + 6;
    const QRectF plot(0, 0, std::max(1.0, next.width() - names), std::max(1.0, next.height() - foot));
    const double top = most_ > least_ ? EDGE : plot.height() / 2;
    high_->setPosition(QPointF(next.width() - high_->implicitWidth(), std::max(0.0, top - high_->implicitHeight() / 2)));
    low_->setPosition(QPointF(next.width() - low_->implicitWidth(), plot.height() - EDGE - low_->implicitHeight() / 2));
    first_->setPosition(QPointF(0, plot.height() + 6));
    last_->setPosition(QPointF(plot.width() - last_->implicitWidth(), plot.height() + 6));
    if (plot.size() == picture_->size()) return;
    picture_->setSize(plot.size());
    paint(plot);
}

void LineChart::paint(const QRectF& plot) {
    const double ratio = qGuiApp->devicePixelRatio();
    QImage image((plot.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.scale(ratio, ratio);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF in = plot.adjusted(EDGE, EDGE, -EDGE, -EDGE);
    const double days = std::max<double>(1, static_cast<double>(points_.front().day.daysTo(points_.back().day)));
    const auto at = [&](const Point& point) {
        const double up = most_ > least_ ? (point.value - least_) / (most_ - least_) : 0.5;
        return QPointF(in.left() + in.width() * static_cast<double>(points_.front().day.daysTo(point.day)) / days,
                       in.bottom() - in.height() * up);
    };
    painter.setPen(QPen(colors::Line, 1));
    painter.drawLine(QPointF(0, in.top()), QPointF(plot.right(), in.top()));
    painter.drawLine(QPointF(0, in.bottom()), QPointF(plot.right(), in.bottom()));
    QPainterPath line(at(points_.front()));
    for (const Point& point : points_) line.lineTo(at(point));
    painter.setPen(QPen(colors::Ink2, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(line);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colors::Ink2);
    if (points_.size() <= 24)
        for (const Point& point : points_) painter.drawEllipse(at(point), 2.5, 2.5);
    // The first time it was reached.
    painter.setBrush(colors::AccentMark);
    painter.drawEllipse(at(*std::ranges::max_element(points_, {}, &Point::value)), 4.5, 4.5);
    painter.end();
    picture_->setImage(image);
}

}  // namespace hermes::gym

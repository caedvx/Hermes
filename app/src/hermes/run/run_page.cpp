// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/run_page.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/map/map_item.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/hold_button.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QGuiApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QStyleHints>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace hermes::run {

using namespace ui;

namespace {

constexpr double HEADER = 52;
constexpr double BAR = 34;

QDateTime startOf(const Recording& run) { return QDateTime::fromMSecsSinceEpoch(run.startMs); }

}  // namespace

RunPage::RunPage(FixStore& store, const Recording& run, const QString& from, QQuickItem* parent)
    : Page(parent), map_(new map::MapItem(this)), shade_(new RoundedRect(this)) {
    const Course course = hermes::course(store.fixes(run.id), store.pauses(run.id));
    const TrackReport& total = course.total;
    map_->setZ(-2);
    map_->setStyle(map::styleFor(QGuiApplication::styleHints()->colorScheme()));
    map_->setLines(course.lines);
    map_->fit(QMarginsF(36, HEADER + 12, 36, 40));
    shade_->setZ(-1);
    shade_->setGradient(QColor(0x0C, 0x0D, 0x0E, 0xD0), QColor(0x0C, 0x0D, 0x0E, 0));
    credit_ = new Text(QStringLiteral("© OpenStreetMap"), type::text(12), colors::Ink2, this);
    setBack(from);

    QQuickItem* in = column();
    const QString today = gymDay(QDateTime::currentDateTime());
    title_ = new Text(QStringLiteral("Run"), type::text(29, QFont::Bold), colors::Ink, in);
    when_ = new Text(QStringLiteral("%1, %2").arg(gym::dayText(gymDay(startOf(run)), today), startOf(run).toString(QStringLiteral("HH:mm"))),
                     type::text(15), colors::Ink2, in);
    const auto fact = [&](const QString& value, const char* name) {
        facts_.push_back({new Text(value, type::text(27, QFont::Bold), colors::Ink, in),
                          new Text(QLatin1StringView(name), type::text(14), colors::Ink3, in)});
    };
    fact(kmText(total.meters), "Kilometres");
    fact(timeText(total.movingMs), "Time");
    fact(paceText(total.meters, total.movingMs), "Per km");

    const std::vector<std::int64_t> km = splits(course);
    if (!km.empty()) {
        heading_ = new Text(QStringLiteral("Every kilometre"), type::text(17, QFont::DemiBold), colors::Ink, in);
        hint_ = new Text(QStringLiteral("Fastest in red"), type::text(14), colors::Ink3, in);
        // Bars are as long as the kilometre was fast.
        const auto fastest = static_cast<double>(std::ranges::min(km));
        const auto add = [&](const QString& name, std::int64_t pace, double part, bool best) {
            auto* bar = new RoundedRect(in);
            bar->setRadius(5);
            bar->setColor(best ? colors::Accent : QColor(0x3A, 0x41, 0x45));
            splits_.push_back({new Text(name, type::text(14), colors::Ink3, in), bar,
                               new Text(timeText(pace), type::text(15, QFont::DemiBold), best ? colors::Ink : colors::Ink2, in), part});
        };
        // One kilometre alone is nobody's fastest.
        const auto top = km.size() > 1 ? std::ranges::min_element(km) - km.begin() : -1;
        for (std::size_t i = 0; i < km.size(); ++i) {
            add(QString::number(i + 1), km[i], fastest / static_cast<double>(km[i]), std::cmp_equal(i, top));
        }
        const double rest = total.meters - 1000 * static_cast<double>(km.size());
        if (rest >= 100) {
            const std::int64_t left = total.movingMs - *timeAt(course, 1000 * static_cast<double>(km.size()));
            const double pace = std::max(1.0, static_cast<double>(left) / rest * 1000);
            add(kmText(rest), std::llround(pace), std::min(1.0, fastest / pace) * rest / 1000, false);
        }
    }
    signal_ = new Text(QStringLiteral("GPS: %1 points, longest silence %2 s")
                           .arg(QLocale(QLocale::English).toString(static_cast<qulonglong>(total.fixes)))
                           .arg(static_cast<double>(total.longestGapMs) / 1000, 0, 'f', total.longestGapMs < 10'000 ? 1 : 0),
                       type::text(14), colors::Ink3, in);
    remove_ = new HoldButton(QStringLiteral("Hold to delete this run"), in);
    remove_->setPlain();
    connect(remove_, &HoldButton::done, this, [this, &store, id = run.id] {
        store.remove(id);
        emit back();
    });
}

void RunPage::geometryChange(const QRectF& next, const QRectF& previous) {
    const double high = std::round(std::min(340.0, next.height() * 0.42));
    map_->setSize(QSizeF(next.width(), high));
    shade_->setSize(QSizeF(next.width(), HEADER + 24));
    credit_->setPosition(QPointF(next.width() - credit_->implicitWidth() - 12, high - credit_->implicitHeight() - 8));
    setPinned(high - HEADER);
    Page::geometryChange(next, previous);
}

double RunPage::lay(double width) {
    double y = 14;
    title_->setPosition(QPointF(0, y));
    when_->setPosition(QPointF(width - when_->implicitWidth(), y + title_->implicitHeight() - when_->implicitHeight() - 5));
    y += title_->implicitHeight() + 14;
    const double each = width / static_cast<double>(facts_.size());
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        facts_[i].value->setPosition(QPointF(each * static_cast<double>(i), y));
        facts_[i].name->setPosition(QPointF(each * static_cast<double>(i), y + facts_[i].value->implicitHeight() - 1));
    }
    y += facts_[0].value->implicitHeight() + facts_[0].name->implicitHeight() + 26;
    if (heading_) {
        heading_->setPosition(QPointF(0, y));
        hint_->setPosition(QPointF(width - hint_->implicitWidth(), y + 3));
        y += heading_->implicitHeight() + 8;
        constexpr double NAME = 42;
        constexpr double TIME = 58;
        for (const Split& split : splits_) {
            split.name->setPosition(QPointF(0, y + (BAR - split.name->implicitHeight()) / 2));
            split.bar->setPosition(QPointF(NAME, y + (BAR - 16) / 2));
            split.bar->setSize(QSizeF(std::max(10.0, (width - NAME - TIME) * split.part), 16));
            split.time->setPosition(QPointF(width - split.time->implicitWidth(), y + (BAR - split.time->implicitHeight()) / 2));
            y += BAR;
        }
        y += 18;
    }
    signal_->setPosition(QPointF(0, y));
    signal_->setWidth(width);
    y += signal_->implicitHeight() + 14;
    remove_->setPosition(QPointF(0, y));
    remove_->setSize(QSizeF(width, touch::TARGET));
    return y + touch::TARGET;
}

QImage routeThumb(const Course& course, int side) {
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath frame;
    frame.addRoundedRect(QRectF(0, 0, side, side), side * 12 / 52.0, side * 12 / 52.0);
    painter.fillPath(frame, QColor(0x1F, 0x23, 0x26));

    // One degree east is shorter than one north away from the equator.
    const double squeeze = course.lines.empty() ? 1 : std::cos(course.lines.front().front().lat * std::numbers::pi / 180);
    QPainterPath route;
    for (const std::vector<Fix>& line : course.lines) {
        if (line.size() < 2) continue;
        route.moveTo(line.front().lon * squeeze, -line.front().lat);
        for (const Fix& fix : line) route.lineTo(fix.lon * squeeze, -fix.lat);
    }
    const QRectF box = route.boundingRect();
    const double most = std::max(box.width(), box.height());
    if (most <= 0) return out;
    const double scale = side * 0.62 / most;
    QTransform fit;
    fit.translate(side / 2.0, side / 2.0);
    fit.scale(scale, scale);
    fit.translate(-box.center().x(), -box.center().y());
    painter.setPen(QPen(colors::AccentMark, side / 17.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(fit.map(route));
    return out;
}

std::vector<gym::HistoryEntry> historyEntries(FixStore& store) {
    struct Seen {
        TrackReport total;
        QImage thumb;
    };
    // A finished run never changes, so each is worked out once.
    static std::map<std::pair<std::int64_t, std::int64_t>, Seen> seen;
    std::vector<gym::HistoryEntry> all;
    for (const Recording& run : store.finished()) {
        const auto [at, fresh] = seen.try_emplace({run.id, run.startMs});
        if (fresh) {
            const Course course = hermes::course(store.fixes(run.id), store.pauses(run.id));
            at->second = {course.total, routeThumb(course, 52 * 3)};
        }
        const TrackReport& total = at->second.total;
        all.push_back({.day = gymDay(startOf(run)),
                       .sport = run.sport,
                       .meters = total.meters,
                       .activeMs = total.movingMs,
                       .detail = QStringLiteral("Run"),
                       .right = QStringLiteral("%1 km").arg(kmText(total.meters)),
                       .rightDetail = timeText(total.movingMs),
                       .picture = at->second.thumb,
                       .open = [&store, run](QQuickItem* parent) -> gym::Page* {
                           return new RunPage(store, run, QStringLiteral("History"), parent);
                       }});
    }
    return all;
}

}  // namespace hermes::run

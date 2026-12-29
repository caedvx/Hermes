// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/run_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/share_row.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/map/map_item.hpp"
#include "hermes/run/chart.hpp"
#include "hermes/run/edit_page.hpp"
#include "hermes/run/events.hpp"
#include "hermes/run/format.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLocale>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <utility>

namespace hermes::run {

using namespace ui;

namespace {

constexpr double HEADER = 52;
constexpr double BAR = 34;
constexpr double LINE = 44;
constexpr double GAP = 26;
/// More would show the noise of the GPS and not the runner.
constexpr std::size_t MOST_SAMPLES = 72;
/// How long building the list may read runs nobody has looked at yet.
constexpr int LIST_MS = 30;

QDateTime startOf(const Recording& run) { return QDateTime::fromMSecsSinceEpoch(run.startMs); }

RunPage::ShareRowMaker& shareRowMaker() {
    static RunPage::ShareRowMaker maker;
    return maker;
}

Text* headingText(const QString& words, QQuickItem* in) {
    auto* made = new Text(words, type::text(17, QFont::DemiBold), colors::Ink, in);
    speakAsHeading(made);
    return made;
}

}  // namespace

void RunPage::setShareRowMaker(ShareRowMaker maker) { shareRowMaker() = std::move(maker); }

RunPage::RunPage(FixStore& store, const Recording& run, const QString& from, QQuickItem* parent)
    : Page(parent), store_(store), run_(run), ground_(new RoundedRect(this)), map_(new map::MapItem(this)), shade_(new RoundedRect(this)) {
    ground_->setZ(-3);
    ground_->setColor(colors::Ground);
    map_->setZ(-2);
    map_->setStyle(colors::light() ? map::MapStyle::Day : map::MapStyle::Night);
    map_->fit(QMarginsF(36, HEADER + 12, 36, 40));
    shade_->setZ(-1);
    const auto shade = [](double alpha) {
        QColor color = colors::Ground;
        color.setAlphaF(static_cast<float>(alpha));
        return color;
    };
    shade_->setGradient(shade(0.82), shade(0));
    credit_ = new Text(QStringLiteral("© OpenStreetMap"), type::text(12), colors::Ink2, this);
    setBack(from);
    setAction(QStringLiteral("Edit"));
    connect(this, &Page::action, this, &RunPage::openEdit);
    connect(this, &RunPage::changed, &events(), &Events::changed);
    connect(this, &RunPage::sendGpx, &events(), &Events::sendGpx);
    build();
    whenKnown(store_, this, [this] { markBests(); });
}

void RunPage::build() {
    clear();
    facts_.clear();
    splits_.clear();
    bests_.clear();
    chart_ = nullptr;
    note_ = nullptr;
    heading_ = hint_ = bestsName_ = chartName_ = chartWords_ = nullptr;
    share_ = nullptr;

    Course course = courseOf(store_, run_);
    const TrackReport& total = course.total;
    lines_ = std::move(course.lines);
    along_.clear();
    double far = 0;
    for (const std::vector<Fix>& line : lines_)
        for (std::size_t i = 0; i < line.size(); ++i) along_.push_back(far += i ? metersBetween(line[i - 1], line[i]) : 0);
    meters_ = total.meters;
    map_->setLines(lines_);

    QQuickItem* in = column();
    const QString today = gymDay(QDateTime::currentDateTime());
    title_ = new gym::Paragraph(breakable(titleOf(run_), 14), type::text(29, QFont::Bold), colors::Ink, in);
    when_ = new Text(QStringLiteral("%1, %2").arg(gym::dayText(gymDay(startOf(run_)), today), startOf(run_).toString(QStringLiteral("HH:mm"))),
                     type::text(15), colors::Ink2, in);
    speakAsHeading(title_);
    const auto fact = [&](const QString& value, const QString& name) {
        facts_.push_back({new Text(value, type::text(27, QFont::Bold), colors::Ink, in), new Text(name, type::text(14), colors::Ink3, in)});
        speakTogether({facts_.back().value, facts_.back().name});
    };
    fact(kmText(total.meters), QStringLiteral("Kilometres"));
    fact(timeText(total.movingMs), QStringLiteral("Time"));
    fact(rateText(run_.sport, total.meters, total.movingMs), rateName(run_.sport));
    if (total.climbMeters >= 0.5) fact(heightText(total.climbMeters), QStringLiteral("Climb"));
    if (!run_.note.trimmed().isEmpty())
        note_ = new gym::Paragraph(breakable(run_.note.trimmed(), 28), type::text(16), colors::Ink2, in);

    addChart(course);
    addSplits(course);
    addBests(course);
    signal_ = new Text(QStringLiteral("GPS: %1 points, longest silence %2 s")
                           .arg(QLocale(QLocale::English).toString(static_cast<qulonglong>(total.fixes)))
                           .arg(static_cast<double>(total.longestGapMs) / 1000, 0, 'f', total.longestGapMs < 10'000 ? 1 : 0),
                       type::text(14), colors::Ink3, in);
    if (const ShareRowMaker& maker = shareRowMaker()) share_ = maker(run_, in);
    gpx_ = new gym::Row(QStringLiteral("Send as GPX"), QString(), QString(), in);
    gpx_->setSign(gym::Sign::Share);
    gpx_->setHairline(false);
    connect(gpx_, &Pressable::clicked, this, [this] { emit sendGpx(run_.id); });
    remove_ = new Button(QStringLiteral("Delete %1").arg(sportWord(run_.sport)), Button::Kind::Plain, in);
    connect(remove_, &Pressable::clicked, this, &RunPage::remove);
    markBests();
}

void RunPage::addChart(const Course& course) {
    std::vector<Sample> rate = paceSamples(course, MOST_SAMPLES);
    if (rate.size() < 3) return;
    std::vector<Sample> ground = altitudeSamples(course, MOST_SAMPLES);
    const bool speed = run_.sport == Sport::Ride;
    const QString rest = ground.size() < 2 ? QString() : QStringLiteral("Altitude in grey");
    chartName_ = headingText(speed ? QStringLiteral("Speed") : QStringLiteral("Pace"), column());
    chartWords_ = new Text(rest, type::text(14), colors::Ink3, column());
    chart_ = new Chart(std::move(rate), std::move(ground), meters_, speed, column());
    const auto say = [this](const QString& words, const QColor& color) {
        chartWords_->setText(words);
        chartWords_->setColor(color);
        chartWords_->setX(columnWidth() - chartWords_->implicitWidth());
    };
    connect(chart_, &Chart::reading, this, [this, say](double meters, const QString& words) {
        say(words, colors::Ink);
        showPlace(meters);
    });
    connect(chart_, &Chart::left, this, [this, say, rest] {
        say(rest, colors::Ink3);
        map_->setHere(std::nullopt);
    });
}

void RunPage::showPlace(double meters) {
    if (along_.empty() || meters_ <= 0) return;
    // Measured along the drawn line, which may differ a little from the total.
    const auto after = std::ranges::lower_bound(along_, meters / meters_ * along_.back());
    auto left = static_cast<std::size_t>(std::min(after, along_.end() - 1) - along_.begin());
    for (const std::vector<Fix>& line : lines_) {
        if (left < line.size()) return map_->setHere(line[left]);
        left -= line.size();
    }
}

void RunPage::addSplits(const Course& course) {
    const std::vector<std::int64_t> km = splits(course);
    if (km.empty()) return;
    QQuickItem* in = column();
    heading_ = headingText(QStringLiteral("Every kilometre"), in);
    hint_ = new Text(QStringLiteral("Fastest in red"), type::text(14), colors::Ink3, in);
    // Bars are as long as the kilometre was fast.
    const auto fastest = static_cast<double>(std::ranges::min(km));
    const auto add = [&](const QString& name, std::int64_t pace, double part, bool best) {
        auto* bar = new RoundedRect(in);
        bar->setRadius(5);
        bar->setColor(best ? colors::Accent : colors::Bar);
        splits_.push_back({new Text(name, type::text(14), colors::Ink3, in), bar,
                           new Text(rateText(run_.sport, 1000, pace), type::text(15, QFont::DemiBold), best ? colors::Ink : colors::Ink2, in), part});
        const Split& made = splits_.back();
        speakAs(made.name, QStringLiteral("%1, %2%3").arg(name.contains(QLatin1Char('.')) ? QStringLiteral("Last %1 km").arg(name) : QStringLiteral("Kilometre %1").arg(name),
                                                          made.time->text(), best ? QStringLiteral(", fastest") : QString()));
        hush(made.time);
    };
    // One kilometre alone is nobody's fastest.
    const auto top = km.size() > 1 ? std::ranges::min_element(km) - km.begin() : -1;
    hint_->setVisible(top >= 0);
    for (std::size_t i = 0; i < km.size(); ++i)
        add(QString::number(i + 1), km[i], fastest / std::max(1.0, static_cast<double>(km[i])), std::cmp_equal(i, top));
    const double rest = course.total.meters - 1000 * static_cast<double>(km.size());
    if (rest < 100) return;
    const std::int64_t left = course.total.movingMs - *timeAt(course, 1000 * static_cast<double>(km.size()));
    const double pace = std::max(1.0, static_cast<double>(left) / rest * 1000);
    add(kmText(rest), std::llround(pace), std::min(1.0, fastest / pace) * rest / 1000, false);
}

void RunPage::addBests(const Course& course) {
    const auto bests = bestsOf(run_, course);
    for (std::size_t i = 0; i < bests.size(); ++i) {
        if (!bests[i]) continue;
        QQuickItem* in = column();
        if (!bestsName_) bestsName_ = headingText(QStringLiteral("Best efforts"), in);
        const Effort& each = efforts()[i];
        // Nobody rides a marathon.
        const QString name = run_.sport == Sport::Run || each.meters <= 10'000 ? QString::fromLatin1(each.name)
                                                                              : QStringLiteral("%1 km").arg(each.meters / 1000, 0, 'f', 1);
        auto* line = new RoundedRect(in);
        line->setColor(colors::Line);
        bests_.push_back({new Text(name, type::text(15), colors::Ink2, in), new Text({}, type::text(14), colors::Ink3, in),
                          new Text(timeText(*bests[i]), type::text(15, QFont::DemiBold), colors::Ink, in), line, i});
        speakTogether({bests_.back().name, bests_.back().time, bests_.back().mark}, QStringLiteral(", "));
    }
}

/// Says which efforts are the best of all, once every other run is known.
void RunPage::markBests() {
    if (bests_.empty()) return;
    const std::vector<bool> mine = held(store_, run_);
    for (const Best& each : bests_) each.mark->setText(mine[each.effort] ? QStringLiteral("Your best") : QString());
    relay();
}

void RunPage::remove() {
    store_.remove(run_.id);
    gym::offerUndo(this, QStringLiteral("%1 deleted").arg(sportName(run_.sport)), [&store = store_, id = run_.id] {
        store.restore(id);
        emit events().changed();
    });
    emit changed();
    emit back();
}

void RunPage::openEdit() {
    if (edit_) return;
    for (QQuickItem* child : childItems())
        if (child != ground_ && child->isVisible()) hidden_.push_back(child);
    for (QQuickItem* child : hidden_) child->setVisible(false);
    edit_ = new RunEditPage(store_, run_, this);
    edit_->setSize(size());
    connect(edit_, &Page::back, this, &RunPage::closeEdit);
    if (window()) window()->installEventFilter(this);
}

void RunPage::closeEdit() {
    if (!edit_) return;
    if (window()) window()->removeEventFilter(this);
    std::exchange(edit_, nullptr)->deleteLater();
    for (QQuickItem* child : std::exchange(hidden_, {})) child->setVisible(true);
    const Recording now = store_.recording(run_.id).value_or(run_);
    if (now == run_) return;
    run_ = now;
    build();
    relay();
    whenKnown(store_, this, [this] { markBests(); });
    emit changed();
}

bool RunPage::eventFilter(QObject*, QEvent* event) {
    if (!edit_ || !isVisible() || (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)) return false;
    const int key = static_cast<QKeyEvent*>(event)->key();
    if (key != Qt::Key_Back && key != Qt::Key_Escape) return false;
    if (event->type() == QEvent::KeyRelease) closeEdit();
    event->accept();
    return true;
}

void RunPage::geometryChange(const QRectF& next, const QRectF& previous) {
    const double high = std::round(std::min(340.0, next.height() * 0.42));
    ground_->setSize(next.size());
    map_->setSize(QSizeF(next.width(), high));
    shade_->setSize(QSizeF(next.width(), HEADER + 24));
    credit_->setPosition(QPointF(next.width() - credit_->implicitWidth() - 12, high - credit_->implicitHeight() - 8));
    if (edit_) edit_->setSize(next.size());
    setPinned(high - HEADER);
    Page::geometryChange(next, previous);
}

double RunPage::layFacts(double y, double width) {
    double sum = 0;
    for (const Fact& each : facts_) sum += std::max(each.value->implicitWidth(), each.name->implicitWidth());
    const double tall = facts_[0].value->implicitHeight() + facts_[0].name->implicitHeight();
    const auto count = static_cast<double>(facts_.size());
    const double air = (width - sum) / (count - 1);
    // Four long ones stand two by two.
    const bool folded = air < 14;
    double x = 0;
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        const Fact& each = facts_[i];
        if (folded) x = i % 2 ? width / 2 : 0;
        else if (facts_.size() == 3) x = std::max(x, width / 3 * static_cast<double>(i));
        const double top = y + (folded ? static_cast<double>(i / 2) * (tall + 14) : 0);
        each.value->setPosition(QPointF(x, top));
        each.name->setPosition(QPointF(x, top + each.value->implicitHeight() - 1));
        x += std::max(each.value->implicitWidth(), each.name->implicitWidth()) + std::min(air, facts_.size() == 3 ? 14.0 : 36.0);
    }
    return folded ? static_cast<double>((facts_.size() + 1) / 2) * (tall + 14) - 14 : tall;
}

double RunPage::lay(double width) {
    double y = 14;
    title_->setPosition(QPointF(0, y));
    const double tall = title_->wrap(width);
    const auto rows = title_->childItems();
    const double first = rows.isEmpty() ? 0 : rows.first()->implicitWidth();
    if (rows.size() == 1 && first + 16 + when_->implicitWidth() <= width) {
        when_->setPosition(QPointF(width - when_->implicitWidth(), y + rows.first()->implicitHeight() - when_->implicitHeight() - 5));
        y += tall + 11;
    } else {
        when_->setPosition(QPointF(0, y + tall));
        y += tall + when_->fit(width) + 14;
    }
    y += layFacts(y, width) + GAP;
    if (note_) {
        note_->setPosition(QPointF(0, y - 6));
        y += note_->wrap(width) - 6 + GAP;
    }
    const auto head = [&](Text* name, Text* words) {
        name->setPosition(QPointF(0, y));
        // Enlarged words may need a line of their own.
        if (words && type::scale() > 1 && name->implicitWidth() + 12 + words->implicitWidth() > width) y += name->implicitHeight();
        if (words) words->setPosition(QPointF(width - words->implicitWidth(), y + 3));
        y += name->implicitHeight() + 8;
    };
    if (chart_) {
        head(chartName_, chartWords_);
        chart_->setPosition(QPointF(0, y + 4));
        chart_->setSize(QSizeF(width, Chart::high()));
        y += 4 + Chart::high() + GAP;
    }
    if (heading_) {
        head(heading_, hint_);
        const double number = 42 * type::sized(14) / 14;
        const double time = 58 * type::sized(15) / 15;
        for (const Split& split : splits_) {
            split.name->setPosition(QPointF(0, y + (BAR - split.name->implicitHeight()) / 2));
            split.bar->setPosition(QPointF(number, y + (BAR - 16) / 2));
            split.bar->setSize(QSizeF(std::max(10.0, (width - number - time) * split.part), 16));
            split.time->setPosition(QPointF(width - split.time->implicitWidth(), y + (BAR - split.time->implicitHeight()) / 2));
            y += BAR;
        }
        y += 22;
    }
    if (bestsName_) {
        head(bestsName_, nullptr);
        for (const Best& each : bests_) {
            each.name->setPosition(QPointF(0, y + (LINE - each.name->implicitHeight()) / 2));
            const double x = width - each.time->implicitWidth();
            each.time->setPosition(QPointF(x, y + (LINE - each.time->implicitHeight()) / 2));
            each.mark->setPosition(QPointF(x - 14 - each.mark->implicitWidth(), y + (LINE - each.mark->implicitHeight()) / 2));
            each.name->setWidth(each.mark->text().isEmpty() ? x - 14 : each.mark->x() - 10);
            each.line->setPosition(QPointF(0, y + LINE - 1));
            each.line->setSize(QSizeF(width, 1));
            y += LINE;
        }
        bests_.back().line->setVisible(false);
        y += 14;
    }
    signal_->setPosition(QPointF(0, y));
    y += signal_->fit(width) + 14;
    if (share_) {
        share_->setPosition(QPointF(0, y));
        share_->setSize(QSizeF(width, gym::ShareRow::high()));
        y += gym::ShareRow::high();
    }
    gpx_->setPosition(QPointF(0, y));
    gpx_->setSize(QSizeF(width, gpx_->tall(width, 56)));
    y += gpx_->height() + 8;
    remove_->setSize(QSizeF(remove_->implicitWidth(), touch::TARGET));
    remove_->setPosition(QPointF((width - remove_->width()) / 2, y));
    return y + touch::TARGET;
}

std::vector<gym::HistoryEntry> historyEntries(FixStore& store) {
    QElapsedTimer clock;
    clock.start();
    std::vector<gym::HistoryEntry> all;
    for (const Recording& run : store.finished()) {
        const TrackReport total = store.summary(run.id);
        QImage thumb = thumbOf(store, run, clock.elapsed() < LIST_MS);
        if (thumb.isNull()) thumb = routeThumb({}, 52 * 3);
        all.push_back({.day = gymDay(startOf(run)),
                       .sport = run.sport,
                       .meters = total.meters,
                       .activeMs = total.movingMs,
                       .detail = run.title.simplified().isEmpty() ? sportName(run.sport) : run.title.simplified(),
                       .right = QStringLiteral("%1 km").arg(kmText(total.meters)),
                       .rightDetail = timeText(total.movingMs),
                       .picture = std::move(thumb),
                       .open = [&store, run](QQuickItem* parent) -> gym::Page* {
                           // Edited since the list was made, perhaps.
                           return new RunPage(store, store.recording(run.id).value_or(run), QStringLiteral("History"), parent);
                       }});
    }
    return all;
}

}  // namespace hermes::run

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/run_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/map/map_item.hpp"
#include "hermes/run/events.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/hold_button.hpp"
#include "hermes/run/records.hpp"
#include "hermes/run/run_page.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QGuiApplication>
#include <QLocale>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace hermes::run {

using namespace ui;

namespace {

constexpr double ROUND = 24;
constexpr double KEY = 72;
constexpr double FOOT = 20;
constexpr double CLOSE_UP = 16;
/// A run has to be this long to run against.
constexpr double WORTH_M = 1000;

QString dayOf(const Recording& run) { return gymDay(QDateTime::fromMSecsSinceEpoch(run.startMs)); }

QString shortDay(const QString& day, const QString& today) {
    const QDate date = QDate::fromString(day, Qt::ISODate);
    const auto ago = date.daysTo(QDate::fromString(today, Qt::ISODate));
    if (ago == 0) return QStringLiteral("earlier");
    return QLocale(QLocale::English).toString(date, ago < 7 ? QStringLiteral("dddd") : QStringLiteral("d MMM"));
}

QString wordsFor(const Recorder& recorder) {
    switch (recorder.state()) {
        case LocationState::Denied: return QStringLiteral("Location is off for Hermes");
        case LocationState::Approximate: return QStringLiteral("Hermes needs precise location to draw your route");
        case LocationState::ServicesOff:
            return recorder.active() ? QString() : QStringLiteral("Location is switched off on this phone");
        case LocationState::Starting:
            return recorder.active() ? QString() : QStringLiteral("Asking for your location");
        case LocationState::Recording:
        case LocationState::Stopped: break;
    }
    if (!recorder.interrupted()) return {};
    const QString cut = QStringLiteral("A %1 was cut off").arg(sportWord(recorder.sport()));
    if (recorder.fixes().empty()) return cut;
    const QDateTime at = QDateTime::fromMSecsSinceEpoch(recorder.fixes().back().timeMs);
    return QStringLiteral("%1 %2, %3")
        .arg(cut, gym::inSentence(gym::dayText(gymDay(at), gymDay(QDateTime::currentDateTime()))), at.toString(QStringLiteral("HH:mm")));
}

}  // namespace

std::optional<Against> against(const TrackReport& now, const Course& before, const QString& day) {
    if (now.meters < 100) return std::nullopt;
    const auto then = timeAt(before, now.meters);
    if (!then) return std::nullopt;
    const std::int64_t gain = *then - now.movingMs;
    if (std::abs(gain) < 1000) return Against{QStringLiteral("0:00"), QStringLiteral("Level with %1").arg(day)};
    return Against{timeText(std::abs(gain)), (gain > 0 ? QStringLiteral("Ahead of %1") : QStringLiteral("Behind %1")).arg(day)};
}

RunScreen::RunScreen(FixStore& store, Recorder& recorder, QQuickItem* parent)
    : QQuickItem(parent),
      store_(store),
      recorder_(recorder),
      glow_(new Picture(this)),
      figure_(new gym::Figure(this)),
      empty_(new Text(QString(), type::text(15), colors::Ink2, this)),
      map_(new map::MapItem(this)),
      credit_(new Text(QStringLiteral("© OpenStreetMap"), type::text(12), colors::Ink2, this)),
      badgeGround_(new RoundedRect(this)),
      badge_(new Text({}, type::text(15, QFont::DemiBold), colors::Ink, badgeGround_)),
      aim_(new gym::Key(gym::Sign::Aim, false, this)),
      panel_(new RoundedRect(this)),
      title_(new Text(QStringLiteral("Run"), type::text(29, QFont::Bold), colors::Ink, panel_)),
      week_(new Text({}, type::text(15), colors::Ink2, panel_)),
      when_(new Text({}, type::text(15), colors::Ink2, panel_)),
      big_(new Text({}, type::text(112, QFont::Bold), colors::Ink, panel_)),
      unit_(new Text(QStringLiteral("km"), type::text(22, QFont::DemiBold), colors::Ink3, panel_)),
      sports_(new gym::Segments(sportNames(), panel_)),
      primary_(new Button({}, Button::Kind::Primary, panel_)),
      second_(new Button(QStringLiteral("Try again"), Button::Kind::Neutral, panel_)),
      finish_(new HoldButton(QStringLiteral("Hold to finish"), panel_)) {
    setClip(true);
    glow_->setImage(gym::stageLight());
    figure_->setColours({{}, gym::FigureLook::Sculpted, {Muscle::Quads, Muscle::Hamstrings, Muscle::Calves, Muscle::Glutes}});
    figure_->showBack(true, false);
    badgeGround_->setColor(colors::Panel);
    badgeGround_->setBorder(colors::Edge, 1);
    badgeGround_->setRadius(18);
    panel_->setColor(colors::Panel);
    panel_->setBorder(colors::Edge, 1);
    panel_->setRadius(ROUND);
    for (Fact& each : facts_)
        each = {new Text({}, type::text(27, QFont::Bold), colors::Ink, panel_), new Text({}, type::text(14), colors::Ink3, panel_)};
    for (const Fact& each : facts_) speakTogether({each.value, each.name});
    speakTogether({big_, unit_});
    speakAsHeading(title_);

    map_->setStyle(colors::light() ? map::MapStyle::Day : map::MapStyle::Night);
    connect(sports_, &gym::Segments::chosen, this, [this](int index) { choose(static_cast<Sport>(index)); });
    connect(&events(), &Events::changed, this, [this] {
        if (recorder_.active()) return;
        lookBack();
        refresh();
    });
    connect(map_, &map::MapItem::moved, this, [this] {
        following_ = false;
        place();
    });
    connect(aim_, &gym::Key::struck, this, [this] {
        following_ = true;
        aimed_ = false;
        follow();
        place();
    });
    connect(primary_, &Pressable::clicked, this, &RunScreen::press);
    connect(second_, &Pressable::clicked, this, &RunScreen::begin);
    connect(finish_, &HoldButton::done, this, &RunScreen::finish);
    connect(&recorder_, &Recorder::changed, this, &RunScreen::refresh);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &RunScreen::refresh);
    ticker_.setInterval(250);
    connect(&ticker_, &QTimer::timeout, this, &RunScreen::tick);
    if (const auto done = store_.finished(); !done.empty()) sport_ = done.front().sport;
    sports_->select(static_cast<int>(sport_));
    lookBack();
    refresh();
}

QString RunScreen::badge() const { return badgeGround_->isVisible() || !isVisible() ? badge_->text() : QString(); }
QString RunScreen::primary() const { return primary_->label(); }

QStringList RunScreen::facts() const {
    QStringList all{big_->text()};
    for (const Fact& each : facts_) all << each.value->text() << each.name->text();
    return all;
}

bool RunScreen::refused() const {
    return recorder_.state() == LocationState::Denied || recorder_.state() == LocationState::Approximate;
}

bool RunScreen::offersFinish() const {
    const LocationState state = recorder_.state();
    return recorder_.active() || recorder_.interrupted() || state == LocationState::Starting || state == LocationState::ServicesOff;
}

void RunScreen::press() {
    if (refused()) return emit openSettings();
    if (recorder_.active()) return recorder_.paused() ? recorder_.unpause() : recorder_.pause();
    if (recorder_.interrupted()) return recorder_.resume();
    begin();
}

void RunScreen::begin() {
    if (!recorder_.active()) recorder_.prepare(sport_, autoPause_ && (sport_ == Sport::Run || sport_ == Sport::Ride));
    recorder_.start();
}

void RunScreen::choose(Sport sport) {
    if (recorder_.active() || recorder_.interrupted()) return;
    sport_ = sport;
    sports_->select(static_cast<int>(sport));
    lookBack();
    refresh();
}

Sport RunScreen::shownSport() const { return recorder_.active() || recorder_.interrupted() ? recorder_.sport() : sport_; }

void RunScreen::finish() {
    sport_ = shownSport();
    sports_->select(static_cast<int>(sport_));
    const auto kept = recorder_.finish();
    lookBack();
    refresh();
    if (kept && last_ && last_->id == *kept) openPage(*last_);
}

/// Reads what the start shows: the last run, and the last seven days.
void RunScreen::lookBack() {
    last_.reset();
    before_ = {};
    shown_ = {};
    lastLines_.clear();
    weekMeters_ = 0;
    weekRuns_ = 0;
    const QString week = QDate::fromString(gymDay(QDateTime::currentDateTime()), Qt::ISODate).addDays(-6).toString(Qt::ISODate);
    const Sport sport = shownSport();
    for (const Recording& run : store_.finished()) {
        if (run.sport != sport) continue;
        const bool recent = dayOf(run) >= week;
        const bool needed = !last_ || before_.total.meters < WORTH_M;
        if (!recent && !needed) break;
        if (recent) {
            weekMeters_ += store_.summary(run.id).meters;
            ++weekRuns_;
        }
        if (!needed) continue;
        Course course = courseOf(store_, run);
        if (!last_) {
            last_ = run;
            shown_ = course.total;
            lastLines_ = course.lines;
        }
        if ((before_.marks.empty() || course.total.meters >= WORTH_M)) {
            before_ = std::move(course);
            beforeDay_ = dayOf(run);
        }
    }
}

bool RunScreen::silent() const {
    return recorder_.state() == LocationState::Recording && sinceFix_.isValid() && sinceFix_.elapsed() > GAP_MS;
}

std::int64_t RunScreen::clockMs() const {
    const std::int64_t counted = recorder_.report().movingMs;
    if (!recorder_.active() || recorder_.paused() || recorder_.standing() || recorder_.state() != LocationState::Recording || !sinceFix_.isValid()) return counted;
    // Beyond a few seconds it may be a gap, which does not count.
    return counted + std::min<std::int64_t>(sinceFix_.elapsed(), 3000);
}

void RunScreen::refresh() {
    const Qt::ApplicationState app = QGuiApplication::applicationState();
    const TrackReport report = recorder_.report();
    if (report.fixes != fixes_) sinceFix_.start();
    if (!recorder_.active()) sinceFix_.invalidate();
    fixes_ = report.fixes;
    const bool live = recorder_.active();
    if (std::exchange(immersed_, live) != live) {
        following_ = true;
        aimed_ = false;
        if (live) {
            closePage();
            lookBack();
        }
        emit immersed(live);
    }
    // Nobody looks: the recorder goes on by itself.
    if (!isVisible() || app == Qt::ApplicationSuspended || app == Qt::ApplicationHidden) return ticker_.stop();
    if (live) ticker_.start();
    else ticker_.stop();

    const bool cut = recorder_.interrupted();
    const bool numbers = live || cut;
    const QString words = wordsFor(recorder_);
    if (words != message_ || !words_) {
        message_ = words;
        if (words_) {
            words_->setVisible(false);
            words_->deleteLater();
        }
        words_ = new gym::Paragraph(words, type::text(20, QFont::DemiBold), colors::Ink, panel_);
    }
    const bool idle = !numbers && words.isEmpty();
    for (Text* each : {title_, week_, when_}) each->setVisible(idle);
    sports_->setVisible(idle && recorder_.state() == LocationState::Stopped);
    title_->setText(sportName(sport_));
    empty_->setText(QStringLiteral("In blue: what a %1 trains").arg(sportWord(sport_)));
    big_->setVisible(numbers);
    unit_->setVisible(numbers);
    primary_->setLabel(refused()              ? QStringLiteral("Open settings")
                       : live                 ? (recorder_.paused() ? QStringLiteral("Resume") : QStringLiteral("Pause"))
                       : cut                  ? QStringLiteral("Resume")
                                              : QStringLiteral("Start %1").arg(sportWord(sport_)));
    primary_->setVisible(refused() || live || recorder_.state() == LocationState::Stopped);
    second_->setVisible(refused());
    finish_->setVisible(offersFinish());

    const auto& lines = numbers ? recorder_.course().lines : lastLines_;
    map_->setVisible(numbers || !lines.empty());
    credit_->setVisible(map_->isVisible());
    glow_->setVisible(!map_->isVisible());
    empty_->setVisible(!map_->isVisible());
    figure_->setVisible(!map_->isVisible());
    map_->setLines(lines);
    map_->setHere(live && !recorder_.fixes().empty() ? std::optional(recorder_.fixes().back()) : std::nullopt);
    if (live) follow();
    else map_->fit(QMarginsF(40, 40, 40, 40 + ROUND));
    tick();
}

void RunScreen::follow() {
    if (!following_ || recorder_.fixes().empty()) return;
    const Fix& here = recorder_.fixes().back();
    if (std::exchange(aimed_, true)) map_->lookAt(here.lat, here.lon);
    else map_->centerOn(here.lat, here.lon, CLOSE_UP);
}

/// The numbers and the badge, which change with the clock and not only with the track.
void RunScreen::tick() {
    const bool live = recorder_.active();
    const TrackReport report = recorder_.report();
    const Sport sport = shownSport();
    // On foot in the hills the climb says more than the pace.
    const bool climbs = sport == Sport::Walk || sport == Sport::Hike;
    const auto say = [&](std::size_t i, const QString& value, const QString& name) {
        facts_[i].value->setText(value);
        facts_[i].name->setText(name);
    };
    if (live || recorder_.interrupted()) {
        const std::int64_t clock = clockMs();
        big_->setText(kmText(report.meters));
        say(0, timeText(clock), QStringLiteral("Time"));
        if (climbs) say(1, heightText(report.climbMeters), QStringLiteral("Climb"));
        else say(1, rateText(sport, report.meters, report.movingMs), rateName(sport));
        const auto other = before_.total.meters >= WORTH_M
                               ? against(report, before_, shortDay(beforeDay_, gymDay(QDateTime::currentDateTime())))
                               : std::nullopt;
        const auto pace = paceNow(recorder_.course());
        if (other) say(2, other->value, other->name);
        else say(2, pace ? rateText(sport, 1000, *pace) : QStringLiteral("–"), QStringLiteral("%1 now").arg(rateName(sport)));
    } else if (last_) {
        const QString day = gym::dayText(dayOf(*last_), gymDay(QDateTime::currentDateTime()));
        say(0, kmText(shown_.meters), QStringLiteral("Kilometres"));
        say(1, timeText(shown_.movingMs), QStringLiteral("Time"));
        if (climbs) say(2, heightText(shown_.climbMeters), QStringLiteral("Climb"));
        else say(2, rateText(sport, shown_.meters, shown_.movingMs), rateName(sport));
        when_->setText(QStringLiteral("Last %1, %2").arg(sportWord(sport), gym::inSentence(day)));
        week_->setText(weekRuns_ ? QStringLiteral("%1 km in 7 days").arg(weekMeters_ / 1000, 0, 'f', 1) : QString());
    } else {
        for (std::size_t i = 0; i < facts_.size(); ++i) say(i, {}, {});
        when_->setText({});
        week_->setText({});
    }
    const bool still = live && (recorder_.paused() || recorder_.standing());
    big_->setColor(still ? colors::Ink3 : colors::Ink);
    badge_->setText(!live                                                ? QString()
                    : recorder_.state() == LocationState::ServicesOff ? QStringLiteral("Location is switched off on this phone")
                    : live && recorder_.paused()                         ? QStringLiteral("Paused")
                    : report.fixes == 0                                  ? QStringLiteral("Finding GPS")
                    : silent()                                           ? QStringLiteral("No GPS signal")
                    : still                                              ? QStringLiteral("Paused until you move")
                                                                         : QString());
    badgeGround_->setVisible(!badge_->text().isEmpty());
    place();
}

void RunScreen::openPage(const Recording& run) {
    closePage();
    page_ = new RunPage(store_, run, sportName(run.sport), this);
    page_->setZ(1);
    coverOthers(page_);
    page_->setSize(size());
    connect(page_, &gym::Page::back, this, &RunScreen::closePage);
}

void RunScreen::closePage() {
    if (!page_) return;
    page_->disconnect(this);
    page_->setVisible(false);
    page_->deleteLater();
    page_ = nullptr;
    // It may have been deleted there.
    lookBack();
    refresh();
}

void RunScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (page_) page_->setSize(next.size());
    place();
}

void RunScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change != ItemVisibleHasChanged) return;
    if (data.boolValue && !recorder_.active()) lookBack();
    refresh();
}

void RunScreen::place() {
    if (width() <= 0 || !words_) return;
    const double left = touch::GUTTER;
    const double wide = width() - 2 * touch::GUTTER;
    double y = 22;
    if (title_->isVisible()) {
        title_->setPosition(QPointF(left, y));
        week_->setPosition(QPointF(left + wide - week_->implicitWidth(), y + title_->implicitHeight() - week_->implicitHeight() - 5));
        when_->setPosition(QPointF(left, y + title_->implicitHeight() + 1));
        const bool room = type::scale() <= 1 || title_->implicitWidth() + 12 + week_->implicitWidth() <= wide;
        if (!room) {
            week_->setPosition(QPointF(left, when_->y() + when_->fit(wide)));
            y += week_->implicitHeight();
        }
        y += title_->implicitHeight() + (when_->text().isEmpty() ? 12 : when_->implicitHeight() + 16);
    }
    if (!message_.isEmpty()) {
        words_->setPosition(QPointF(left, y));
        y += words_->wrap(wide) + 14;
    }
    if (big_->isVisible()) {
        const double size = gym::fitted(big_->text(), wide - unit_->implicitWidth() - 10, height() < 700 ? 92 : 112, 60);
        big_->setFont(type::exact(size, QFont::Bold));
        // Its line is taller than its figures; only those need room.
        const double air = big_->implicitHeight() * 0.13;
        big_->setPosition(QPointF(left - size * 0.05, y - air));
        unit_->setPosition(QPointF(left + big_->implicitWidth() + 6, y - air + big_->implicitHeight() * 0.79 - unit_->implicitHeight() * 0.79));
        y += big_->implicitHeight() - 2 * air + 14;
    }
    const bool told = !facts_[0].name->text().isEmpty() && (big_->isVisible() || message_.isEmpty());
    // A run of an hour needs more than its share; on a narrow phone all three then stand closer and smaller.
    const std::array starts{0.0, 0.34, 0.62};
    std::array<double, 3> at{};
    for (const double size : {27.0, 24.0, 21.0}) {
        double next = 0;
        for (std::size_t i = 0; i < facts_.size(); ++i) {
            facts_[i].value->setFont(type::text(size, QFont::Bold));
            at[i] = size < 27 ? next : std::max(wide * starts[i], next);
            next = at[i] + std::max(facts_[i].value->implicitWidth(), facts_[i].name->implicitWidth()) + 16;
        }
        if (next - 16 <= wide) break;
    }
    double names = facts_[0].name->implicitHeight();
    // Enlarged, each has a third of its own.
    const double third = (wide - 24) / 3;
    for (std::size_t i = 0; type::scale() > 1 && i < facts_.size(); ++i) {
        at[i] = static_cast<double>(i) * (third + 12);
        facts_[i].value->setFont(type::exact(std::min({gym::fitted(facts_[0].value->text(), third, 27, 16), gym::fitted(facts_[1].value->text(), third, 27, 16),
                                                       gym::fitted(facts_[2].value->text(), third, 27, 16)}), QFont::Bold));
        names = std::max(names, facts_[i].name->fit(third, 2));
    }
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        facts_[i].value->setVisible(told);
        facts_[i].name->setVisible(told);
        if (type::scale() <= 1) facts_[i].name->setWidth(std::max(1.0, wide - at[i]));
        facts_[i].value->setPosition(QPointF(left + at[i], y));
        facts_[i].name->setPosition(QPointF(left + at[i], y + facts_[i].value->implicitHeight() - 1));
    }
    if (told) y += facts_[0].value->implicitHeight() + names + 22;
    else if (!big_->isVisible() && message_.isEmpty()) y += 6;

    if (sports_->isVisible()) {
        sports_->setPosition(QPointF(left, y));
        sports_->setSize(QSizeF(wide, touch::TARGET));
        y += touch::TARGET + 12;
    }
    const auto row = [&](std::initializer_list<std::pair<Pressable*, double>> items) {
        double parts = 0;
        for (const auto& [item, part] : items) parts += item->isVisible() ? part : 0;
        if (parts <= 0) return;
        const auto count = std::ranges::count_if(items, [](const auto& each) { return each.first->isVisible(); });
        double x = left;
        for (const auto& [item, part] : items) {
            if (!item->isVisible()) continue;
            const double each = (wide - 12 * static_cast<double>(count - 1)) * part / parts;
            item->setPosition(QPointF(x, y));
            item->setSize(QSizeF(each, KEY));
            x += each + 12;
        }
        y += KEY + 12;
    };
    if (second_->isVisible()) {
        row({{primary_, 1.2}, {second_, 1}});
        row({{finish_, 1}});
    } else {
        // Enlarged, the longer words get the larger share.
        row({{primary_, 1.05}, {finish_, type::scale() <= 1 ? 1 : 1.3}});
    }
    y += FOOT - 12;

    const double top = std::max(0.0, height() - y);
    // Longer than it shows, so its lower corners stay out of sight.
    panel_->setPosition(QPointF(-1, top));
    panel_->setSize(QSizeF(width() + 2, y + ROUND));
    map_->setSize(QSizeF(width(), top + ROUND));
    glow_->setSize(QSizeF(width(), top + ROUND));
    empty_->fit(wide);
    empty_->setPosition(QPointF((width() - std::min(wide, empty_->implicitWidth())) / 2, top - empty_->implicitHeight() - 18));
    const double tall = std::max(0.0, top - empty_->implicitHeight() - 58);
    figure_->setSize(QSizeF(tall * gym::FIGURE_WIDE / gym::FIGURE_HIGH, tall));
    figure_->setPosition(QPointF((width() - figure_->width()) / 2, 22));
    credit_->setPosition(QPointF(width() - credit_->implicitWidth() - 12, top - credit_->implicitHeight() - 8));
    const double said = std::min(badge_->implicitWidth(), width() - 48);
    const double badge = std::max(36.0, badge_->fit(said, 2) + 14);
    badgeGround_->setSize(QSizeF(said + 28, badge));
    badgeGround_->setPosition(QPointF((width() - badgeGround_->width()) / 2, 14));
    badge_->setPosition(QPointF(14, (badge - badge_->implicitHeight()) / 2));
    aim_->setVisible(recorder_.active() && !following_);
    aim_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    aim_->setPosition(QPointF(width() - touch::TARGET - 12, top - touch::TARGET - 34));
}

}  // namespace hermes::run

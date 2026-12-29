// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/history_page.hpp"

#include "hermes/gym/day_page.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QAccessible>
#include <QCoreApplication>
#include <QLocale>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <set>
#include <cmath>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr double TOP = 12;
constexpr double BARS = 84;
constexpr double FILTERS = 50;
constexpr double ROW = 76;
constexpr double MONTH = 40;
constexpr double THUMB = 52;
/// Rows are made this far outside the screen, so a fast finger finds them there.
constexpr double NEAR = 400;
// A screen reader steps from row to row and only finds those that are there.
constexpr double NEAR_READ = 4000;
constexpr double SLIDE = 26;
/// A session this long was more likely two.

/// The lines above and below a bar.
double countHigh() { return 20 * type::sized(13) / 13; }
double nameHigh() { return 24 * type::sized(12) / 12; }

/// Shows the thumb for these muscles in `row` as soon as it is painted; each kind is painted once.
void showThumb(Row* row, const FigureColours& colours) {
    using Kind = std::tuple<std::map<Muscle, double>, FigureLook, bool>;
    static std::map<Kind, QImage> painted;
    static std::map<Kind, std::vector<QPointer<Row>>> waiting;
    const Kind kind(colours.sets, colours.look, colours.paint.light);
    if (const auto found = painted.find(kind); found != painted.end()) return row->setPicture(found->second, THUMB);
    row->setPicture({}, THUMB);
    std::vector<QPointer<Row>>& rows = waiting[kind];
    rows.push_back(row);
    if (rows.size() > 1) return;
    QThreadPool::globalInstance()->start([kind, colours] {
        QImage image = figureThumb(colours, static_cast<int>(THUMB) * 3);
        QMetaObject::invokeMethod(qApp, [kind, image = std::move(image)] {
            painted[kind] = image;
            for (const QPointer<Row>& each : waiting[kind])
                if (each) each->setPicture(image, THUMB);
            waiting.erase(kind);
        }, Qt::QueuedConnection);
    });
}

ScrollView* scrollOf(const Page* page) {
    for (QQuickItem* child : page->childItems())
        if (auto* view = qobject_cast<ScrollView*>(child)) return view;
    return nullptr;
}

/// The page of a run is another library's, known only by what it can say.
bool tells(const Page* page) { return page->metaObject()->indexOfSignal("changed()") >= 0; }

void drop(QQuickItem* item) {
    item->setVisible(false);
    item->deleteLater();
}

}  // namespace

/// A week: how much, a bar, and when. The whole column is the target.
class HistoryPage::Bar : public Pressable {
public:
    explicit Bar(QQuickItem* parent)
        : Pressable(parent),
          bar_(new RoundedRect(this)),
          count_(new Text(QString(), type::text(13, QFont::DemiBold), colors::Ink2, this)),
          name_(new Text(QString(), type::text(12), colors::Ink3, this)) {
        speak(this, [this] {
            return Speech{.name = QStringLiteral("%1, %2").arg(week_, count_->text().isEmpty() ? QStringLiteral("nothing") : count_->text()),
                          .role = QAccessible::RadioButton,
                          .on = on_,
                          .press = [this] { emit clicked(); }};
        });
    }
    void set(const QString& count, const QString& name, const QString& week, double part) {
        week_ = week;
        count_->setText(count);
        name_->setText(name);
        part_ = part;
        place();
    }
    void setOn(bool on) {
        on_ = on;
        bar_->setColor(on && part_ > 0 ? colors::Ink : colors::Bar);
        count_->setColor(on ? colors::Ink : colors::Ink2);
        name_->setColor(on ? colors::Ink : colors::Ink3);
    }
    QStringList texts() const { return {count_->text(), name_->text()}; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        place();
    }

private:
    void place() {
        constexpr double GAP = 7;
        const double above = countHigh();
        const double most = std::max(0.0, height() - above - nameHigh());
        const double tall = part_ > 0 ? std::max(6.0, most * part_) : 2;
        const double top = above + most - tall;
        bar_->setRadius(part_ > 0 ? std::min(5.0, tall / 2) : 1);
        bar_->setPosition(QPointF(GAP / 2, top));
        bar_->setSize(QSizeF(std::max(0.0, width() - GAP), tall));
        if (type::scale() > 1)
            for (Text* text : {count_, name_}) text->setWidth(std::min(text->implicitWidth(), std::max(1.0, width() + (text == name_ ? 6 : -3))));
        const auto left = [this](const Text* text) { return (width() - (type::scale() > 1 ? text->width() : text->implicitWidth())) / 2; };
        count_->setPosition(QPointF(left(count_), top - above));
        name_->setPosition(QPointF(left(name_), above + most + 6));
    }
    RoundedRect* bar_;
    Text* count_;
    Text* name_;
    double part_ = 0;
    /// Its name in full, for a screen reader.
    QString week_;
    bool on_ = false;
};

HistoryPage::HistoryPage(const GymStore& store, const HistoryEntries& others, const QString& today, QQuickItem* parent)
    : Page(parent),
      store_(store),
      others_(others),
      days_(store.history(std::numeric_limits<int>::max())),
      today_(today),
      view_(scrollOf(this)),
      title_(new Text(QStringLiteral("History"), type::text(29, QFont::Bold), colors::Ink, this)),
      records_(new Button(QStringLiteral("Records"), Button::Kind::Plain, this)),
      filters_(new Segments({QStringLiteral("All"), QStringLiteral("Gym"), QStringLiteral("Cardio")}, this)),
      total_(new Text(QString(), type::text(22, QFont::Bold), colors::Ink, this)),
      span_(new Text(QString(), type::text(15), colors::Ink2, this)),
      edge_(new RoundedRect(this)),
      empty_(new Text(QString(), type::text(16), colors::Ink3, column())) {
    const QDate now = QDate::fromString(today_, Qt::ISODate);
    const QString oldest = mondayOf(now).addDays(-7 * (HISTORY_WEEKS - 1)).toString(Qt::ISODate);
    sessions_.reserve(days_.size() + others_.size());
    for (std::size_t i = 0; i < others_.size(); ++i)
        sessions_.push_back({.day = others_[i].day, .cardio = true, .activeMs = others_[i].activeMs, .meters = others_[i].meters, .source = i});
    for (std::size_t i = 0; i < days_.size(); ++i) {
        HistorySession session = sessionOf(days_[i]);
        session.source = i;
        // Only the bars need it, and they go no further back.
        if (session.day >= oldest) {
            session.activeMs = store_.activeMs(session.day);
        }
        sessions_.push_back(session);
    }
    std::ranges::stable_sort(sessions_, std::ranges::greater(), &HistorySession::day);

    for (int i = 0; i < HISTORY_WEEKS; ++i) {
        auto* bar = new Bar(this);
        connect(bar, &Pressable::clicked, this, [this, ago = HISTORY_WEEKS - 1 - i] {
            selectWeek(week_ == ago ? std::nullopt : std::optional(ago));
            emit chose();
        });
        bars_.push_back(bar);
    }
    connect(filters_, &Segments::chosen, this, [this](int index) {
        setFilter(static_cast<HistoryFilter>(index));
        emit chose();
    });
    filters_->select(0);
    connect(records_, &Pressable::clicked, this, &HistoryPage::openRecords);
    for (QQuickItem* each : {static_cast<QQuickItem*>(records_), static_cast<QQuickItem*>(filters_)}) each->setVisible(!sessions_.empty());
    speakAsHeading(title_);
    speakTogether({total_, span_});
    edge_->setColor(colors::Line);
    edge_->setZ(1);
    edge_->setVisible(false);
    connect(view_, &ScrollView::scrolled, this, [this](double offset) {
        edge_->setVisible(offset > 0);
        makeNear();
    });
    fill();
}

void HistoryPage::fill() {
    for (const auto& [line, item] : made_) drop(item);
    made_.clear();
    lines_.clear();
    const QDate now = QDate::fromString(today_, Qt::ISODate);
    double y = 0;
    QString month;
    for (std::size_t i = 0; i < sessions_.size(); ++i) {
        if (!shows(filter_, sessions_[i])) continue;
        if (const QString next = sessions_[i].day.first(7); next != month) {
            month = next;
            lines_.push_back({y, type::high(MONTH), {}, monthText(QDate::fromString(sessions_[i].day, Qt::ISODate), now)});
            y += lines_.back().height;
        }
        lines_.push_back({y, highOf(i), i, {}});
        y += lines_.back().height;
    }
    empty_->setText(filter_ == HistoryFilter::Gym      ? QStringLiteral("Workouts you finish show up here.")
                    : filter_ == HistoryFilter::Cardio ? QStringLiteral("Runs, rides and walks you finish show up here.")
                                                       : QStringLiteral("Workouts and runs you finish show up here."));
    empty_->setVisible(lines_.empty());

    totals_ = weekTotals(sessions_, filter_, now);
    const bool any = std::ranges::any_of(totals_, [](const HistoryTotal& each) { return each.sessions > 0; });
    const double most = std::max(1.0, std::ranges::max(totals_, {}, &HistoryTotal::value).value);
    for (int i = 0; i < HISTORY_WEEKS; ++i) {
        const QDate start = mondayOf(now).addDays(-7 * (HISTORY_WEEKS - 1 - i));
        const QString name = i == HISTORY_WEEKS - 1       ? QStringLiteral("Now")
                             : i == 0 || start.day() <= 7 ? QLocale(QLocale::English).toString(start, QStringLiteral("d MMM"))
                                                          : QString::number(start.day());
        const auto at = static_cast<std::size_t>(i);
        bars_[at]->set(barText(filter_, totals_[at]), name, weekText(start, now), totals_[at].value / most);
        bars_[at]->setVisible(any);
    }
    total_->setVisible(any);
    span_->setVisible(any);
    showWeek();
}

void HistoryPage::showWeek() {
    const QDate now = QDate::fromString(today_, Qt::ISODate);
    const HistoryTotal& total = totals_[static_cast<std::size_t>(HISTORY_WEEKS - 1 - week_.value_or(0))];
    total_->setText(totalText(filter_, total));
    span_->setText(weekText(mondayOf(now).addDays(-7 * week_.value_or(0)), now));
    for (int i = 0; i < HISTORY_WEEKS; ++i) bars_[static_cast<std::size_t>(i)]->setOn(HISTORY_WEEKS - 1 - i == week_.value_or(0));
    placeHead();
}

void HistoryPage::setFilter(HistoryFilter filter) {
    if (filter == filter_) return;
    filter_ = filter;
    filters_->select(static_cast<int>(filter));
    fill();
    const QRectF here(position(), size());
    geometryChange(here, here);
    week_ ? selectWeek(week_) : scrollToTop();
}

void HistoryPage::selectWeek(std::optional<int> ago) {
    week_ = ago && *ago >= 0 && *ago < HISTORY_WEEKS ? ago : std::nullopt;
    showWeek();
    if (!week_) return;
    const QString sunday = mondayOf(QDate::fromString(today_, Qt::ISODate)).addDays(6 - 7 * *week_).toString(Qt::ISODate);
    const auto first = std::ranges::find_if(lines_, [&](const Line& line) { return line.session && sessions_[*line.session].day <= sunday; });
    if (first == lines_.end()) return view_->scrollTo(view_->maxOffset(), true);
    // Its month's name comes along when it stands right above.
    view_->scrollTo(first != lines_.begin() && !std::prev(first)->session ? std::prev(first)->y : first->y, true);
}

QStringList HistoryPage::head() const {
    QStringList all{title_->text()};
    if (total_->isVisible()) all << total_->text() << span_->text();
    for (const Bar* bar : bars_)
        if (bar->isVisible()) all << bar->texts();
    return all;
}

void HistoryPage::geometryChange(const QRectF& next, const QRectF& previous) {
    // Enlarged words break elsewhere at another width.
    if (type::scale() > 1 && next.width() != previous.width()) fill();
    placeHead();
    Page::geometryChange(next, previous);
}

void HistoryPage::placeHead() {
    const double left = touch::GUTTER;
    const double wide = columnWidth();
    double y = TOP;
    title_->setPosition(QPointF(left, y));
    records_->setSize(QSizeF(records_->implicitWidth(), touch::TARGET));
    records_->setPosition(QPointF(left + wide + 12 - records_->width(), y + (title_->implicitHeight() - touch::TARGET) / 2));
    y += title_->implicitHeight() + 10;
    if (filters_->isVisible()) {
        filters_->setPosition(QPointF(left, y));
        filters_->setSize(QSizeF(wide, FILTERS));
        y += FILTERS + 14;
    }
    if (total_->isVisible()) {
        total_->setPosition(QPointF(left, y));
        span_->setPosition(QPointF(left + total_->implicitWidth() + 8, y + total_->implicitHeight() - span_->implicitHeight() - 3));
        if (type::scale() > 1 && total_->implicitWidth() + 8 + span_->implicitWidth() > wide) {
            span_->setPosition(QPointF(left, y + total_->implicitHeight()));
            y += span_->fit(wide);
        }
        y += total_->implicitHeight() + 14;
        // The list matters more on a low screen.
        const double high = countHigh() + std::clamp((height() - 400) * 0.23, 30.0, BARS) + nameHigh();
        const double each = (wide + 7) / HISTORY_WEEKS;
        for (std::size_t i = 0; i < bars_.size(); ++i) {
            bars_[i]->setPosition(QPointF(left - 3.5 + each * static_cast<double>(i), y));
            bars_[i]->setSize(QSizeF(each, high));
        }
        y += high + 6;
    }
    edge_->setPosition(QPointF(0, y));
    edge_->setSize(QSizeF(width(), 1));
    setPinned(y - TOP);
}

double HistoryPage::lay(double width) {
    if (lines_.empty()) {
        empty_->setPosition(QPointF(0, 6));
        return 6 + empty_->fit(width);
    }
    for (const auto& [line, item] : made_) item->setSize(QSizeF(width, lines_[line].height));
    makeNear();
    return lines_.back().y + lines_.back().height;
}

void HistoryPage::makeNear() {
    if (width() <= 0 || lines_.empty()) return;
    const double near = QAccessible::isActive() ? NEAR_READ : NEAR;
    const double top = view_->offset() - near;
    const double bottom = view_->offset() + view_->height() + near;
    const auto first = std::ranges::lower_bound(lines_, top, {}, [](const Line& line) { return line.y + line.height; });
    const auto last = std::ranges::lower_bound(lines_, bottom, {}, &Line::y);
    const auto from = static_cast<std::size_t>(first - lines_.begin());
    const auto to = static_cast<std::size_t>(last - lines_.begin());
    std::erase_if(made_, [&](const auto& each) {
        if (each.first >= from && each.first < to) return false;
        drop(each.second);
        return true;
    });
    for (std::size_t i = from; i < to; ++i) {
        QQuickItem*& item = made_[i];
        if (item) continue;
        item = make(i);
        item->setPosition(QPointF(0, lines_[i].y));
        item->setSize(QSizeF(columnWidth(), lines_[i].height));
    }
}

QQuickItem* HistoryPage::make(std::size_t at) {
    const Line& line = lines_[at];
    if (!line.session) {
        auto* holder = new QQuickItem(column());
        auto* name = new Text(line.month, type::text(14, QFont::DemiBold), colors::Ink3, holder);
        speakAsHeading(name);
        name->setY(line.height - name->implicitHeight() - 4);
        return holder;
    }
    const HistorySession& session = sessions_[*line.session];
    Row* row = rowOf(session);
    if (session.cardio) {
        const HistoryEntry& entry = others_[session.source];
        row->setPicture(entry.picture, THUMB);
        connect(row, &Pressable::clicked, this, [this, entry] { emit openEntry(entry); });
    } else {
        FigureColours colours{{}, figureLook(store_)};
        for (const GymDay::Entry& entry : days_[session.source].entries)
            for (const Muscle muscle : musclesOf(entry.name)) colours.sets[muscle] = 10;
        showThumb(row, colours);
        connect(row, &Pressable::clicked, this, [this, day = session.day] { emit openDay(day); });
    }
    row->setHairline(at + 1 < lines_.size() && lines_[at + 1].session);
    return row;
}

/// A row with a session's words.
Row* HistoryPage::rowOf(const HistorySession& session) const {
    const QString when = dayText(session.day, today_);
    Row* row = nullptr;
    if (session.cardio) {
        const HistoryEntry& entry = others_[session.source];
        row = new Row(entry.detail, when, entry.right, column());
        row->setRightDetail(entry.rightDetail);
    } else {
        const GymDay& day = days_[session.source];
        QString title = store_.title(session.day);
        if (title.isEmpty()) {
            std::set<QString> done;
            for (const GymDay::Entry& entry : day.entries) done.insert(entry.name.toLower());
            title = workoutNames(store_, std::move(done));
        }
        if (title.isEmpty()) {
            title = day.entries.front().name;
            if (const auto more = day.entries.size() - 1) title += QStringLiteral(" +%1").arg(more);
        }
        row = new Row(title, when,
                      session.sets ? totalText(HistoryFilter::Gym, {.value = static_cast<double>(session.sets), .sessions = 1})
                                   : QStringLiteral("Warm-up"), column());
        if (session.grams > 0) row->setRightDetail(QStringLiteral("%1 %2").arg(wholeWeight(static_cast<double>(session.grams)), unitName()));
    }
    row->setRightStrong();
    return row;
}

double HistoryPage::highOf(std::size_t session) const {
    if (type::scale() <= 1 || width() <= 0) return ROW;
    const std::unique_ptr<Row> row(rowOf(sessions_[session]));
    row->setPicture({}, THUMB);
    return row->tall(columnWidth(), ROW);
}

const std::vector<Muscle>& HistoryPage::musclesOf(const QString& exercise) {
    const auto [at, fresh] = muscles_.try_emplace(exercise);
    if (fresh) at->second = store_.muscles(store_.exercise(exercise));
    return at->second;
}

HistoryScreen::HistoryScreen(GymStore& store, std::function<HistoryEntries()> others, QQuickItem* parent)
    : QQuickItem(parent), store_(store), others_(std::move(others)), enter_(new Tween(1, [this](double at) {
          if (levels_.empty()) return;
          page()->setOpacity(at);
          page()->setX(from_ * (1 - at));
      }, this)) {
    levels_.push_back({makeList(), [this] { return makeList(); }});
}

QString HistoryScreen::today() const { return gymDay(now_()); }

void HistoryScreen::setClock(std::function<QDateTime()> now) {
    now_ = std::move(now);
    refresh();
}

Page* HistoryScreen::makeList() {
    auto* list = new HistoryPage(store_, others_ ? others_() : HistoryEntries(), today(), this);
    list->setFilter(filter_);
    list->selectWeek(week_);
    connect(list, &HistoryPage::chose, this, [this, list] {
        filter_ = list->filter();
        week_ = list->week();
    });
    connect(list, &HistoryPage::openDay, this, &HistoryScreen::showDay);
    connect(list, &HistoryPage::openEntry, this, &HistoryScreen::showEntry);
    connect(list, &HistoryPage::openRecords, this, &HistoryScreen::showRecords);
    return list;
}

void HistoryScreen::enter(double from) {
    from_ = from;
    enter_->jump(0);
    enter_->to(1, motion::QUICK + 60);
}

void HistoryScreen::watch(Page* page) {
    connect(page, &Page::back, this, [this, page] {
        if (page == this->page()) goBack();
    });
    if (tells(page)) connect(page, SIGNAL(changed()), this, SLOT(pageChanged()));
}

void HistoryScreen::push(std::function<Page*()> make, bool own) {
    page()->setVisible(false);
    Page* page = make();
    watch(page);
    page->setSize(size());
    levels_.push_back({page, std::move(make), own});
    enter(SLIDE);
}

void HistoryScreen::retire(Level& level) {
    // Numbers still being typed are stored as the field loses focus.
    level.page->setFocus(false);
    level.page->setVisible(false);
    if (!level.changed) {
        level.page->disconnect(this);
        level.page->deleteLater();
        return;
    }
    // What it removed can be brought back for a while, which it says as one more change.
    QTimer::singleShot(UNDO_MS + 1000, level.page, &QObject::deleteLater);
}

void HistoryScreen::remake(Level& level) {
    const double offset = scrollOf(level.page)->offset();
    Page* old = std::exchange(level.page, level.make());
    if (&level != &levels_.front()) watch(level.page);
    level.page->setSize(size());
    scrollOf(level.page)->scrollTo(offset);
    level.page->setOpacity(old->opacity());
    level.page->setX(old->x());
    level.stale = false;
    old->disconnect(this);
    drop(old);
}

void HistoryScreen::goBack() {
    if (!canGoBack()) return;
    // Losing focus may store something, which makes what is below stale.
    page()->setFocus(false);
    Level gone = std::move(levels_.back());
    levels_.pop_back();
    retire(gone);
    if (levels_.back().stale || (gone.own && !tells(gone.page))) remake(levels_.back());
    page()->setVisible(true);
    enter(-SLIDE);
}

void HistoryScreen::rebuild() {
    const bool back = canGoBack();
    while (canGoBack()) {
        page()->setFocus(false);
        Level gone = std::move(levels_.back());
        levels_.pop_back();
        retire(gone);
    }
    remake(levels_.front());
    page()->setVisible(true);
    if (back) enter(-SLIDE);
}

void HistoryScreen::refresh() {
    for (Level& level : levels_) level.stale = !level.own;
    if (levels_.back().stale) remake(levels_.back());
}

void HistoryScreen::pageChanged() {
    const auto from = std::ranges::find_if(levels_, [this](const Level& level) { return level.page == sender(); });
    if (from == levels_.end()) return refresh();
    from->changed = true;
    for (auto below = levels_.begin(); below != from; ++below) below->stale = !below->own;
}

void HistoryScreen::showRecords() {
    if (qobject_cast<RecordsPage*>(page())) return;
    push([this] {
        auto* page = new RecordsPage(store_, cardio_ ? cardio_() : CardioRecords(), today(), this);
        connect(page, &RecordsPage::openExercise, this, &HistoryScreen::showExercise);
        connect(page, &RecordsPage::openRecord, this, [this](const CardioRecord& record) {
            push([this, record] { return record.open(QStringLiteral("Records"), this); }, true);
        });
        return page;
    }, false);
}

void HistoryScreen::showExercise(std::int64_t exercise) {
    push([this, exercise] {
        auto* page = new ExerciseHistoryPage(store_, exercise, today(), this);
        connect(page, &ExerciseHistoryPage::openDay, this, &HistoryScreen::showDay);
        return page;
    }, false);
}

void HistoryScreen::showEntry(const HistoryEntry& entry) {
    push([this, entry] { return entry.open(this); }, true);
}

void HistoryScreen::showDay(const QString& day) {
    QString from = QStringLiteral("History");
    if (canGoBack()) from = QStringLiteral("Exercise");
    push([this, day, from] {
        auto* page = new DayPage(store_, day, from, this);
        page->setRestored([screen = QPointer(this)] {
            if (screen) screen->refresh();
        });
        return page;
    }, true);
}

void HistoryScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    for (const Level& level : levels_) level.page->setSize(next.size());
}

void HistoryScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue && !levels_.empty()) rebuild();
}

}  // namespace hermes::gym

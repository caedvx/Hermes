// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/board_page.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/friends/same.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QLocale>

#include <algorithm>
#include <array>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

constexpr std::array MEASURES{Measure::Time, Measure::Distance, Measure::Lifted, Measure::Sessions, Measure::Self};
constexpr std::array WEEKS{1, 2, 4};
constexpr std::size_t TOP = 3;

QStringList measureNames() {
    QStringList all;
    for (const Measure each : MEASURES) all << nameText(each);
    return all;
}

int indexOf(Measure measure) { return static_cast<int>(std::ranges::find(MEASURES, measure) - MEASURES.begin()); }

/// A name, a number and how it compares with the best.
class BarRow : public QQuickItem {
public:
    BarRow(const Standing& standing, const QString& value, double part, QQuickItem* parent)
        : QQuickItem(parent),
          part_(part),
          name_(new Text(nameText(standing.who), type::text(17, QFont::DemiBold), standing.who.me ? colors::Ink : colors::Ink2, this)),
          value_(new Text(value, type::text(16, QFont::DemiBold), standing.who.me ? colors::Ink : colors::Ink2, this)),
          bar_(new RoundedRect(this)) {
        bar_->setRadius(4);
        bar_->setColor(standing.who.me ? colors::Ink : colors::Bar);
        speakWhole(this);
    }
    double place(double width) {
        value_->setPosition(QPointF(width - value_->implicitWidth(), 11));
        name_->setPosition(QPointF(0, 10));
        const double foot = name_->fit(value_->x() - 12, 2) + 17;
        const double top = type::scale() <= 1 ? 39 : foot;
        bar_->setPosition(QPointF(0, top));
        bar_->setSize(QSizeF(std::max(6.0, width * part_), 10));
        setSize(QSizeF(width, top + 19));
        return height();
    }

private:
    double part_;
    Text* name_;
    Text* value_;
    RoundedRect* bar_;
};

/// "1  Omar  23.4 km"
class PlaceRow : public QQuickItem {
public:
    PlaceRow(std::size_t place, const Standing& standing, const QString& value, QQuickItem* parent)
        : QQuickItem(parent),
          place_(new Text(QString::number(place), type::text(15), colors::Ink3, this)),
          name_(new Text(nameText(standing.who), type::text(16, standing.who.me ? QFont::DemiBold : QFont::Medium), standing.who.me ? colors::Ink : colors::Ink2, this)),
          value_(new Text(value, type::text(16, standing.who.me ? QFont::DemiBold : QFont::Medium), standing.who.me ? colors::Ink : colors::Ink2, this)) {
        speakWhole(this);
    }
    double place(double width) {
        const double high = type::high(30) * (type::scale() > 1.3 ? 1.1 : 1);
        const double left = 28 * type::sized(15) / 15;
        place_->setPosition(QPointF(0, (high - place_->implicitHeight()) / 2));
        value_->setPosition(QPointF(width - value_->implicitWidth(), (high - value_->implicitHeight()) / 2));
        name_->setPosition(QPointF(left, (high - name_->implicitHeight()) / 2));
        name_->setWidth(value_->x() - left - 12);
        setSize(QSizeF(width, high));
        return high;
    }

private:
    Text* place_;
    Text* name_;
    Text* value_;
};

}  // namespace

BoardPage::BoardPage(const Board& board, std::int64_t nowMs, QQuickItem* parent)
    : TabPage(Tab::Board, parent), measures_(new gym::Segments(measureNames(), column())) {
    connect(measures_, &gym::Segments::chosen, this, [this](int index) {
        const Measure measure = MEASURES[static_cast<std::size_t>(index)];
        if (measure != board_.measure) emit measured(measure);
    });
    show(board, nowMs);
}

void BoardPage::show(const Board& board, std::int64_t nowMs) {
    if (laid_ && board.measure == board_.measure && same(board.standings, board_.standings) && board.friends == board_.friends &&
        same(board.challenges, board_.challenges) && sameMinute(nowMs, nowMs_))
        return;
    laid_ = true;
    board_ = board;
    nowMs_ = nowMs;
    restart({measures_});
    QQuickItem* in = column();
    if (measures_->selected() != indexOf(board.measure)) measures_->select(indexOf(board.measure));
    add(measures_, 4, [this](double width) {
        measures_->setSize(QSizeF(width, 54));
        return 54.0;
    });
    if (board.measure == Measure::Self)
        say(QStringLiteral("Your active time against your own last four weeks. 100% is as much as usual, so anyone can win."),
            type::text(15), colors::Ink3, 12);
    double before = 10;
    const double most = board.standings.empty() ? 1 : std::max(1.0, board.standings.front().value);
    QStringList none;
    std::set<std::int64_t> seen;
    bool me = false;
    for (const Standing& each : board.standings) {
        if (each.value <= 0) continue;
        seen.insert(each.who.id);
        me = me || each.who.me;
        auto* row = new BarRow(each, valueText(board.measure, each.value), std::min(1.0, each.value / most), in);
        add(row, std::exchange(before, 0), [row](double width) { return row->place(width); });
    }
    if (!me) none << QStringLiteral("You");
    for (const Friend& each : board.friends)
        if (!each.me && !seen.contains(each.id)) none << each.name;
    if (seen.empty())
        say(QStringLiteral("Nobody has shared anything that counts here in the last seven days."), 16);
    else if (!none.empty())
        say(QStringLiteral("Nothing yet: %1").arg(none.join(QStringLiteral(", "))), type::text(15), colors::Ink3, 12);

    connect(headingWith(QStringLiteral("Challenges"), QStringLiteral("New"), 26), &Pressable::clicked, this, &BoardPage::newChallenge);
    if (board.challenges.empty()) say(QStringLiteral("None right now. Make one, and your friends can join."), type::text(15), colors::Ink3, 2);
    for (const Challenge& each : board.challenges) addChallenge(each);
    relay();
}

void BoardPage::addChallenge(const Challenge& challenge) {
    QQuickItem* in = column();
    const bool over = nowMs_ >= challenge.endMs;
    const bool first = challenge.id == board_.challenges.front().id;
    QString left = leftText(challenge, nowMs_);
    left[0] = left[0].toLower();
    auto* top = new QQuickItem(in);
    auto* name = new Words(challenge.title, type::text(17, QFont::DemiBold), colors::Ink, top);
    auto* detail = new Text(QStringLiteral("%1, %2").arg(nameText(challenge.measure), left),
                            type::text(14), colors::Ink3, top);
    speakWhole(top);
    Button* join = nullptr;
    if (!over && !challenge.joined) {
        join = new Button(QStringLiteral("Join"), Button::Kind::Neutral, top);
        connect(join, &Pressable::clicked, this, [this, id = challenge.id] { emit joined(id, true); });
        speakAbout(join, challenge.title);
    }
    auto* line = new RoundedRect(top);
    line->setColor(colors::Line);
    line->setVisible(!first);
    add(top, first ? 2 : 12, [=](double width) {
        double end = width;
        if (join) {
            join->setSize(QSizeF(76, touch::TARGET));
            join->setPosition(QPointF(width - 76, 14));
            end -= 76 + 12;
        }
        line->setSize(QSizeF(width, 1));
        name->setPosition(QPointF(0, 14));
        detail->setPosition(QPointF(0, 14 + name->wrap(end)));
        detail->fit(end);
        top->setSize(QSizeF(width, std::max(join ? 66.0 : 0.0, detail->y() + detail->implicitHeight() + 6)));
        return top->height();
    });
    const auto& all = challenge.standings;
    const bool whole = whole_.contains(challenge.id);
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!whole && i >= TOP && !all[i].who.me) continue;
        auto* row = new PlaceRow(i + 1, all[i], valueText(challenge.measure, all[i].value), in);
        add(row, 0, [row](double width) { return row->place(width); });
    }
    const auto mine = std::ranges::find_if(all, [](const Standing& each) { return each.who.me; }) - all.begin();
    const bool more = all.size() > TOP + (std::cmp_greater_equal(mine, TOP) && std::cmp_less(mine, all.size()) ? 1 : 0);
    // What can be done with it, in one quiet line.
    auto* keys = new QQuickItem(in);
    std::vector<Button*> made;
    TwiceButton* remove = nullptr;
    if (more) {
        made.push_back(new Button(whole ? QStringLiteral("Show fewer") : QStringLiteral("All %1").arg(all.size()), Button::Kind::Plain, keys));
        connect(made.back(), &Pressable::clicked, this, [this, id = challenge.id] {
            if (!whole_.erase(id)) whole_.insert(id);
            laid_ = false;
            show(Board(board_), nowMs_);
        });
    }
    if (!over && challenge.joined) {
        made.push_back(new Button(QStringLiteral("Leave"), Button::Kind::Plain, keys));
        connect(made.back(), &Pressable::clicked, this, [this, id = challenge.id] { emit joined(id, false); });
    }
    if (challenge.mine) {
        remove = new TwiceButton(QStringLiteral("Delete"), QStringLiteral("Tap again"), keys);
        connect(remove, &TwiceButton::confirmed, this, [this, id = challenge.id] { emit removed(id); });
    }
    for (Button* each : made) speakAbout(each, challenge.title);
    if (remove) speakAbout(remove, challenge.title);
    add(keys, 0, [keys, made, remove](double width) {
        double x = -12;
        for (Button* each : made) {
            each->setSize(QSizeF(each->implicitWidth(), touch::TARGET));
            each->setPosition(QPointF(x, 0));
            x += each->width() + 4;
        }
        if (remove) {
            remove->setSize(QSizeF(remove->implicitWidth(), touch::TARGET));
            remove->setPosition(QPointF(width - remove->width() + 12, 0));
        }
        keys->setSize(QSizeF(width, made.empty() && !remove ? 0 : touch::TARGET));
        return keys->height();
    });
}

ChallengeForm::ChallengeForm(QDate today, QQuickItem* parent)
    : StackPage(parent),
      today_(today),
      title_(new TextField(column())),
      measure_(new gym::Segments(measureNames(), column())),
      length_(new gym::Segments({QStringLiteral("1 week"), QStringLiteral("2 weeks"), QStringLiteral("4 weeks")}, column())),
      start_(new gym::Segments({QStringLiteral("Today"), QStringLiteral("Next Monday")}, column())),
      summary_(new Text(QString(), type::text(15), colors::Ink2, column())),
      make_(new Button(QStringLiteral("Start challenge"), Button::Kind::Primary, column())) {
    setBack(QStringLiteral("Friends"));
    const auto segments = [this](gym::Segments* made) {
        made->select(0);
        connect(made, &gym::Segments::chosen, this, &ChallengeForm::changed);
        add(made, 10, [made](double width) {
            made->setSize(QSizeF(width, 54));
            return 54.0;
        });
    };
    title(QStringLiteral("New challenge"));
    heading(QStringLiteral("What counts"), 20);
    segments(measure_);
    heading(QStringLiteral("How long"), 24);
    segments(length_);
    heading(QStringLiteral("Start"), 24);
    segments(start_);
    heading(QStringLiteral("Name"), 24);
    title_->setSearch(QStringLiteral("Name, if you like"));
    title_->setInputHints(Qt::ImhNoTextHandles | Qt::ImhNoEditMenu);
    connect(title_, &TextField::submitted, title_, &TextField::leave);
    addField(title_, 10);
    add(summary_, 20, [this](double width) {
        return summary_->fit(width);
    });
    button(make_, 12);
    connect(make_, &Pressable::clicked, this, [this] {
        title_->leave();
        const int days = 7 * WEEKS[static_cast<std::size_t>(length_->selected())];
        emit made(name(), MEASURES[static_cast<std::size_t>(measure_->selected())], start().startOfDay().toMSecsSinceEpoch(),
                  start().addDays(days).startOfDay().toMSecsSinceEpoch());
    });
    changed();
}

QDate ChallengeForm::start() const { return start_->selected() == 1 ? today_.addDays(8 - today_.dayOfWeek()) : today_; }

QString ChallengeForm::name() const {
    const QString typed = title_->text().simplified().left(60);
    if (!typed.isEmpty()) return typed;
    const int weeks = WEEKS[static_cast<std::size_t>(length_->selected())];
    return QStringLiteral("%1, %2").arg(nameText(MEASURES[static_cast<std::size_t>(measure_->selected())]),
                                        weeks == 1 ? QStringLiteral("1 week") : QStringLiteral("%1 weeks").arg(weeks));
}

void ChallengeForm::changed() {
    const QLocale english(QLocale::English);
    const QDate last = start().addDays(7 * WEEKS[static_cast<std::size_t>(length_->selected())] - 1);
    const QString format = QStringLiteral("dddd d MMMM");
    summary_->setText(QStringLiteral("Ends %1").arg(english.toString(last, format)));
    if (start_->selected() == 1)
        summary_->setText(QStringLiteral("%1 to %2").arg(english.toString(start(), format), english.toString(last, format)));
}

void ChallengeForm::setBusy(bool busy) {
    make_->setEnabled(!busy);
    make_->setOpacity(busy ? 0.5 : 1);
}

}  // namespace hermes::friends

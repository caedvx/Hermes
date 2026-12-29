// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/session_page.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/friends/same.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/map/map_item.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QLocale>

#include <algorithm>
#include <cmath>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

constexpr double HEADER = 52;
constexpr double STAGE = 320;
constexpr double FOOT = 72;
constexpr double SEND = 72;
/// What still fits over a keyboard.
constexpr int COMMENT = 300;

using Facts = std::vector<std::pair<QString, QString>>;

QString number(double value) { return QLocale(QLocale::English).toString(std::llround(value)); }

Facts factsOf(const SharedSession& session) {
    Facts facts;
    if (session.cardio) {
        if (session.meters >= 50) facts.emplace_back(kmText(session.meters).chopped(3), QStringLiteral("Kilometres"));
        facts.emplace_back(timeText(session.activeMs), QStringLiteral("Time"));
        const QString speed = speedText(session.sport, session.meters, session.activeMs);
        if (!speed.isEmpty())
            facts.emplace_back(speed.section(QLatin1Char(' '), 0, 0), session.sport == Sport::Ride ? QStringLiteral("Km/h") : QStringLiteral("Per km"));
        if (session.climbMeters >= 1) facts.emplace_back(number(session.climbMeters), QStringLiteral("Metres up"));
        return facts;
    }
    if (session.activeMs >= 60'000) facts.emplace_back(QString::number(session.activeMs / 60'000), QStringLiteral("min"));
    facts.emplace_back(QString::number(session.sets), session.sets == 1 ? QStringLiteral("set") : QStringLiteral("sets"));
    if (session.grams >= 1000) facts.emplace_back(number(static_cast<double>(session.grams) / 1000), QStringLiteral("kg lifted"));
    return facts;
}

QString titleOf(const SharedSession& session) {
    if (!session.title.isEmpty()) return session.title;
    return session.cardio ? nameText(session.sport) : QStringLiteral("Workout");
}

QString byline(const SharedSession& session, std::int64_t nowMs) {
    return QStringLiteral("%1, %2").arg(nameText(session.who), gym::inSentence(whenText(session.startMs + session.activeMs, nowMs)));
}

bool sameHead(const SharedSession& a, const SharedSession& b) {
    return a.title == b.title && a.sets == b.sets && a.grams == b.grams && a.activeMs == b.activeMs && a.muscles == b.muscles && a.who == b.who;
}

/// The figure at the left, what it did at the right.
class Stage : public QQuickItem {
public:
    Stage(const SharedSession& session, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent)
        : QQuickItem(parent),
          glow_(new Picture(this)),
          figure_(new gym::Figure(this)),
          title_(titleOf(session)),
          by_(new Text(byline(session, nowMs), type::text(15), colors::Ink2, this)) {
        glow_->setImage(gym::stageLight());
        figure_->setColours(coloursOf(session.muscles, look));
        double balance = 0;
        for (const auto& [muscle, sets] : session.muscles) balance += gym::seenFromBehind(muscle) ? sets : -sets;
        figure_->showBack(balance > 0, false);
        for (const auto& [value, unit] : factsOf(session))
            facts_.push_back({new Text(value, type::text(30, QFont::Bold), colors::Ink, this), new Text(unit, type::text(15), colors::Ink3, this)});
        for (const auto& [value, unit] : facts_) speakTogether({value, unit});
    }
    double place(double width) {
        glow_->setPosition(QPointF(-touch::GUTTER - width * 0.22, -12));
        glow_->setSize(QSizeF(width + 2 * touch::GUTTER, STAGE + 12));
        const double tall = STAGE - 16;
        figure_->setSize(QSizeF(gym::FIGURE_WIDE * tall / gym::FIGURE_HIGH, tall));
        figure_->setPosition(QPointF(width * 0.23 - figure_->width() / 2, 6));
        const double left = width * 0.5;
        if (width != width_) {
            width_ = width;
            delete words_;
            double size = type::sized(29);
            for (const QString& word : title_.split(QLatin1Char(' '))) size = std::min(size, gym::fitted(word, width - left, 29, 17));
            // Many words are set smaller, so the numbers under them stay on the stage.
            if (title_.size() > 24) size = std::min(size, type::sized(20));
            words_ = new Words(title_, type::exact(size, QFont::Bold), colors::Ink, this);
            words_->wrap(width - left);
            speakAsHeading(words_);
        }
        double y = 24;
        words_->setPosition(QPointF(left, y));
        y += words_->height() + 2;
        by_->setPosition(QPointF(left, y));
        y += by_->fit(width - left) + 12;
        for (const auto& [value, unit] : facts_) {
            value->setPosition(QPointF(left, y));
            value->setWidth(width - left);
            unit->fit(width - left);
            unit->setPosition(QPointF(left, y + value->implicitHeight() - 5));
            y += value->implicitHeight() + unit->implicitHeight() + 4;
        }
        setSize(QSizeF(width, std::max(STAGE, y)));
        return height();
    }

private:
    Picture* glow_;
    gym::Figure* figure_;
    QString title_;
    Words* words_ = nullptr;
    double width_ = 0;
    Text* by_;
    std::vector<std::pair<Text*, Text*>> facts_;
};

}  // namespace

SessionPage::SessionPage(const SharedSession& session, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent)
    : StackPage(parent),
      session_(session),
      look_(look),
      ground_(new RoundedRect(this)),
      edge_(new RoundedRect(this)),
      field_(new TextArea(QStringLiteral("Write a comment"), COMMENT, this)),
      send_(new Button(QStringLiteral("Send"), Button::Kind::Primary, this)) {
    setBack(QStringLiteral("Friends"));
    if (session.cardio && hasLine(session.route)) {
        map_ = new map::MapItem(this);
        map_->setZ(-2);
        map_->setStyle(colors::light() ? map::MapStyle::Day : map::MapStyle::Night);
        map_->setLines(session.route);
        map_->fit(QMarginsF(36, HEADER + 12, 36, 40));
        shade_ = new RoundedRect(this);
        shade_->setZ(-1);
        QColor solid = colors::Ground;
        QColor clear = colors::Ground;
        solid.setAlphaF(0.82F);
        clear.setAlphaF(0);
        shade_->setGradient(solid, clear);
        credit_ = new Text(QStringLiteral("© OpenStreetMap"), type::text(12), colors::Ink2, this);
    }
    ground_->setColor(colors::Ground);
    edge_->setColor(colors::Line);
    connect(field_, &TextArea::grown, this, [this] {
        fitFoot(width());
        setCovered(0);
    });
    connect(send_, &Pressable::clicked, this, &SessionPage::send);
    setFoot(FOOT);
    show(session, {}, false, nowMs);
}

void SessionPage::send() {
    const QString text = field_->text().trimmed();
    if (text.isEmpty()) return field_->focusField();
    field_->leave();
    field_->setText(QString());
    sent_ = true;
    emit commented(text);
}

void SessionPage::show(const SharedSession& session, const std::vector<Comment>& comments, bool waiting, std::int64_t nowMs) {
    if (laid_ && same(session, session_) && same(comments, comments_) && waiting == waiting_ && sameMinute(nowMs, nowMs_)) return;
    laid_ = true;
    waiting_ = waiting;
    nowMs_ = nowMs;
    if (stage_ && !sameHead(session, session_)) {
        restart();
        stage_ = nullptr;
    }
    session_ = session;
    restart({stage_});
    QQuickItem* in = column();
    if (session.cardio) {
        title(titleOf(session));
        say(byline(session, nowMs), type::text(15), colors::Ink2, 0);
        addFacts();
        addSplits();
    } else {
        if (!stage_) stage_ = new Stage(session, look_, nowMs, in);
        add(stage_, 0, [stage = static_cast<Stage*>(stage_)](double width) { return stage->place(width); });
        double before = 6;
        for (const SharedSession::Line& line : session.lines) {
            say(line.exercise, type::text(17, QFont::DemiBold), colors::Ink, before);
            say(QString(line.sets).replace(QStringLiteral(" · "), QStringLiteral("\n")), type::text(15), colors::Ink2, 0);
            before = 12;
        }
    }
    if (!session.note.isEmpty()) say(session.note, type::text(16), colors::Ink, 22);
    if (!session.cardio && !session.who.me && !session.lines.empty())
        connect(button(new Button(QStringLiteral("Copy this workout"), Button::Kind::Neutral, in), 22), &Pressable::clicked, this,
                &SessionPage::copied);
    if (waiting) say(QStringLiteral("Waiting for a connection. Friends see it as soon as there is one."), type::text(15), colors::Ink3, 18);
    addComments(comments);
    if (session.who.me)
        connect(button(new TwiceButton(QStringLiteral("Stop sharing"), QStringLiteral("Tap again, comments go too"), in), 18),
                &TwiceButton::confirmed, this, &SessionPage::unshared);
    else
        button(reportButton(0, QStringLiteral("Report session"), in), 18);
    relay();
    if (std::exchange(sent_, false)) scrollToEnd();
    comments_ = comments;
}

TwiceButton* SessionPage::reportButton(std::int64_t comment, const QString& label, QQuickItem* parent) {
    const bool done = reported_.contains(comment);
    auto* made = new TwiceButton(done ? QStringLiteral("Reported") : label, QStringLiteral("Tap again"), parent);
    made->setEnabled(!done);
    connect(made, &TwiceButton::confirmed, this, [this, comment] { emit reported(comment); });
    return made;
}

void SessionPage::setReported(std::int64_t comment) {
    reported_.insert(comment);
    laid_ = false;
    show(SharedSession(session_), std::vector(comments_), waiting_, nowMs_);
}

void SessionPage::addFacts() {
    auto* line = new QQuickItem(column());
    std::vector<std::pair<Text*, Text*>> all;
    for (const auto& [value, unit] : factsOf(session_))
        all.push_back({new Text(value, type::text(27, QFont::Bold), colors::Ink, line), new Text(unit, type::text(14), colors::Ink3, line)});
    for (const auto& [value, unit] : all) speakTogether({value, unit});
    add(line, 14, [line, all](double width) {
        constexpr double LEAST = 14;
        constexpr double SMALLEST = 22;
        const auto gaps = static_cast<double>(all.size() - 1);
        double size = 27;
        double taken = 0;
        while (true) {
            taken = 0;
            for (const auto& [value, unit] : all) {
                value->setFont(type::text(size, QFont::Bold));
                taken += std::max(value->implicitWidth(), unit->implicitWidth());
            }
            if (taken + LEAST * gaps <= width || size < SMALLEST) break;
            --size;
        }
        // The space between them is even, not their columns, so a long time does not crowd the next number.
        const double gap = gaps > 0 ? std::clamp((width - taken) / gaps, 6.0, 48.0) : 0;
        double x = 0;
        double high = 0;
        if (size < SMALLEST) {
            // Two and two on a narrow screen.
            for (std::size_t i = 0; i < all.size(); ++i) {
                const auto& [value, unit] = all[i];
                value->setFont(type::text(27, QFont::Bold));
                value->setPosition(QPointF(i % 2 ? width / 2 : 0, high));
                unit->setPosition(QPointF(value->x(), high + value->implicitHeight() - 1));
                if (i % 2 || i + 1 == all.size()) high = unit->y() + unit->implicitHeight() + (i + 1 < all.size() ? 10 : 0);
            }
            line->setSize(QSizeF(width, high));
            return high;
        }
        for (const auto& [value, unit] : all) {
            value->setPosition(QPointF(x, 0));
            unit->setPosition(QPointF(x, value->implicitHeight() - 1));
            x += std::max(value->implicitWidth(), unit->implicitWidth()) + gap;
            high = unit->y() + unit->implicitHeight();
        }
        line->setSize(QSizeF(width, high));
        return high;
    });
}

void SessionPage::addSplits() {
    const std::vector<std::int64_t>& km = session_.splits;
    if (km.empty()) return;
    heading(QStringLiteral("Every kilometre"), 26);
    // One kilometre alone is nobody's fastest.
    const auto fastest = std::max<std::int64_t>(1, std::ranges::min(km));
    const auto best = km.size() > 1 ? std::ranges::min_element(km) - km.begin() : -1;
    double before = 6;
    for (std::size_t i = 0; i < km.size(); ++i) {
        const bool top = std::cmp_equal(i, best);
        auto* line = new QQuickItem(column());
        auto* name = new Text(QString::number(i + 1), type::text(14), colors::Ink3, line);
        auto* bar = new RoundedRect(line);
        bar->setRadius(5);
        bar->setColor(top ? colors::Accent : colors::Bar);
        auto* time = new Text(timeText(km[i]), type::text(15, QFont::DemiBold), top ? colors::Ink : colors::Ink2, line);
        speakAs(name, QStringLiteral("Kilometre %1, %2%3").arg(i + 1).arg(time->text(), top ? QStringLiteral(", fastest") : QString()));
        hush(time);
        const double part = static_cast<double>(fastest) / static_cast<double>(std::max(fastest, km[i]));
        add(line, std::exchange(before, 0), [=](double width) {
            const double high = type::high(32);
            const double left = 38 * type::sized(14) / 14;
            const double right = 60 * type::sized(15) / 15;
            name->setPosition(QPointF(0, (high - name->implicitHeight()) / 2));
            bar->setPosition(QPointF(left, (high - 16) / 2));
            bar->setSize(QSizeF(std::max(10.0, (width - left - right) * part), 16));
            time->setPosition(QPointF(width - time->implicitWidth(), (high - time->implicitHeight()) / 2));
            line->setSize(QSizeF(width, high));
            return high;
        });
    }
}

void SessionPage::addComments(const std::vector<Comment>& comments) {
    auto* top = new QQuickItem(column());
    auto* words = new Text(comments.empty() ? QStringLiteral("No comments yet") : QStringLiteral("Comments"),
                           type::text(20, QFont::Bold), colors::Ink, top);
    speakAsHeading(words);
    auto* clap = new ClapKey(top);
    clap->show(session_.claps, session_.clapped, session_.who.me);
    connect(clap, &ClapKey::clapped, this, &SessionPage::clapped);
    add(top, 20, [=](double width) {
        clap->setSize(QSizeF(clap->implicitWidth(), touch::TARGET));
        clap->setPosition(QPointF(width - clap->width() + 8, 0));
        words->setPosition(QPointF(0, (touch::TARGET - words->implicitHeight()) / 2));
        words->setWidth(clap->isVisible() ? clap->x() - 8 : width);
        top->setSize(QSizeF(width, touch::TARGET));
        return touch::TARGET;
    });
    for (const Comment& each : comments) {
        auto* line = new QQuickItem(column());
        auto* who = new Text(nameText(each.who), type::text(15, QFont::DemiBold), colors::Ink, line);
        auto* when = new Text(whenText(each.atMs, nowMs_), type::text(14), colors::Ink3, line);
        auto* text = new Words(each.text, type::text(16), colors::Ink2, line);
        speakWhole(line);
        // One's own words, and everything under one's own session.
        std::vector<TwiceButton*> keys;
        if (each.who.me || session_.who.me) {
            auto* remove = new TwiceButton(QStringLiteral("Delete"), QStringLiteral("Tap again"), line);
            connect(remove, &TwiceButton::confirmed, this, [this, id = each.id] { emit commentRemoved(id); });
            keys.push_back(remove);
        }
        if (!each.who.me) keys.push_back(reportButton(each.id, QStringLiteral("Report"), line));
        for (TwiceButton* key : keys) speakAbout(key, QStringLiteral("comment by %1").arg(who->text()));
        add(line, 2, [=](double width) {
            double end = width;
            const double mid = touch::TARGET / 2;
            double right = width + 12;
            for (TwiceButton* key : keys) {
                key->setSize(QSizeF(key->implicitWidth(), touch::TARGET));
                key->setPosition(QPointF(right - key->width(), 0));
                right -= key->widest();
                end = right - 4;
            }
            who->setWidth(std::min(who->implicitWidth() + 1, std::max(30.0, end - when->implicitWidth() - 10)));
            who->setPosition(QPointF(0, mid - who->implicitHeight() / 2));
            when->setPosition(QPointF(who->width() + 10, mid - when->implicitHeight() / 2 + 0.5));
            text->setPosition(QPointF(0, mid + who->implicitHeight() / 2 + 1));
            line->setSize(QSizeF(width, text->y() + text->wrap(width) + 4));
            return line->height();
        });
    }
}

void SessionPage::setTyping(bool typing) {
    if (typing_ == typing) return;
    typing_ = typing;
    // The map makes room for what is being answered.
    geometryChange(QRectF(position(), size()), QRectF(position(), size()));
    if (typing) scrollToEnd();
}

void SessionPage::geometryChange(const QRectF& next, const QRectF& previous) {
    if (map_) {
        const double high = std::round(std::min(340.0, next.height() * 0.42));
        for (QQuickItem* each : {static_cast<QQuickItem*>(map_), static_cast<QQuickItem*>(shade_), static_cast<QQuickItem*>(credit_)})
            each->setVisible(!typing_);
        map_->setSize(QSizeF(next.width(), high));
        shade_->setSize(QSizeF(next.width(), HEADER + 24));
        credit_->setPosition(QPointF(next.width() - credit_->implicitWidth() - 12, high - credit_->implicitHeight() - 8));
        setPinned(typing_ ? 0 : high - HEADER + 14);
    }
    fitFoot(next.width());
    StackPage::geometryChange(next, previous);
}

void SessionPage::fitFoot(double width) {
    setFoot(field_->wrap(std::max(1.0, width - 2 * touch::GUTTER - SEND - 8)) + 16);
}

void SessionPage::placeFoot() {
    const double wide = columnWidth();
    if (wide <= 0) return;
    const double asks = field_->wrap(std::max(0.0, wide - SEND - 8));
    ground_->setPosition(QPointF(0, footTop()));
    ground_->setSize(QSizeF(width(), asks + 16));
    edge_->setPosition(ground_->position());
    edge_->setSize(QSizeF(width(), 1));
    field_->setPosition(QPointF(touch::GUTTER, footTop() + 8));
    field_->setSize(QSizeF(std::max(0.0, wide - SEND - 8), asks));
    send_->setPosition(QPointF(touch::GUTTER + wide - SEND, footTop() + 8 + asks - 56));
    send_->setSize(QSizeF(SEND, 56));
}

}  // namespace hermes::friends

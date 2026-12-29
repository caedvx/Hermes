// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/feed_page.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {
constexpr double HIGH = 92;
QFont headFont() { return type::text(17, QFont::DemiBold); }
}  // namespace

FeedRow::FeedRow(gym::FigureLook look, QQuickItem* parent)
    : Pressable(parent),
      look_(look),
      ground_(new RoundedRect(this)),
      line_(new RoundedRect(this)),
      thumb_(new Thumb(this)),
      head_(new Text(QString(), headFont(), colors::Ink, this)),
      facts_(new Text(QString(), type::text(15), colors::Ink2, this)),
      when_(new Text(QString(), type::text(14), colors::Ink3, this)),
      clap_(new ClapKey(this)) {
    ground_->setRadius(10);
    line_->setColor(colors::Line);
    connect(this, &Pressable::pressedChanged, this,
            [this](bool pressed) { ground_->setColor(pressed ? colors::white(0.06) : QColor(Qt::transparent)); });
    connect(clap_, &ClapKey::clapped, this, &FeedRow::clapped);
}

void FeedRow::show(const SharedSession& session, bool waiting, std::int64_t nowMs) {
    const bool same = drawn_ && session.cardio == session_.cardio && session.route == session_.route && session.muscles == session_.muscles;
    session_ = session;
    if (!std::exchange(drawn_, true) || !same)
        session.cardio ? thumb_->showRoute(session.route) : thumb_->showMuscles(session.muscles, look_);
    facts_->setText(factsText(session));
    QString when = waiting ? QStringLiteral("Waiting for a connection") : whenText(session.startMs + session.activeMs, nowMs);
    if (session.comments == 1) when += QStringLiteral(", 1 comment");
    if (session.comments > 1) when += QStringLiteral(", %1 comments").arg(session.comments);
    when_->setText(when);
    clap_->show(session.claps, session.clapped, session.who.me);
    place();
}

void FeedRow::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void FeedRow::place() {
    ground_->setPosition(QPointF(-10, 2));
    ground_->setSize(QSizeF(width() + 20, std::max(0.0, height() - 4)));
    line_->setPosition(QPointF(0, height() - 1));
    line_->setSize(QSizeF(width(), 1));
    thumb_->setPosition(QPointF(0, (height() - THUMB) / 2));
    clap_->setSize(QSizeF(clap_->implicitWidth(), touch::TARGET));
    clap_->setPosition(QPointF(width() - clap_->width() + 8, (height() - touch::TARGET) / 2));
    const double left = THUMB + 14;
    double y = (height() - write(width()) - 2) / 2;
    for (Text* each : {head_, facts_, when_}) {
        each->setPosition(QPointF(left, y));
        y += each->implicitHeight() + 1;
    }
}

/// Breaks the words for this width and returns how high they stand.
double FeedRow::write(double width) {
    const double wide = std::max(1.0, width - (clap_->isVisible() ? clap_->implicitWidth() - 8 : 0) - THUMB - 18);
    const QString name = nameText(session_.who);
    const QString deed = deedText(session_);
    head_->setText(type::scale() > 1 ? QStringLiteral("%1 %2").arg(name, deed) : headline(name, deed, headFont(), wide));
    double high = 0;
    for (Text* each : {head_, facts_, when_}) high += each->fit(wide);
    return high;
}

double FeedRow::tall(double width) { return type::scale() <= 1 ? HIGH : std::max(HIGH, write(width) + 24); }

FeedPage::FeedPage(const std::vector<Entry>& feed, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent)
    : TabPage(Tab::Feed, parent), look_(look) {
    show(feed, nowMs);
}

void FeedPage::show(const std::vector<Entry>& feed, std::int64_t nowMs) {
    // A row stays the same item as long as its session is there, so a finger on it is not lost to news.
    std::map<QString, FeedRow*> old;
    for (FeedRow* row : std::exchange(rows_, {})) old[row->uid()] = row;
    std::vector<QQuickItem*> kept;
    for (const Entry& each : feed) {
        FeedRow* row = nullptr;
        if (const auto found = old.find(each.session.uid); found != old.end()) {
            row = found->second;
            old.erase(found);
            kept.push_back(row);
        } else {
            row = new FeedRow(look_, column());
            connect(row, &Pressable::clicked, this, [this, uid = each.session.uid] { emit open(uid); });
            connect(row, &FeedRow::clapped, this, [this, uid = each.session.uid](bool on) { emit clapped(uid, on); });
        }
        row->show(each.session, each.waiting, nowMs);
        rows_.push_back(row);
    }
    restart(kept);
    for (FeedRow* row : rows_)
        add(row, 0, [row](double width) {
            row->setSize(QSizeF(width, row->tall(width)));
            return row->height();
        });
    if (rows_.empty()) {
        title(QStringLiteral("Nothing shared yet"), 0);
        say(QStringLiteral("Sessions you and your friends share show up here. Share one from its page in the history."), 10);
    }
    relay();
}

}  // namespace hermes::friends

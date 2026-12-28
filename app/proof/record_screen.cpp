// SPDX-License-Identifier: AGPL-3.0-or-later
#include "record_screen.hpp"

#include "hermes/recorder.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>

#include <cstdlib>
#include <span>

namespace hermes::proof {

using namespace hermes::ui;

namespace {

QString clockText(std::int64_t ms) {
    const auto seconds = ms / 1000;
    const auto two = [](std::int64_t n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    if (seconds < 3600) return QStringLiteral("%1:%2").arg(seconds / 60).arg(two(seconds % 60));
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(two(seconds / 60 % 60), two(seconds % 60));
}

QString titleFor(const Recorder& recorder) {
    switch (recorder.state()) {
        case LocationState::Denied: return QStringLiteral("Location is off for Hermes");
        case LocationState::Approximate: return QStringLiteral("Hermes needs precise location to draw your route");
        case LocationState::ServicesOff: return QStringLiteral("Location is switched off on this phone");
        case LocationState::Starting: return QStringLiteral("Asking for your location");
        case LocationState::Recording: return QStringLiteral("Recording");
        case LocationState::Stopped: break;
    }
    return recorder.interrupted() ? QStringLiteral("A recording was cut off") : QStringLiteral("Ready");
}

}  // namespace

QString progressText(const TrackReport& report) {
    return QStringLiteral("%1, %2 km").arg(clockText(report.durationMs)).arg(report.meters / 1000, 0, 'f', 2);
}

RecordScreen::RecordScreen(Recorder& recorder, QQuickItem* parent)
    : QQuickItem(parent),
      recorder_(recorder),
      title_(new Text({}, type::text(17, QFont::DemiBold), colors::Ink2, this)),
      titleRest_(new Text({}, type::text(17, QFont::DemiBold), colors::Ink2, this)),
      distance_(new Text({}, type::text(88, QFont::Bold), colors::Ink, this)),
      unit_(new Text(QStringLiteral("km"), type::text(22, QFont::DemiBold), colors::Ink3, this)),
      start_(new Button(QStringLiteral("Start"), Button::Kind::Primary, this)),
      resume_(new Button(QStringLiteral("Continue"), Button::Kind::Primary, this)),
      settings_(new Button(QStringLiteral("Open settings"), Button::Kind::Primary, this)),
      retry_(new Button(QStringLiteral("Try again"), Button::Kind::Neutral, this)),
      finish_(new Button(QStringLiteral("Finish"), Button::Kind::Neutral, this)),
      crash_(new Button(QStringLiteral("Crash now"), Button::Kind::Neutral, this)) {
    const std::array names{"Time", "Longest gap", "Gaps over 10 s", "Points"};
    for (std::size_t i = 0; i < facts_.size(); ++i)
        facts_[i] = {new Text(QLatin1StringView(names[i]), type::text(16), colors::Ink3, this),
                     new Text({}, type::text(20, QFont::DemiBold), colors::Ink, this)};
    connect(start_, &Pressable::clicked, this, [this] { recorder_.start(); });
    connect(retry_, &Pressable::clicked, this, [this] { recorder_.start(); });
    connect(resume_, &Pressable::clicked, this, [this] { recorder_.resume(); });
    connect(finish_, &Pressable::clicked, this, [this] { recorder_.finish(); });
    connect(settings_, &Pressable::clicked, this, &RecordScreen::openSettings);
    connect(crash_, &Pressable::clicked, this, [] { std::abort(); });
    connect(&recorder_, &Recorder::changed, this, &RecordScreen::refresh);
    refresh();
}

QString RecordScreen::title() const { return message_; }

bool RecordScreen::offersSettings() const {
    return recorder_.state() == LocationState::Denied || recorder_.state() == LocationState::Approximate;
}

bool RecordScreen::offersFinish() const {
    const LocationState state = recorder_.state();
    return recorder_.active() || recorder_.interrupted() || state == LocationState::Starting ||
           state == LocationState::ServicesOff;
}

void RecordScreen::refresh() {
    message_ = titleFor(recorder_);
    const TrackReport report = recorder_.report();
    distance_->setText(QString::number(report.meters / 1000, 'f', 2));
    facts_[0].value->setText(clockText(report.durationMs));
    facts_[1].value->setText(QStringLiteral("%1 s").arg(static_cast<double>(report.longestGapMs) / 1000, 0, 'f', 1));
    facts_[2].value->setText(QString::number(report.gapsOver10s));
    facts_[3].value->setText(QString::number(report.fixes));

    const bool idle = recorder_.state() == LocationState::Stopped;
    const bool cutOff = recorder_.interrupted();
    settings_->setVisible(offersSettings());
    retry_->setVisible(offersSettings());
    resume_->setVisible(cutOff && idle);
    start_->setVisible(!recorder_.active() && !cutOff && idle);
    finish_->setVisible(offersFinish());
    crash_->setVisible(recorder_.active() && recorder_.state() == LocationState::Recording);
    place();
}

void RecordScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void RecordScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    // While the page is hidden its buttons count as hidden too, so place() leaves them where they were.
    if (change == ItemVisibleHasChanged && data.boolValue) refresh();
}

void RecordScreen::placeTitle(double left, double width) {
    const QFontMetricsF metrics(type::text(17, QFont::DemiBold));
    qsizetype cut = message_.size();
    while (cut > 0 && metrics.horizontalAdvance(message_.left(cut)) > width) cut = message_.lastIndexOf(u' ', cut - 1);
    if (cut <= 0) cut = message_.size();
    title_->setText(message_.left(cut));
    titleRest_->setText(message_.mid(cut).trimmed());
    title_->setPosition(QPointF(left, titleRest_->text().isEmpty() ? 28 : 16));
    titleRest_->setPosition(QPointF(left, 16 + title_->implicitHeight()));
}

void RecordScreen::place() {
    const double left = touch::GUTTER;
    const double right = width() - touch::GUTTER;
    placeTitle(left, right - left);
    distance_->setPosition(QPointF(left - 4, 60));
    unit_->setPosition(QPointF(left + distance_->implicitWidth() + 4,
                               60 + distance_->implicitHeight() * 0.78 - unit_->implicitHeight() * 0.78));
    double y = 60 + distance_->implicitHeight() + 24;
    for (const Fact& fact : facts_) {
        fact.name->setPosition(QPointF(left, y + (44 - fact.name->implicitHeight()) / 2));
        fact.value->setPosition(
            QPointF(right - fact.value->implicitWidth(), y + (44 - fact.value->implicitHeight()) / 2));
        y += 44;
    }

    std::vector<Button*> shown;
    for (Button* button : {start_, resume_, settings_, retry_, finish_, crash_})
        if (button->isVisible()) shown.push_back(button);
    const auto row = [&](std::span<Button* const> buttons, double y) {
        const double count = static_cast<double>(buttons.size());
        const double each = (right - left - 12 * (count - 1)) / count;
        double x = left;
        for (Button* button : buttons) {
            button->setPosition(QPointF(x, y));
            button->setSize(QSizeF(each, 56));
            x += each + 12;
        }
    };
    const std::span<Button* const> all(shown);
    const double bottom = height() - 56 - 20;
    // Three words do not fit beside each other; the first gets its own row.
    if (all.size() > 2) {
        row(all.first(1), bottom - 56 - 12);
        row(all.subspan(1), bottom);
    } else if (!all.empty()) {
        row(all, bottom);
    }
}

}  // namespace hermes::proof

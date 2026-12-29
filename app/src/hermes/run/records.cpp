// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/records.hpp"

#include "hermes/effort.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <ranges>
#include <utility>

namespace hermes::run {

namespace {

using Bests = std::vector<std::optional<std::int64_t>>;

constexpr int THUMB_PX = 52 * 3;
constexpr std::size_t THUMB_POINTS = 150;
/// Between two recordings, so touches and frames come first.
constexpr int BREATH_MS = 12;

/// What a list wants to know of a recording without reading it again. Its points never change once it is finished.
struct Known {
    Bests bests;
    std::vector<std::vector<Fix>> lines;
    QImage thumb;
    bool light = false;
};

std::map<QString, Known>& known() {
    static std::map<QString, Known> all;
    return all;
}

/// The sport decides which points count, so it is part of the name.
QString keyOf(const Recording& run) {
    return QStringLiteral("%1 %2 %3 %4 %5").arg(run.uid).arg(run.id).arg(run.startMs).arg(static_cast<int>(run.sport)).arg(run.autoPause);
}

Known study(const Course& course) {
    Known k;
    for (const Effort& each : efforts()) k.bests.push_back(bestOver(course, each.meters));
    k.lines = simplified(course.lines, THUMB_POINTS);
    return k;
}

const Known& knownOf(const Recording& run, const Course& course) {
    const QString key = keyOf(run);
    const auto found = known().find(key);
    return found != known().end() ? found->second : known().emplace(key, study(course)).first->second;
}

class Reader : public QObject {
public:
    Reader(FixStore& store, std::vector<Recording> left, QObject* context, std::function<void()> done)
        : QObject(context), store_(store), left_(std::move(left)), done_(std::move(done)) {
        next();
    }

private:
    void next() {
        while (!left_.empty() && known().contains(keyOf(left_.back()))) left_.pop_back();
        if (left_.empty()) {
            deleteLater();
            return done_();
        }
        QTimer::singleShot(BREATH_MS, this, [this] {
            const Recording run = left_.back();
            left_.pop_back();
            // The database belongs to this thread; the sums do not.
            QThreadPool::globalInstance()->start([run, fixes = store_.fixes(run.id), pauses = store_.pauses(run.id), self = QPointer<Reader>(this)] {
                Known k = study(hermes::course(fixes, pauses, run.sport, run.autoPause));
                QMetaObject::invokeMethod(qApp, [key = keyOf(run), k = std::move(k), self] {
                    known().try_emplace(key, k);
                    if (self) self->next();
                }, Qt::QueuedConnection);
            });
        });
    }

    FixStore& store_;
    /// Newest last.
    std::vector<Recording> left_;
    std::function<void()> done_;
};

}  // namespace

const std::vector<Effort>& efforts() {
    static const std::vector<Effort> all{{1000, "1 km"}, {5000, "5 km"}, {10'000, "10 km"}, {21'097.5, "Half marathon"}, {42'195, "Marathon"}};
    return all;
}

Course courseOf(FixStore& store, const Recording& run) {
    return hermes::course(store.fixes(run.id), store.pauses(run.id), run.sport, run.autoPause);
}

Bests bestsOf(const Recording& run, const Course& course) { return knownOf(run, course).bests; }

Records records(FixStore& store, Sport sport) {
    Records all{.fastest = std::vector<std::optional<Record>>(efforts().size())};
    std::vector<Recording> runs = store.finished();
    // Oldest first: the one who did it first keeps it.
    for (const Recording& run : runs | std::views::reverse) {
        if (run.sport != sport) continue;
        const QString day = gymDay(QDateTime::fromMSecsSinceEpoch(run.startMs));
        const auto most = [&](std::optional<Record>& best, double value) {
            if (value > (best ? best->value : 0)) best = {value, run.id, day};
        };
        const TrackReport total = store.summary(run.id);
        most(all.farthest, total.meters);
        most(all.longest, static_cast<double>(total.movingMs));
        most(all.mostClimb, total.climbMeters);
        if (total.meters < efforts().front().meters) continue;
        const auto found = known().find(keyOf(run));
        if (found == known().end()) {
            all.complete = false;
            continue;
        }
        for (std::size_t i = 0; i < efforts().size(); ++i)
            if (const auto ms = found->second.bests[i]; ms && (!all.fastest[i] || static_cast<double>(*ms) < all.fastest[i]->value))
                all.fastest[i] = {static_cast<double>(*ms), run.id, day};
    }
    return all;
}

std::vector<bool> held(FixStore& store, const Recording& run) {
    std::vector<bool> mine(efforts().size());
    const Records best = records(store, run.sport);
    if (!best.complete) return mine;
    std::vector<int> count(efforts().size());
    for (const Recording& each : store.finished()) {
        const auto found = known().find(keyOf(each));
        if (each.sport != run.sport || found == known().end()) continue;
        for (std::size_t i = 0; i < count.size(); ++i) count[i] += found->second.bests[i].has_value();
    }
    for (std::size_t i = 0; i < mine.size(); ++i) mine[i] = count[i] > 1 && best.fastest[i] && best.fastest[i]->recording == run.id;
    return mine;
}

void whenKnown(FixStore& store, QObject* context, std::function<void()> done) {
    std::vector<Recording> left = store.finished();
    std::erase_if(left, [](const Recording& run) { return known().contains(keyOf(run)); });
    if (left.empty()) return done();
    std::ranges::reverse(left);
    new Reader(store, std::move(left), context, std::move(done));
}

QImage thumbOf(FixStore& store, const Recording& run, bool wait) {
    auto found = known().find(keyOf(run));
    if (found == known().end()) {
        if (!wait) return {};
        knownOf(run, courseOf(store, run));
        found = known().find(keyOf(run));
    }
    Known& k = found->second;
    if (k.thumb.isNull() || k.light != ui::colors::light()) {
        k.thumb = routeThumb(k.lines, THUMB_PX);
        k.light = ui::colors::light();
    }
    return k.thumb;
}

QImage routeThumb(const std::vector<std::vector<Fix>>& lines, int side) {
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath frame;
    frame.addRoundedRect(QRectF(0, 0, side, side), side * 12 / 52.0, side * 12 / 52.0);
    painter.fillPath(frame, ui::colors::Tile);

    QPainterPath route;
    // One degree east is shorter than one north away from the equator.
    double squeeze = 0;
    for (const std::vector<Fix>& line : lines) {
        if (line.size() < 2) continue;
        if (squeeze <= 0) squeeze = std::cos(line.front().lat * std::numbers::pi / 180);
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
    painter.setPen(QPen(ui::colors::AccentMark, side / 17.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(fit.map(route));
    return out;
}

}  // namespace hermes::run

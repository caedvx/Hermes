// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/pieces.hpp"

#include "hermes/friends/words.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

constexpr int FORGET_MS = 4000;
constexpr int SHARP = 3;
constexpr std::size_t KEPT = 60;

/// Calls back with the figure painted in these colours, at once when it was painted before.
void paintThumb(const gym::FigureColours& colours, QObject* asker, std::function<void(const QImage&)> done) {
    using Key = std::tuple<std::map<Muscle, double>, gym::FigureLook, bool>;
    struct Asked {
        QPointer<QObject> asker;
        std::function<void(const QImage&)> done;
    };
    static std::map<Key, QImage> painted;
    static std::map<Key, std::vector<Asked>> waiting;
    const Key key(colours.sets, colours.look, colours.paint.light);
    if (const auto found = painted.find(key); found != painted.end()) return done(found->second);
    std::vector<Asked>& all = waiting[key];
    all.push_back({asker, std::move(done)});
    if (all.size() > 1) return;
    QThreadPool::globalInstance()->start([key, colours] {
        QImage image = gym::figureThumb(colours, static_cast<int>(THUMB) * SHARP);
        QMetaObject::invokeMethod(qApp, [key, image = std::move(image)] {
            if (painted.size() >= KEPT) painted.clear();
            painted[key] = image;
            const std::vector<Asked> asked = std::exchange(waiting[key], {});
            waiting.erase(key);
            for (const Asked& each : asked)
                if (each.asker) each.done(image);
        }, Qt::QueuedConnection);
    });
}

}  // namespace

TwiceButton::TwiceButton(const QString& label, const QString& again, QQuickItem* parent)
    : Button(label, Kind::Plain, parent), first_(label), again_(again), forget_(new QTimer(this)) {
    widest_ = implicitWidth();
    setLabel(again_);
    widest_ = std::max(widest_, implicitWidth());
    setLabel(first_);
    forget_->setSingleShot(true);
    connect(forget_, &QTimer::timeout, this, [this] {
        asked_ = false;
        say(first_);
    });
    connect(this, &Pressable::clicked, this, [this] {
        if (std::exchange(asked_, !asked_)) {
            forget_->stop();
            say(first_);
            emit confirmed();
            return;
        }
        say(again_);
        forget_->start(FORGET_MS);
    });
}

void TwiceButton::say(const QString& text) {
    setLabel(text);
    if (width() <= 0) return;
    const double wide = parentItem() ? std::min(parentItem()->width() + 24, implicitWidth()) : implicitWidth();
    setX(x() + (width() - wide) * kept_);
    setWidth(wide);
}

ClapKey::ClapKey(QQuickItem* parent)
    : Pressable(parent),
      ground_(new RoundedRect(this)),
      sign_(new gym::Glyph(gym::Sign::Clap, 20, colors::Ink3, this)),
      count_(new Text(QString(), type::text(16, QFont::DemiBold), colors::Ink3, this)) {
    ground_->setRadius(12);
    setImplicitSize(56, touch::TARGET);
    connect(this, &Pressable::pressedChanged, this,
            [this](bool pressed) { ground_->setColor(pressed ? colors::white(0.08) : QColor(Qt::transparent)); });
    connect(this, &Pressable::clicked, this, [this] { emit clapped(!on_); });
    speak(this, [this] {
        const QString count = count_->text();
        const QString claps = count.isEmpty() ? QString() : count == QStringLiteral("1") ? QStringLiteral("1 clap") : QStringLiteral("%1 claps").arg(count);
        if (!isEnabled()) return Speech{.name = claps};
        return Speech{.name = claps.isEmpty() ? QStringLiteral("Clap") : QStringLiteral("Clap, %1").arg(claps),
                      .role = QAccessible::CheckBox,
                      .on = on_,
                      .press = [this] { emit clicked(); }};
    });
}

void ClapKey::show(int claps, bool clapped, bool mine) {
    on_ = clapped;
    count_->setText(claps > 0 ? QString::number(claps) : QString());
    count_->setColor(clapped ? colors::Ink : colors::Ink3);
    sign_->setColor(clapped ? colors::Ink : colors::Ink3);
    // Nobody claps for himself; he sees who did.
    setEnabled(!mine);
    setVisible(!mine || claps > 0);
    setImplicitWidth(std::max(56.0, 20 + 7 + count_->implicitWidth() + 16));
    place();
}

void ClapKey::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void ClapKey::place() {
    ground_->setSize(size());
    const double both = sign_->width() + (count_->text().isEmpty() ? 0 : 7 + count_->implicitWidth());
    // The numbers of a list end in one line.
    double x = width() - 8 - both;
    sign_->setPosition(QPointF(x, (height() - sign_->height()) / 2));
    x += sign_->width() + 7;
    count_->setPosition(QPointF(x, (height() - count_->implicitHeight()) / 2));
}

Thumb::Thumb(QQuickItem* parent)
    : QQuickItem(parent), ground_(new RoundedRect(this)), picture_(new Picture(this)), frame_(new RoundedRect(this)) {
    setSize(QSizeF(THUMB, THUMB));
    for (RoundedRect* each : {ground_, frame_}) {
        each->setRadius(14);
        each->setSize(size());
    }
    ground_->setColor(colors::Tile);
    frame_->setBorder(colors::Edge, 1);
    picture_->setSize(size());
    hush(this);
}

void Thumb::blank() {
    ++edition_;
    picture_->setImage({});
    delete std::exchange(words_, nullptr);
}

void Thumb::showRoute(const Lines& route) {
    blank();
    if (!hasLine(route)) return showSign(gym::Sign::Route);
    picture_->setImage(routeImage(route, static_cast<int>(THUMB) * SHARP));
}

void Thumb::showMuscles(const std::map<Muscle, double>& muscles, gym::FigureLook look) {
    blank();
    paintThumb(coloursOf(muscles, look), this, [this, edition = edition_](const QImage& image) {
        if (edition == edition_) picture_->setImage(image);
    });
}

void Thumb::showWords(const QString& big, const QString& small) {
    blank();
    words_ = new QQuickItem(this);
    // A picture, so its words keep the size that fits it.
    auto* first = new Text(big, type::exact(std::min(22.0, gym::fitted(big, THUMB - 12, 22, 13)), QFont::Bold), colors::Ink, words_);
    auto* second = new Text(small, type::exact(13), colors::Ink3, words_);
    const double top = (THUMB - first->implicitHeight() - second->implicitHeight() + 3) / 2;
    first->setPosition(QPointF((THUMB - first->implicitWidth()) / 2, top));
    second->setPosition(QPointF((THUMB - second->implicitWidth()) / 2, top + first->implicitHeight() - 3));
}

void Thumb::showSign(gym::Sign sign) {
    blank();
    words_ = new QQuickItem(this);
    auto* glyph = new gym::Glyph(sign, 22, colors::Ink3, words_);
    glyph->setPosition(QPointF((THUMB - 22) / 2, (THUMB - 22) / 2));
}

bool hasLine(const Lines& route) {
    return std::ranges::any_of(route, [](const std::vector<Fix>& line) { return line.size() > 1; });
}

QImage routeImage(const Lines& route, int side) {
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (!hasLine(route)) return out;
    const Fix& first = std::ranges::find_if(route, [](const std::vector<Fix>& line) { return line.size() > 1; })->front();
    // One degree east is shorter than one north away from the equator.
    const double squeeze = std::cos(first.lat * std::numbers::pi / 180);
    QPainterPath path;
    for (const std::vector<Fix>& line : route) {
        if (line.size() < 2) continue;
        path.moveTo(line.front().lon * squeeze, -line.front().lat);
        for (const Fix& fix : line) path.lineTo(fix.lon * squeeze, -fix.lat);
    }
    const QRectF box = path.boundingRect();
    const double most = std::max(box.width(), box.height());
    if (most <= 0) return out;
    QTransform fit;
    fit.translate(side / 2.0, side / 2.0);
    fit.scale(side * 0.62 / most, side * 0.62 / most);
    fit.translate(-box.center().x(), -box.center().y());
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(colors::AccentMark, side / 20.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(fit.map(path));
    return out;
}

gym::FigureColours coloursOf(const std::map<Muscle, double>& muscles, gym::FigureLook look) {
    double most = 0;
    for (const auto& [muscle, sets] : muscles) most = std::max(most, sets);
    gym::FigureColours colours{{}, look};
    for (const auto& [muscle, sets] : muscles)
        if (sets > 0) colours.sets[muscle] = 10 * sets / most;
    return colours;
}

std::map<Muscle, double> musclesOf(const std::vector<PlannedExercise>& exercises) {
    std::map<Muscle, double> all;
    for (const PlannedExercise& each : exercises) {
        const std::string name = each.name.toStdString();
        const LibraryExercise* known = findExercise(name);
        for (const Muscle muscle : known ? known->main : likelyMuscles(name)) all[muscle] += each.sets;
    }
    return all;
}

Words::Words(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent)
    : Paragraph(breakable(text), font, color, parent) {}

}  // namespace hermes::friends

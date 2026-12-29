// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/settings_page.hpp"

#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/site.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/toggle.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double CARD = 226;
constexpr double LINE = 56;
constexpr double CHOICE = 54;
constexpr std::array CUTS{0, 200, 500, 1000};
}  // namespace

/// One look of the figure to pick, shown as itself.
class LookCard : public Pressable {
public:
    LookCard(const QString& name, FigureLook look, QQuickItem* parent)
        : Pressable(parent),
          look(look),
          ground_(new RoundedRect(this)),
          window_(new QQuickItem(this)),
          figure_(new Figure(window_)),
          foot_(new RoundedRect(this)),
          rim_(new RoundedRect(this)),
          name_(new Text(name, type::text(16, QFont::DemiBold), colors::Ink, this)),
          check_(new Glyph(Sign::Check, 18, colors::Ink, this)) {
        ground_->setRadius(16);
        ground_->setGradient(colors::Raised, colors::Panel);
        window_->setClip(true);
        figure_->setTurnable(false);
        figure_->setColours({{{Muscle::Chest, 8}, {Muscle::FrontDelts, 6}, {Muscle::SideDelts, 5}, {Muscle::Abs, 3}}, look});
        foot_->setGradient(QColor(colors::Panel.red(), colors::Panel.green(), colors::Panel.blue(), 0), colors::Panel);
        rim_->setRadius(16);
        setOn(false);
        hush(figure_);
        speak(this, [this] {
            return Speech{.name = name_->text(), .role = QAccessible::RadioButton, .on = check_->isVisible(), .press = [this] { emit clicked(); }};
        });
    }
    void setOn(bool on) {
        rim_->setBorder(on ? colors::Ink : colors::Line, on ? 2 : 1);
        check_->setVisible(on);
        name_->setColor(on ? colors::Ink : colors::Ink2);
    }
    const FigureLook look;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        ground_->setSize(next.size());
        rim_->setSize(next.size());
        window_->setSize(QSizeF(next.width(), next.height() - 2));
        const double wide = next.width() * 0.72;
        figure_->setSize(QSizeF(wide, wide * FIGURE_HIGH / FIGURE_WIDE));
        figure_->setPosition(QPointF((next.width() - wide) / 2, 14));
        foot_->setRadius(15);
        foot_->setPosition(QPointF(1, next.height() - 101));
        foot_->setSize(QSizeF(next.width() - 2, 100));
        name_->setPosition(QPointF(14, next.height() - 13 - name_->implicitHeight()));
        name_->setWidth(next.width() - 52);
        check_->setPosition(QPointF(next.width() - 34, next.height() - 34));
    }

private:
    RoundedRect* ground_;
    QQuickItem* window_;
    Figure* figure_;
    RoundedRect* foot_;
    RoundedRect* rim_;
    Text* name_;
    Glyph* check_;
};

Text* SettingsPage::heading(const QString& label) {
    auto* made = new Text(label, type::text(20, QFont::Bold), colors::Ink, column());
    speakAsHeading(made);
    return made;
}

Text* SettingsPage::label(const QString& text) { return new Text(text, type::text(17), colors::Ink, column()); }

SettingsPage::SettingsPage(GymStore& store, RestTimer& rest, const QString& account, QQuickItem* parent) : Page(parent) {
    setBack(QStringLiteral("Today"));
    QQuickItem* in = column();
    title_ = new Text(QStringLiteral("Settings"), type::text(29, QFont::Bold), colors::Ink, in);
    speakAsHeading(title_);
    figure_ = heading(QStringLiteral("Muscle figure"));
    looks_ = {new LookCard(QStringLiteral("Sculpted"), FigureLook::Sculpted, in),
              new LookCard(QStringLiteral("Flat"), FigureLook::Flat, in)};
    const auto mark = [this](FigureLook look) {
        for (LookCard* card : looks_) card->setOn(card->look == look);
    };
    mark(figureLook(store));
    for (LookCard* card : looks_)
        connect(card, &Pressable::clicked, this, [&store, card, mark] {
            setFigureLook(store, card->look);
            mark(card->look);
        });

    gym_ = heading(QStringLiteral("Gym"));
    unitLabel_ = label(QStringLiteral("Weights in"));
    unit_ = new Segments({QStringLiteral("kg"), QStringLiteral("lb")}, in);
    unit_->select(unit() == Unit::Pounds ? 1 : 0);
    connect(unit_, &Segments::chosen, this, [&store](int index) { useUnit(store, index == 1 ? Unit::Pounds : Unit::Kilograms); });
    restLabel_ = label(QStringLiteral("Rest between sets"));
    rest_ = new Text(clock(rest.length()), type::text(18, QFont::Bold), colors::Ink, in);
    less_ = new Key(Sign::Minus, true, in);
    more_ = new Key(Sign::Plus, true, in);
    speakTogether({restLabel_, rest_}, QStringLiteral(", "));
    speakAbout(less_, QStringLiteral("rest between sets"));
    speakAbout(more_, QStringLiteral("rest between sets"));
    for (Key* key : {less_, more_}) {
        key->setBare();
        connect(key, &Key::struck, this, [this, &rest, by = key == less_ ? -RestTimer::STEP : RestTimer::STEP] {
            rest.adjust(by);
            rest_->setText(clock(rest.length()));
            relay();
        });
    }
    for (const GymWorkout& gone : store.removedWorkouts()) {
        auto* row = new Row(QStringLiteral("Bring back %1").arg(gone.name), QString(), QString(), in);
        row->setChevron();
        connect(row, &Pressable::clicked, this, [this, &store, id = gone.id] {
            store.restoreWorkout(id);
            emit openWorkout(id);
        });
        removed_.push_back(row);
    }
    if (!removed_.empty()) removed_.back()->setHairline(false);

    cardio_ = heading(QStringLiteral("Runs and rides"));
    pause_ = new Toggle(QStringLiteral("Pause automatically"), store.setting("auto_pause", 1) != 0, in);
    pauseHint_ = new Paragraph(QStringLiteral("The clock stops while you stand still."), type::text(14), colors::Ink3, in);
    connect(pause_, &Toggle::switched, this, [&store](bool on) { store.set("auto_pause", on ? 1 : 0); });

    data_ = heading(QStringLiteral("Your data"));
    import_ = new Row(QStringLiteral("Import runs"), QStringLiteral("GPX or FIT files, or a zip of them"), QString(), in);
    export_ = new Row(QStringLiteral("Export everything"), QStringLiteral("The file shows where you live"), QString(), in);
    save_ = new Row(QStringLiteral("Back up now"), QString(), QString(), in);
    restore_ = new Row(QStringLiteral("Restore a backup"), QString(), QString(), in);
    connect(import_, &Pressable::clicked, this, &SettingsPage::importRuns);
    connect(export_, &Pressable::clicked, this, &SettingsPage::exportAll);
    connect(save_, &Pressable::clicked, this, &SettingsPage::backUp);
    connect(restore_, &Pressable::clicked, this, &SettingsPage::restore);
    for (Row* each : {import_, export_, save_, restore_}) each->setChevron();
    restore_->setHairline(false);
    account_ = heading(QStringLiteral("Account"));
    premium_ = new Row(QStringLiteral("Premium"), QString(), account, in);
    premium_->setChevron();
    premium_->setHairline(false);
    connect(premium_, &Pressable::clicked, this, &SettingsPage::openAccount);
    ai_ = new Toggle(QStringLiteral("Let an AI read my gym log"), store.setting("ai_allowed", 0) != 0, in);
    aiHint_ = new Paragraph(QStringLiteral("Only when you ask it something. Off, nothing goes to OpenAI."), type::text(14), colors::Ink3, in);
    connect(ai_, &Toggle::switched, this, [&store](bool on) { store.set("ai_allowed", on ? 1 : 0); });
    about_ = heading(QStringLiteral("About"));
    for (const auto& [name, page] : {std::pair{"Privacy policy", "privacy"}, std::pair{"Terms", "terms"}, std::pair{"Licences and source code", "licences"}}) {
        auto* row = new Row(QLatin1StringView(name), QString(), QString(), in);
        row->setChevron();
        connect(row, &Pressable::clicked, this, [page] { openSite(QLatin1StringView(page)); });
        pages_.push_back(row);
    }
    pages_.back()->setHairline(false);
    credits_ = new Paragraph(
        QStringLiteral("The muscle figure is changed from Écorché (github.com/Charleeh/ecorche), CC BY-SA 4.0. It is based on "
                       "BodyParts3D, © The Database Center for Life Science, CC BY 4.0, and Z-Anatomy by Gauthier Kervyn, "
                       "CC BY-SA 4.0. Maps © OpenStreetMap contributors."),
        type::text(14), colors::Ink3, in);
}

void SettingsPage::setNotice(const QString& text) {
    delete std::exchange(notice_, nullptr);
    if (!text.isEmpty()) notice_ = new Paragraph(text, type::text(15), colors::Ink2, column());
    relay();
}

void SettingsPage::setSharing(SharingSettings sharing) {
    sharing_ = std::move(sharing);
    if (friends_) return;
    QQuickItem* in = column();
    friends_ = heading(QStringLiteral("Friends"));
    share_ = new Toggle(QStringLiteral("Share every session"), sharing_.shareAll(), in);
    connect(share_, &Toggle::switched, this, [this](bool on) { sharing_.setShareAll(on); });
    cutLabel_ = label(QStringLiteral("Hide the ends of routes"));
    cut_ = new Segments({QStringLiteral("Off"), QStringLiteral("200 m"), QStringLiteral("500 m"), QStringLiteral("1 km")}, in);
    connect(cut_, &Segments::chosen, this, &SettingsPage::chooseCut);
    explainCut();
}

void SettingsPage::chooseCut(int index) {
    const int meters = CUTS[static_cast<std::size_t>(index)];
    const bool ask = meters == 0 && sharing_.homeCut() != 0 && !sure_;
    sure_ = ask;
    if (!ask) sharing_.setHomeCut(meters);
    explainCut();
}

void SettingsPage::explainCut() {
    const int cut = sharing_.homeCut();
    const auto at = std::ranges::find(CUTS, cut);
    cut_->select(at == CUTS.end() ? -1 : static_cast<int>(at - CUTS.begin()));
    delete std::exchange(cutHint_, nullptr);
    cutHint_ = new Paragraph(sure_      ? QStringLiteral("Friends will see where you live. Tap Off again if that is fine.")
                             : cut == 0 ? QStringLiteral("Friends see where your routes start and end, which may be your home.")
                                        : QStringLiteral("So friends do not see where you live."),
                             type::text(14), sure_ ? colors::Ink : colors::Ink3, column());
    relay();
}

double SettingsPage::lay(double width) {
    double y = title_->implicitHeight() + 22;
    const auto head = [&](Text* text) {
        text->setPosition(QPointF(0, y));
        y += text->fit(width) + 8;
    };
    const auto row = [&](Row* item) {
        item->setPosition(QPointF(0, y));
        item->setSize(QSizeF(width, item->tall(width, item == import_ || item == export_ ? LINE + 8 : LINE)));
        y += item->height();
    };
    head(figure_);
    const double wide = (width - 10) / 2;
    for (std::size_t i = 0; i < looks_.size(); ++i) {
        looks_[i]->setPosition(QPointF(static_cast<double>(i) * (wide + 10), y + 2));
        looks_[i]->setSize(QSizeF(wide, CARD));
    }
    y += CARD + 28;
    const auto hint = [&](Paragraph* text) {
        text->setPosition(QPointF(0, y));
        y += text->wrap(width);
    };
    head(gym_);
    unitLabel_->setPosition(QPointF(0, y + (LINE - unitLabel_->implicitHeight()) / 2));
    unitLabel_->setWidth(width - 144);
    unit_->setSize(QSizeF(132, CHOICE));
    unit_->setPosition(QPointF(width - unit_->width(), y + (LINE - CHOICE) / 2));
    y += LINE;
    const double between = std::max(50.0, rest_->implicitWidth() + 6);
    const double line = std::max(LINE, restLabel_->fit(width + 6 - 2 * touch::TARGET - between) + 10);
    const double middle = y + line / 2;
    restLabel_->setPosition(QPointF(0, middle - restLabel_->implicitHeight() / 2));
    more_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    less_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    more_->setPosition(QPointF(width + 14 - touch::TARGET, middle - touch::TARGET / 2));
    less_->setPosition(QPointF(more_->x() - between - touch::TARGET, middle - touch::TARGET / 2));
    rest_->setPosition(QPointF(more_->x() - between / 2 - rest_->implicitWidth() / 2, middle - rest_->implicitHeight() / 2));
    y += line;
    for (Row* each : removed_) row(each);
    y += 22;
    head(cardio_);
    pause_->setPosition(QPointF(0, y));
    pause_->setSize(QSizeF(width, pause_->tall(width)));
    y += pause_->height() - 6;
    hint(pauseHint_);
    if (friends_) {
        y += 22;
        head(friends_);
        share_->setPosition(QPointF(0, y));
        share_->setSize(QSizeF(width, share_->tall(width)));
        y += share_->height() + 6;
        cutLabel_->setPosition(QPointF(0, y));
        y += cutLabel_->fit(width) + 2;
        hint(cutHint_);
        y += 8;
        cut_->setPosition(QPointF(0, y));
        cut_->setSize(QSizeF(width, CHOICE));
        y += CHOICE;
    }
    y += 22;
    head(data_);
    if (notice_) {
        hint(notice_);
        y += 4;
    }
    for (Row* each : {import_, export_, save_, restore_}) row(each);
    y += 22;
    head(account_);
    row(premium_);
    ai_->setPosition(QPointF(0, y));
    ai_->setSize(QSizeF(width, ai_->tall(width)));
    y += ai_->height() - 6;
    hint(aiHint_);
    y += 22;
    head(about_);
    for (Row* each : pages_) row(each);
    y += 8;
    credits_->setPosition(QPointF(0, y));
    y += credits_->wrap(width) + 12;
    return y;
}

}  // namespace hermes::gym

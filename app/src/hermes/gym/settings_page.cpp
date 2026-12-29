// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/settings_page.hpp"

#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/theme/theme.hpp"

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double CARD = 226;
constexpr double LINE = 56;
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
        ground_->setGradient(QColor(0x2B, 0x30, 0x33), QColor(0x13, 0x15, 0x17));
        window_->setClip(true);
        figure_->setTurnable(false);
        figure_->setColours({{{Muscle::Chest, 8}, {Muscle::FrontDelts, 6}, {Muscle::SideDelts, 5}, {Muscle::Abs, 3}},
                             {Muscle::Chest, Muscle::FrontDelts, Muscle::SideDelts}, look});
        foot_->setGradient(QColor(0x10, 0x12, 0x13, 0), QColor(0x10, 0x12, 0x13));
        rim_->setRadius(16);
        setOn(false);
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
        name_->setPosition(QPointF(14, next.height() - 34));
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

Text* SettingsPage::heading(const QString& label) { return new Text(label, type::text(20, QFont::Bold), colors::Ink, column()); }

SettingsPage::SettingsPage(GymStore& store, RestTimer& rest, const QString& account, QQuickItem* parent) : Page(parent) {
    setBack(QStringLiteral("Today"));
    QQuickItem* in = column();
    title_ = new Text(QStringLiteral("Settings"), type::text(29, QFont::Bold), colors::Ink, in);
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
    restLabel_ = new Text(QStringLiteral("Rest between sets"), type::text(16), colors::Ink, in);
    rest_ = new Text(clock(rest.length()), type::text(18, QFont::Bold), colors::Ink, in);
    less_ = new Key(Sign::Minus, true, in);
    more_ = new Key(Sign::Plus, true, in);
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
    data_ = heading(QStringLiteral("Backup"));
    save_ = new Row(QStringLiteral("Back up now"), QString(), QString(), in);
    restore_ = new Row(QStringLiteral("Restore a backup"), QString(), QString(), in);
    connect(save_, &Pressable::clicked, this, &SettingsPage::backUp);
    connect(restore_, &Pressable::clicked, this, &SettingsPage::restore);
    for (Row* each : {save_, restore_}) each->setChevron();
    restore_->setHairline(false);
    account_ = heading(QStringLiteral("Account"));
    premium_ = new Row(QStringLiteral("Premium"), QString(), account, in);
    premium_->setChevron();
    premium_->setHairline(false);
    connect(premium_, &Pressable::clicked, this, &SettingsPage::openAccount);
    about_ = heading(QStringLiteral("About"));
    credits_ = new Paragraph(
        QStringLiteral("The muscle figure is changed from Écorché (github.com/Charleeh/ecorche), CC BY-SA 4.0. It is based on "
                       "BodyParts3D, © The Database Center for Life Science, CC BY 4.0, and Z-Anatomy by Gauthier Kervyn, "
                       "CC BY-SA 4.0. Maps © OpenStreetMap contributors."),
        type::text(14), colors::Ink3, in);
}

void SettingsPage::setNotice(const QString& text) { save_->setDetail(text); }

double SettingsPage::lay(double width) {
    double y = title_->implicitHeight() + 22;
    const auto head = [&](Text* text) {
        text->setPosition(QPointF(0, y));
        y += text->implicitHeight() + 8;
    };
    const auto row = [&](Row* item) {
        item->setPosition(QPointF(0, y));
        item->setSize(QSizeF(width, item == save_ ? LINE + 8 : LINE));
        y += item->height();
    };
    head(figure_);
    const double wide = (width - 10) / 2;
    for (std::size_t i = 0; i < looks_.size(); ++i) {
        looks_[i]->setPosition(QPointF(static_cast<double>(i) * (wide + 10), y + 2));
        looks_[i]->setSize(QSizeF(wide, CARD));
    }
    y += CARD + 28;
    head(gym_);
    const double middle = y + LINE / 2;
    restLabel_->setPosition(QPointF(0, middle - restLabel_->implicitHeight() / 2));
    more_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    less_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    more_->setPosition(QPointF(width + 14 - touch::TARGET, middle - touch::TARGET / 2));
    less_->setPosition(QPointF(more_->x() - 50 - touch::TARGET, middle - touch::TARGET / 2));
    rest_->setPosition(QPointF(more_->x() - 25 - rest_->implicitWidth() / 2, middle - rest_->implicitHeight() / 2));
    y += LINE;
    for (Row* each : removed_) row(each);
    y += 22;
    head(data_);
    row(save_);
    row(restore_);
    y += 22;
    head(account_);
    row(premium_);
    y += 22;
    head(about_);
    credits_->setPosition(QPointF(0, y));
    y += credits_->wrap(width) + 12;
    return y;
}

}  // namespace hermes::gym

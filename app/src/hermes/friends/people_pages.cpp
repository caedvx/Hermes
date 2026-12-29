// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/people_pages.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QTimer>

#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {
constexpr int NAME = 30;
constexpr int COPIED_MS = 2000;
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
}  // namespace

SignInPage::SignInPage(QQuickItem* parent) : StackPage(parent) {
    title(QStringLiteral("Train with friends"));
    say(QStringLiteral("See each other's sessions, clap, compete over a week and plan the next one together. Only friends "
                       "see what you share, and nothing is shared until you say so."), 10);
    connect(button(new Button(QStringLiteral("Sign in"), Button::Kind::Primary, column()), 24), &Pressable::clicked, this,
            &SignInPage::openAccount);
}

WaitPage::WaitPage(QQuickItem* parent) : StackPage(parent) { setBusy(true); }

void WaitPage::setBusy(bool busy) {
    if (busy_ == busy) return;
    busy_ = busy;
    restart();
    title(QStringLiteral("Friends"));
    if (busy)
        say(QStringLiteral("Getting your friends"), 10);
    else
        connect(button(new Button(QStringLiteral("Try again"), Button::Kind::Neutral, column()), 16), &Pressable::clicked, this, &WaitPage::again);
    relay();
}

NamePage::NamePage(QQuickItem* parent) : StackPage(parent), field_(new TextField(column())) {
    title(QStringLiteral("What should friends call you?"));
    say(QStringLiteral("Only your friends see this name. You can change it later."), 10);
    field_->setSearch(QStringLiteral("Your name"));
    field_->setInputHints(PLAIN | Qt::ImhNoPredictiveText);
    connect(field_, &TextField::submitted, this, &NamePage::send);
    addField(field_, 20);
    connect(button(new Button(QStringLiteral("Save"), Button::Kind::Primary, column()), 12), &Pressable::clicked, this, &NamePage::send);
}

void NamePage::send() {
    const QString name = field_->text().simplified().left(NAME);
    if (name.isEmpty()) return field_->focusField();
    field_->leave();
    emit chose(name);
}

PeoplePage::PeoplePage(const People& people, bool start, QQuickItem* parent)
    : StackPage(parent), people_(people), start_(start), theirs_(new TextField(column())), name_(new TextField(column())) {
    if (!start) setBack(QStringLiteral("Friends"));
    theirs_->setSearch(QStringLiteral("A friend's code"));
    theirs_->setInputHints(PLAIN | Qt::ImhPreferUppercase | Qt::ImhNoPredictiveText);
    connect(theirs_, &TextField::submitted, this, &PeoplePage::send);
    name_->setSearch(QStringLiteral("Your name"));
    name_->setInputHints(PLAIN | Qt::ImhNoPredictiveText);
    name_->setText(people.name);
    connect(name_, &TextField::submitted, name_, &TextField::leave);
    connect(name_, &TextField::focusChanged, this, [this](bool focused) {
        if (!focused) rename();
    });
    rebuild();
}

void PeoplePage::show(const People& people) {
    if (people == people_) return;
    if (people.friends.size() > people_.friends.size() && std::exchange(sent_, false)) theirs_->setText(QString());
    const bool renamed = people.name != people_.name;
    people_ = people;
    if (renamed && !name_->focused()) name_->setText(people.name);
    rebuild();
}

void PeoplePage::send() {
    const QString code = codeIn(theirs_->text());
    if (code.isEmpty()) {
        if (!theirs_->text().trimmed().isEmpty()) {
            setProblem(QStringLiteral("A code has 8 letters and digits. Check it with your friend."));
            return showProblem();
        }
        return theirs_->focusField();
    }
    theirs_->leave();
    sent_ = true;
    emit added(code);
}

void PeoplePage::rename() {
    const QString name = name_->text().simplified().left(NAME);
    if (name.isEmpty() || name == people_.name) return name_->setText(people_.name);
    name_->setText(name);
    emit named(name);
}

void PeoplePage::rebuild() {
    restart({theirs_, name_});
    QQuickItem* in = column();
    if (start_) {
        title(QStringLiteral("Add your first friend"));
        say(QStringLiteral("Give a friend this code, or type in theirs. Either is enough for both of you."), 10);
        say(QStringLiteral("Your code"), type::text(14), colors::Ink3, 26);
    } else {
        say(QStringLiteral("Your code"), type::text(14), colors::Ink3, 0);
    }
    const QString code = people_.code.isEmpty() ? QStringLiteral("Not here yet") : codeText(people_.code);
    auto* big = new Text(code, type::text(44, QFont::Bold), people_.code.isEmpty() ? colors::Ink3 : colors::Ink, in);
    // Letter by letter.
    if (!people_.code.isEmpty()) speakAs(big, QString(code).remove(QLatin1Char(' ')).split(QString(), Qt::SkipEmptyParts).join(QLatin1Char(' ')));
    add(big, 0, [big, code](double width) {
        big->setFont(type::exact(gym::fitted(code, width, 44, 20), QFont::Bold));
        big->setWidth(width);
        return big->implicitHeight();
    });
    auto* copy = new Button(QStringLiteral("Copy"), Button::Kind::Neutral, in);
    auto* send = new Button(QStringLiteral("Send"), Button::Kind::Neutral, in);
    for (Button* each : {copy, send}) {
        each->setEnabled(!people_.code.isEmpty());
        each->setOpacity(people_.code.isEmpty() ? 0.4 : 1);
    }
    connect(copy, &Pressable::clicked, this, [this, copy] {
        emit copied(people_.code);
        copy->setLabel(QStringLiteral("Copied"));
        QTimer::singleShot(COPIED_MS, copy, [copy] { copy->setLabel(QStringLiteral("Copy")); });
    });
    connect(send, &Pressable::clicked, this, [this] {
        emit shareText(QStringLiteral("Train with me in Hermes. Open Friends and type in this code: %1").arg(codeText(people_.code)));
    });
    beside({copy, send}, 10);
    if (!people_.code.isEmpty())
        connect(button(new TwiceButton(QStringLiteral("New code"), QStringLiteral("Tap again, the old one stops working"), in), 4),
                &TwiceButton::confirmed, this, &PeoplePage::renewed);
    heading(QStringLiteral("Add a friend"), 18);
    addField(theirs_, 10);
    connect(button(new Button(QStringLiteral("Add"), Button::Kind::Primary, in), 10), &Pressable::clicked, this, &PeoplePage::send);
    heading(QStringLiteral("Your name"), 28);
    addField(name_, 10);
    if (people_.friends.empty()) return relay();

    const auto count = people_.friends.size();
    heading(count == 1 ? QStringLiteral("1 friend") : QStringLiteral("%1 friends").arg(count), 28);
    double before = 4;
    for (const Friend& each : people_.friends) {
        auto* row = new QQuickItem(in);
        auto* line = new RoundedRect(row);
        line->setColor(colors::Line);
        auto* name = new Text(each.name, type::text(17, QFont::DemiBold), colors::Ink, row);
        auto* remove = new TwiceButton(QStringLiteral("Remove"), QStringLiteral("Tap again"), row);
        connect(remove, &TwiceButton::confirmed, this, [this, id = each.id] { emit removed(id); });
        speakAbout(remove, each.name);
        add(row, std::exchange(before, 0), [=, last = each.id == people_.friends.back().id](double width) {
            constexpr double HIGH = 56;
            remove->setSize(QSizeF(remove->implicitWidth(), touch::TARGET));
            remove->setPosition(QPointF(width - remove->width() + 12, (HIGH - touch::TARGET) / 2));
            name->setWidth(width - remove->widest() + 8);
            name->setPosition(QPointF(0, (HIGH - name->implicitHeight()) / 2));
            line->setSize(QSizeF(width, 1));
            line->setPosition(QPointF(0, HIGH - 1));
            line->setVisible(!last);
            row->setSize(QSizeF(width, HIGH));
            return HIGH;
        });
    }
    relay();
}

}  // namespace hermes::friends

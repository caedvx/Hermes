// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"
#include "hermes/friends/stack_page.hpp"

#include <optional>

namespace hermes::friends {

/// What friends are for, and the way to an account.
class SignInPage : public StackPage {
    Q_OBJECT
public:
    explicit SignInPage(QQuickItem* parent);

signals:
    void openAccount();
};

/// Signed in, and the server has not said yet who this is.
class WaitPage : public StackPage {
    Q_OBJECT
public:
    explicit WaitPage(QQuickItem* parent);
    void setBusy(bool busy);

signals:
    void again();

private:
    std::optional<bool> busy_;
};

/// The name friends see, asked for once.
class NamePage : public StackPage {
    Q_OBJECT
public:
    explicit NamePage(QQuickItem* parent);
    ui::TextField* field() const { return field_; }

signals:
    void chose(const QString& name);

private:
    void send();
    ui::TextField* field_;
};

/// The code that makes friends, a field for theirs, the own name, and everyone there is. The start of the friends part
/// while there are none.
class PeoplePage : public StackPage {
    Q_OBJECT
public:
    struct People {
        QString code;
        QString name;
        std::vector<Friend> friends;
        bool operator==(const People&) const = default;
    };
    PeoplePage(const People& people, bool start, QQuickItem* parent);
    void show(const People& people);
    ui::TextField* codeField() const { return theirs_; }
    ui::TextField* nameField() const { return name_; }

signals:
    void copied(const QString& code);
    void shareText(const QString& text);
    void added(const QString& code);
    void renewed();
    void named(const QString& name);
    void removed(qint64 id);

private:
    void rebuild();
    void send();
    void rename();

    People people_;
    bool start_;
    bool sent_ = false;
    ui::TextField* theirs_;
    ui::TextField* name_;
};

}  // namespace hermes::friends

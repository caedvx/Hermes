// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

#include <functional>

namespace hermes {

/// Who is signed in, and every request to the Hermes server. Kept in a file only this app reads, apart from the gym log,
/// whose backup leaves the app. Nothing here is needed to train.
class Account : public QObject {
    Q_OBJECT
public:
    struct Answer {
        /// 0 when the server was not reached.
        int status = 0;
        QJsonObject body;
        QString error() const { return body["error"].toString(); }
    };
    using Done = std::function<void(const Answer&)>;

    explicit Account(QString path, QUrl server = home());
    static QUrl home() { return QUrl(QStringLiteral("https://hermes-api.caedvx.com")); }

    bool signedIn() const { return !token_.isEmpty(); }
    const QString& email() const { return email_; }
    /// As the server last said. The server decides again for every question.
    bool premium() const { return premium_; }
    bool busy() const { return busy_; }
    /// What went wrong last, for the user; empty when nothing did.
    const QString& problem() const { return problem_; }
    /// The address a code was mailed to and is waited for.
    const QString& codeSentTo() const { return codeSentTo_; }

    void sendCode(const QString& email);
    void signIn(const QString& code);
    /// Another address, or another code.
    void startOver();
    void refresh();
    void signOut();
    void removeAccount();

    /// One request, signed in when there is a session. A session the server no longer knows signs out here too.
    /// The path may end in a query.
    void request(const QByteArray& method, const QString& path, const QJsonObject& body, QObject* asker, Done done,
                 int timeoutMs = 90'000);

signals:
    void changed();

private:
    void act(const QByteArray& method, const QString& path, const QJsonObject& body, Done done);
    void forget();
    void store() const;

    QString path_;
    QUrl server_;
    QNetworkAccessManager network_;
    QString token_;
    QString email_;
    bool premium_ = false;
    bool busy_ = false;
    QString problem_;
    QString codeSentTo_;
};

}  // namespace hermes

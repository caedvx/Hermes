// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/account.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

namespace hermes {

namespace {

QString problemFor(const Account::Answer& answer) {
    const QString error = answer.error();
    if (answer.status == 0) return QStringLiteral("No answer. Check the connection.");
    if (error == QLatin1StringView("email")) return QStringLiteral("That is not a mail address.");
    if (error == QLatin1StringView("code")) return QStringLiteral("That code is wrong or too old.");
    if (error == QLatin1StringView("wait")) return QStringLiteral("Too many tries. Wait an hour.");
    if (error == QLatin1StringView("barred")) return QStringLiteral("This address may not have an account.");
    if (error == QLatin1StringView("closed")) return QStringLiteral("Accounts are not open to everyone yet.");
    return QStringLiteral("The server has a problem right now.");
}

}  // namespace

Account::Account(QString path, QUrl server) : path_(std::move(path)), server_(std::move(server)) {
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonObject kept = QJsonDocument::fromJson(file.readAll()).object();
    token_ = kept["token"].toString();
    email_ = kept["email"].toString();
    premium_ = kept["premium"].toBool();
}

void Account::store() const {
    if (token_.isEmpty()) {
        QFile::remove(path_);
        return;
    }
    QDir().mkpath(QFileInfo(path_).path());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) return;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    file.write(QJsonDocument(QJsonObject{{"token", token_}, {"email", email_}, {"premium", premium_}}).toJson());
    file.commit();
}

void Account::forget() {
    token_.clear();
    email_.clear();
    premium_ = false;
    store();
}

void Account::request(const QByteArray& method, const QString& path, const QJsonObject& body, QObject* asker, Done done,
                      int timeoutMs) {
    QUrl url = server_;
    url.setPath(path.section(QLatin1Char('?'), 0, 0));
    if (const QString query = path.section(QLatin1Char('?'), 1); !query.isEmpty()) url.setQuery(query);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (signedIn()) request.setRawHeader("Authorization", "Bearer " + token_.toUtf8());
    // The session goes to this server and no other.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(timeoutMs);
    const QByteArray sent = body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = network_.sendCustomRequest(request, method, sent);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, asker, [this, reply, done = std::move(done), token = token_] {
        Answer answer;
        answer.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        answer.body = QJsonDocument::fromJson(reply->readAll()).object();
        if (answer.status >= 200 && answer.status < 300 && reply->error() != QNetworkReply::NoError) answer.status = 0;
        if (answer.status == 401 && !token.isEmpty() && token == token_) {
            forget();
            emit changed();
        }
        done(answer);
    });
}

void Account::act(const QByteArray& method, const QString& path, const QJsonObject& body, Done done) {
    if (busy_) return;
    busy_ = true;
    problem_.clear();
    request(method, path, body, this, [this, done = std::move(done)](const Answer& answer) {
        busy_ = false;
        if (answer.status < 200 || answer.status >= 300) problem_ = problemFor(answer);
        done(answer);
        emit changed();
    });
    emit changed();
}

void Account::sendCode(const QString& email) {
    act("POST", QStringLiteral("/v1/code"), {{"email", email.trimmed()}}, [this, to = email.trimmed()](const Answer& answer) {
        if (answer.status == 204) codeSentTo_ = to;
    });
}

void Account::signIn(const QString& code) {
    act("POST", QStringLiteral("/v1/session"), {{"email", codeSentTo_}, {"code", code.simplified().remove(QLatin1Char(' '))}},
        [this](const Answer& answer) {
            if (answer.status != 200) return;
            token_ = answer.body["token"].toString();
            email_ = answer.body["email"].toString();
            premium_ = answer.body["premium"].toBool();
            codeSentTo_.clear();
            store();
        });
}

void Account::startOver() {
    codeSentTo_.clear();
    problem_.clear();
    emit changed();
}

void Account::refresh() {
    if (!signedIn()) return;
    request("GET", QStringLiteral("/v1/me"), {}, this, [this](const Answer& answer) {
        if (answer.status != 200 || premium_ == answer.body["premium"].toBool()) return;
        premium_ = answer.body["premium"].toBool();
        store();
        emit changed();
    });
}

void Account::signOut() {
    // Out on this phone at once; the server is told so when it can be reached.
    if (signedIn()) request("DELETE", QStringLiteral("/v1/session"), {}, this, [](const Answer&) {});
    forget();
    emit changed();
}

void Account::removeAccount() {
    act("DELETE", QStringLiteral("/v1/account"), {}, [this](const Answer& answer) {
        if (answer.status == 204) forget();
    });
}

}  // namespace hermes

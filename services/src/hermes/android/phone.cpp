// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/phone.hpp"

#include <QCoreApplication>
#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>

namespace hermes::phone {

namespace {
constexpr char ALARM[] = "com/caedvx/hermes/RestAlarm";
constexpr char FILES[] = "com/caedvx/hermes/BackupFile";
constexpr int PICK = 7001;
constexpr int RESULT_OK = -1;

QJniObject activity() { return QNativeInterface::QAndroidApplication::context(); }
}  // namespace

void restEndsAt(qint64 endMs) {
    QJniObject::callStaticMethod<void>(ALARM, "set", "(Landroid/content/Context;J)V", activity().object(), jlong(endMs));
}

bool saveToDownloads(const QString& path, const QString& name) {
    return QJniObject::callStaticMethod<jboolean>(
        FILES, "save", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z", activity().object(),
        QJniObject::fromString(path).object<jstring>(), QJniObject::fromString(name).object<jstring>());
}

void pickFile(const QString& path, std::function<void(bool copied)> done) {
    const QJniObject intent = QJniObject::callStaticObjectMethod(FILES, "picker", "()Landroid/content/Intent;");
    QtAndroidPrivate::startActivity(intent, PICK, [path, done](int, int result, const QJniObject& data) {
        if (result != RESULT_OK || !data.isValid()) return;
        const bool copied = QJniObject::callStaticMethod<jboolean>(
            FILES, "copy", "(Landroid/content/Context;Landroid/content/Intent;Ljava/lang/String;)Z", activity().object(),
            data.object(), QJniObject::fromString(path).object<jstring>());
        QMetaObject::invokeMethod(qApp, [done, copied] { done(copied); }, Qt::QueuedConnection);
    });
}

void pickFiles(const QString&, std::function<void(const QStringList&)>) {}
void shareText(const QString&) {}
void shareFile(const QString&, const QString&) {}
void remindAt(int, qint64, const QString&, const QString&) {}
void tick() {}

}  // namespace hermes::phone

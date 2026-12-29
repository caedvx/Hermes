// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/phone.hpp"

#include <QCoreApplication>
#include <QJniObject>
#include <QThreadPool>
#include <QtCore/private/qandroidextras_p.h>

namespace hermes::phone {

namespace {
constexpr char ALARM[] = "com/caedvx/hermes/RestAlarm";
constexpr char FILES[] = "com/caedvx/hermes/BackupFile";
constexpr char PICKED[] = "com/caedvx/hermes/PickedFiles";
constexpr char SHARE[] = "com/caedvx/hermes/Share";
constexpr char PLANS[] = "com/caedvx/hermes/PlanAlarm";
constexpr int PICK = 7001;
constexpr int PICK_MANY = 7002;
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

void pickFiles(const QString& folder, std::function<void(const QStringList& paths)> done) {
    const QJniObject intent = QJniObject::callStaticObjectMethod(PICKED, "picker", "()Landroid/content/Intent;");
    QtAndroidPrivate::startActivity(intent, PICK_MANY, [folder, done](int, int result, const QJniObject& data) {
        if (result != RESULT_OK || !data.isValid()) return;
        QThreadPool::globalInstance()->start([folder, done, data] {
            const QString copies =
                QJniObject::callStaticObjectMethod(
                    PICKED, "copy",
                    "(Landroid/content/Context;Landroid/content/Intent;Ljava/lang/String;)Ljava/lang/String;",
                    activity().object(), data.object(), QJniObject::fromString(folder).object<jstring>())
                    .toString();
            const QStringList paths = copies.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            QMetaObject::invokeMethod(qApp, [done, paths] { done(paths); }, Qt::QueuedConnection);
        });
    });
}

void shareText(const QString& text) {
    QJniObject::callStaticMethod<void>(SHARE, "text", "(Landroid/content/Context;Ljava/lang/String;)V",
                                       activity().object(), QJniObject::fromString(text).object<jstring>());
}

void shareFile(const QString& path, const QString& mimeType) {
    QJniObject::callStaticMethod<void>(
        SHARE, "file", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V", activity().object(),
        QJniObject::fromString(path).object<jstring>(), QJniObject::fromString(mimeType).object<jstring>());
}

void remindAt(int number, qint64 atMs, const QString& title, const QString& text) {
    QJniObject::callStaticMethod<void>(
        PLANS, "set", "(Landroid/content/Context;IJLjava/lang/String;Ljava/lang/String;)V", activity().object(),
        jint(number), jlong(atMs), QJniObject::fromString(title).object<jstring>(),
        QJniObject::fromString(text).object<jstring>());
}

double textScale() {
    const QJniObject resources = activity().callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    const QJniObject now = resources.callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;");
    return now.isValid() ? now.getField<jfloat>("fontScale") : 1;
}

void tick() {
    QJniObject::callStaticMethod<void>("com/caedvx/hermes/Haptics", "tick", "(Landroid/content/Context;)V",
                                       activity().object());
}

}  // namespace hermes::phone

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/phone.hpp"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace hermes::phone {

namespace {

/// Stands in for the picker: the files to pick, with ':' between them.
QStringList picked() { return qEnvironmentVariable("HERMES_PICK").split(QLatin1Char(':'), Qt::SkipEmptyParts); }

bool copyOver(const QString& from, const QString& to) {
    if (!QFileInfo(from).isFile()) return false;
    const QString part = to + QStringLiteral(".part");
    QFile::remove(part);
    if (!QFile::copy(from, part)) return false;
    QFile::remove(to);
    return QFile::rename(part, to);
}

QString unused(const QDir& folder, const QString& name) {
    QString path = folder.filePath(name);
    for (int copy = 2; QFileInfo::exists(path); ++copy) path = folder.filePath(QStringLiteral("%1-%2").arg(copy).arg(name));
    return path;
}

}  // namespace

void restEndsAt(qint64) {}

bool saveToDownloads(const QString& path, const QString& name) {
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QStringLiteral("/Hermes"));
    return folder.mkpath(QStringLiteral(".")) && copyOver(path, folder.filePath(QFileInfo(name).fileName()));
}

void pickFile(const QString& path, std::function<void(bool copied)> done) {
    const QStringList files = picked();
    if (files.isEmpty()) return;
    const bool copied = copyOver(files.front(), path);
    QMetaObject::invokeMethod(qApp, [done, copied] { done(copied); }, Qt::QueuedConnection);
}

void pickFiles(const QString& folder, std::function<void(const QStringList& paths)> done) {
    const QStringList files = picked();
    if (files.isEmpty()) return;
    QDir().mkpath(folder);
    QStringList copies;
    for (const QString& file : files) {
        const QString to = unused(QDir(folder), QFileInfo(file).fileName());
        if (copyOver(file, to)) copies << to;
    }
    QMetaObject::invokeMethod(qApp, [done, copies] { done(copies); }, Qt::QueuedConnection);
}

void shareText(const QString& text) { QGuiApplication::clipboard()->setText(text); }
void shareFile(const QString&, const QString&) {}
void remindAt(int, qint64, const QString&, const QString&) {}
double textScale() { return 1; }

void tick() {}

}  // namespace hermes::phone

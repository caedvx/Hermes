// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

#include <functional>

/// What only the phone itself can do, one implementation per platform.
namespace hermes::phone {

/// The phone buzzes at that time, also with the screen off. 0 takes it back.
void restEndsAt(qint64 endMs);

/// Puts a file where it stays when the app is uninstalled, Download/Hermes on Android. False when the phone refuses.
bool saveToDownloads(const QString& path, const QString& name);

/// Lets the user pick a file and copies it to `path`; `done` runs on the app's thread, not at all when cancelled.
void pickFile(const QString& path, std::function<void(bool copied)> done);
/// The same for any number of files, copied into `folder` under their own names.
void pickFiles(const QString& folder, std::function<void(const QStringList& paths)> done);

/// The phone's own sheet for sending something to another app.
void shareText(const QString& text);
void shareFile(const QString& path, const QString& mimeType);

/// A notification at that time, replacing the one with the same number; a time of 0 takes it back.
void remindAt(int number, qint64 atMs, const QString& title, const QString& text);

/// How much larger than usual the phone's owner wants text; 1 is usual.
double textScale();

/// One short tick, when a held button acts.
void tick();

}  // namespace hermes::phone

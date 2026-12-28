// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>

#include <functional>

namespace hermes::phone {

/// The phone buzzes at that time, also with the screen off. 0 takes it back.
void restEndsAt(qint64 endMs);

/// Puts a file in Download/Hermes, which stays when the app is uninstalled. False when the phone refuses.
bool saveToDownloads(const QString& path, const QString& name);

/// Lets the user pick a file and copies it to `path`; `done` runs on the app's thread, not at all when cancelled.
void pickFile(const QString& path, std::function<void(bool copied)> done);

}  // namespace hermes::phone

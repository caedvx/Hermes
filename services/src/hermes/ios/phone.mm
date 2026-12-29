// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/phone.hpp"

namespace hermes::phone {

void restEndsAt(qint64) {}
bool saveToDownloads(const QString&, const QString&) { return false; }
void pickFile(const QString&, std::function<void(bool)>) {}
void pickFiles(const QString&, std::function<void(const QStringList&)>) {}
void shareText(const QString&) {}
void shareFile(const QString&, const QString&) {}
void remindAt(int, qint64, const QString&, const QString&) {}
void tick() {}

}  // namespace hermes::phone

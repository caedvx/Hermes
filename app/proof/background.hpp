// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/transfer.hpp"

#include <QObject>

#include <functional>

/// Long work with files, on a thread and database connections of its own. `done` runs on the caller's thread and is
/// dropped when `context` goes first.
namespace hermes::proof {

void importInBackground(QObject* context, const QString& runs, const QStringList& paths, std::function<void(const ImportReport&)> done);
void exportInBackground(QObject* context, const QString& runs, const QString& gym, const QString& path, std::function<void(bool worked)> done);

/// How an import went, for the user.
QString wordsFor(const ImportReport& report);

}  // namespace hermes::proof

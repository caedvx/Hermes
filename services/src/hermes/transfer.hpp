// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"

#include <QStringList>

namespace hermes {

class GymStore;

struct ImportReport {
    int added = 0;
    /// Already here: same sport, start and moving time, within a few seconds.
    int known = 0;
    /// File names that could not be read, each with why, ready to show.
    QStringList failed;
};

/// Reads GPX, FIT and zips of them, as exported by other trackers and by exportAll(). A bad file never stops the rest,
/// and is never half stored.
ImportReport importFiles(FixStore& store, const QStringList& paths);

/// One recording as GPX 1.1, breaks as segments. Throws std::runtime_error when the file cannot be written.
void exportGpx(const FixStore& store, const Recording& recording, const QString& path);
/// A zip with every recording as GPX and `hermes.json`, which docs/export.md describes.
void exportAll(const FixStore& store, const GymStore& gym, const QString& path);

}  // namespace hermes

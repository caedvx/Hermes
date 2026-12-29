// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"
#include "hermes/imported_track.hpp"

#include <QIODevice>

namespace hermes {

/// Every track in a GPX 1.0 or 1.1 file, some perhaps without points. Throws std::runtime_error with words ready to show.
std::vector<ImportedTrack> readGpx(const QByteArray& data);
QByteArray writeGpx(const Recording& recording, const std::vector<Fix>& fixes, const std::vector<Pause>& pauses);

}  // namespace hermes

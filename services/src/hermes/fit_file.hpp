// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/imported_track.hpp"

namespace hermes {

bool looksLikeFit(const QByteArray& data);
/// The activities in a FIT file, one for each sport of a race with several. Throws std::runtime_error with words ready
/// to show.
std::vector<ImportedTrack> readFit(const QByteArray& data);

}  // namespace hermes

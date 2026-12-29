// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/transfer.hpp"

namespace hermes {

ImportReport importFiles(FixStore&, const QStringList&) { return {}; }
void exportGpx(const FixStore&, const Recording&, const QString&) {}
void exportAll(const FixStore&, const GymStore&, const QString&) {}

}  // namespace hermes

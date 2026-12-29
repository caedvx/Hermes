// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym/page.hpp"
#include "hermes/track.hpp"

#include <QImage>

#include <functional>
#include <vector>

namespace hermes::gym {

/// Something for the history that is no gym day, such as a run.
struct HistoryEntry {
    QString day;
    Sport sport = Sport::Run;
    double meters = 0;
    std::int64_t activeMs = 0;
    QString detail;
    QString right;
    QString rightDetail;
    QImage picture;
    /// Makes the page it opens.
    std::function<Page*(QQuickItem* parent)> open;
};
using HistoryEntries = std::vector<HistoryEntry>;

}  // namespace hermes::gym

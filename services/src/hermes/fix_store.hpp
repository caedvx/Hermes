// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QString>

namespace hermes {

/// Recordings on disk. Every append is its own commit, so a killed app keeps all it had stored.
/// Throws std::runtime_error when the database refuses.
class FixStore {
public:
    explicit FixStore(const QString& path);
    ~FixStore();
    FixStore(const FixStore&) = delete;
    FixStore& operator=(const FixStore&) = delete;

    std::int64_t begin(std::int64_t startMs);
    void append(std::int64_t recording, const Fix& fix);
    void finish(std::int64_t recording);
    std::optional<std::int64_t> unfinished() const;
    std::vector<Fix> fixes(std::int64_t recording) const;

private:
    QString connection_;
};

}  // namespace hermes

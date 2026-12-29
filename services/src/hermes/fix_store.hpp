// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QString>

namespace hermes {

struct Recording {
    std::int64_t id = 0;
    std::int64_t startMs = 0;
    bool operator==(const Recording&) const = default;
};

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
    void beginPause(std::int64_t recording, std::int64_t startMs);
    /// Ends the pause still open, if there is one.
    void endPause(std::int64_t recording, std::int64_t endMs);
    std::vector<Pause> pauses(std::int64_t recording) const;
    /// Finished recordings, newest first.
    std::vector<Recording> finished() const;
    /// Deletes the recording and everything in it for good.
    void remove(std::int64_t recording);

    /// Grows with every change made through this store.
    std::int64_t changes() const;
    /// Writes every finished recording into a database that has none yet, such as a fresh copy of the gym log.
    void copyInto(const QString& path) const;
    /// Adds the recordings from such a file that are not here yet; one without any changes nothing.
    void addFrom(const QString& path);

private:
    QString connection_;
};

}  // namespace hermes

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QString>

namespace hermes {

struct Recording {
    std::int64_t id = 0;
    std::int64_t startMs = 0;
    Sport sport = Sport::Run;
    bool autoPause = false;
    /// The user's own words; both may be empty.
    QString title = {};
    QString note = {};
    /// The same on every device, for sharing: a UUIDv7.
    QString uid = {};
    bool imported = false;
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

    std::int64_t begin(std::int64_t startMs, Sport sport = Sport::Run, bool autoPause = false);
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
    std::optional<Recording> recording(std::int64_t id) const;
    /// Worked out once and kept, so a list of hundreds stays quick.
    TrackReport summary(std::int64_t recording);
    void setDetails(std::int64_t recording, Sport sport, const QString& title, const QString& note);
    /// Out of every list; restore() brings it back.
    void remove(std::int64_t recording);
    void restore(std::int64_t recording);
    /// Whether the user removed it here; false for one this phone never had.
    bool removed(const QString& uid) const;
    /// Stores a finished recording in one go. `like` gives everything but the id; without a uid it gets one.
    std::int64_t add(const Recording& like, const std::vector<Fix>& fixes, const std::vector<Pause>& pauses = {});

    /// Grows with every change made through this store.
    std::int64_t changes() const;
    /// Writes every finished recording into a database that has none yet, such as a fresh copy of the gym log.
    void copyInto(const QString& path) const;
    /// Adds the recordings from such a file that are not here, removed ones too; a file without any changes nothing.
    void addFrom(const QString& path);

private:
    void migrate();
    void keep(std::int64_t recording, const TrackReport& total);
    std::int64_t totalChanges() const;

    QString connection_;
    /// Rows written that change no recording: kept totals and copies.
    mutable std::int64_t aside_ = 0;
};

}  // namespace hermes

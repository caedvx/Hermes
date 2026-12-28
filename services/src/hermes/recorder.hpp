// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/location_source.hpp"

namespace hermes {

class FixStore;

/// Writes what the source sends to the store. A recording opens once the source really records and stays open
/// through switched-off location until finish().
class Recorder : public QObject {
    Q_OBJECT
public:
    Recorder(FixStore& store, LocationSource& source);
    /// Also asks for location again when an open recording was refused it.
    void start();
    /// Goes on with the recording a crash left open, if there is one.
    void resume();
    /// Closes the open recording, including one a crash left behind.
    void finish();
    bool interrupted() const;
    bool active() const { return recording_.has_value(); }
    LocationState state() const { return source_.state(); }
    TrackReport report() const { return hermes::report(fixes_); }
    const std::vector<Fix>& fixes() const { return fixes_; }

signals:
    void changed();

private:
    void sourceChanged(LocationState state);
    void add(const Fix& fix);

    FixStore& store_;
    LocationSource& source_;
    std::optional<std::int64_t> recording_;
    std::vector<Fix> fixes_;
};

}  // namespace hermes

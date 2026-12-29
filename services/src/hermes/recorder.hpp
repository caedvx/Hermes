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
    /// For the next recording that starts.
    void prepare(Sport sport, bool autoPause);
    Sport sport() const { return sport_; }
    /// Standing still, noticed by itself.
    bool standing() const { return active() && !course_.standing.empty() && !course_.standing.back().endMs; }
    /// Goes on with the recording a crash left open, if there is one.
    void resume();
    /// Closes the open recording, including one a crash left behind, and returns it. One that never moved is dropped.
    std::optional<std::int64_t> finish();
    /// Points keep being stored during a pause; they are not measured.
    void pause();
    void unpause();
    bool paused() const { return !pauses_.empty() && !pauses_.back().endMs; }
    bool interrupted() const;
    bool active() const { return recording_.has_value(); }
    LocationState state() const { return source_.state(); }
    const Course& course() const { return course_; }
    TrackReport report() const { return course_.total; }
    const std::vector<Fix>& fixes() const { return fixes_; }

signals:
    void changed();

private:
    void sourceChanged(LocationState state);
    void add(const Fix& fix);
    void load(std::int64_t recording);
    std::int64_t lastMs() const { return fixes_.empty() ? 0 : fixes_.back().timeMs; }
    void work() { course_ = hermes::course(fixes_, pauses_, sport_, autoPause_); }

    FixStore& store_;
    LocationSource& source_;
    std::optional<std::int64_t> recording_;
    std::vector<Fix> fixes_;
    std::vector<Pause> pauses_;
    Course course_;
    Sport sport_ = Sport::Run;
    bool autoPause_ = false;
    Sport nextSport_ = Sport::Run;
    bool nextAutoPause_ = false;
};

}  // namespace hermes

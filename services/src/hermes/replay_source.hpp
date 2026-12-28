// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/location_source.hpp"

#include <QTimer>

namespace hermes {

/// Plays a stored track, `speed` times as fast as it was recorded.
class ReplaySource : public LocationSource {
    Q_OBJECT
public:
    ReplaySource(std::vector<Fix> fixes, double speed);
    void start() override;
    void stop() override;
    LocationState state() const override { return state_; }
    void setState(LocationState state);
    /// The next start() is answered with this instead of Recording.
    void refuseWith(LocationState refusal) { answer_ = refusal; }

private:
    void next();
    void schedule();

    std::vector<Fix> fixes_;
    double speed_;
    std::size_t at_ = 0;
    LocationState state_ = LocationState::Stopped;
    LocationState answer_ = LocationState::Recording;
    QTimer timer_;
};

}  // namespace hermes

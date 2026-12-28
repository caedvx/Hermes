// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/location_source.hpp"

#include <memory>

namespace hermes {

/// Core Location, going on with the screen locked while a recording runs.
class IosSource : public LocationSource {
    Q_OBJECT
public:
    IosSource();
    ~IosSource() override;
    void start() override;
    void stop() override;
    LocationState state() const override { return state_; }
    static void openSettings();

    struct Private;

private:
    void setState(LocationState state);

    LocationState state_ = LocationState::Stopped;
    std::unique_ptr<Private> d_;
};

}  // namespace hermes

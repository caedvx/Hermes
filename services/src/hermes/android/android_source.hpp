// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/location_source.hpp"

namespace hermes {

struct Natives;

/// The phone's GPS through LocationService, which keeps going with the screen off.
class AndroidSource : public LocationSource {
    Q_OBJECT
public:
    AndroidSource();
    ~AndroidSource() override;
    void start() override;
    void stop() override;
    LocationState state() const override { return state_; }
    /// The second line of the notification.
    void showProgress(const QString& text);
    static void openSettings();

private:
    friend struct Natives;
    void permitted();
    void providerChanged(bool on);
    void setState(LocationState state);

    LocationState state_ = LocationState::Stopped;
};

}  // namespace hermes

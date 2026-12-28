// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QObject>

namespace hermes {

/// Starting covers the wait for the person's answer to the permission question.
enum class LocationState { Stopped, Starting, Recording, Denied, Approximate, ServicesOff };

class LocationSource : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual LocationState state() const = 0;

signals:
    void fix(const hermes::Fix& fix);
    void stateChanged(hermes::LocationState state);
};

}  // namespace hermes

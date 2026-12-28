// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

namespace hermes {

/// One position from the phone. Metres, metres per second, degrees, milliseconds since 1970.
struct Fix {
    std::int64_t timeMs = 0;
    double lat = 0;
    double lon = 0;
    double accuracy = 0;
    std::optional<double> altitude;
    std::optional<double> speed;

    bool operator==(const Fix&) const = default;
};

}  // namespace hermes

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/events.hpp"

namespace hermes::run {

Events& events() {
    static Events all;
    return all;
}

}  // namespace hermes::run

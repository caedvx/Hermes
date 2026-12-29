// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>

#include <cstdint>
#include <optional>

namespace hermes {
class GymStore;
}

/// Weights are stored in grams and kilometres in metres; this is only how they are shown and typed.
namespace hermes::gym {

enum class Unit { Kilograms, Pounds };

/// The one in use everywhere, read from the store once at the start.
Unit unit();
void useUnit(GymStore& store, Unit unit);
void readUnit(const GymStore& store);

/// "kg" or "lb"
QString unitName();
/// "82.5", without the unit; pounds to the nearest half.
QString weightNumber(std::int64_t grams);
/// "82.5 kg"
QString weightText(std::int64_t grams);
/// "82,5" and "82.5" alike, in the unit in use; nothing for text that is no sensible weight.
std::optional<std::int64_t> parseWeight(const QString& text);

}  // namespace hermes::gym

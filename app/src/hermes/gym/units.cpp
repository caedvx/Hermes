// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/units.hpp"

#include "hermes/gym/format.hpp"

namespace hermes::gym {

Unit unit() { return Unit::Kilograms; }
void useUnit(GymStore&, Unit) {}
void readUnit(const GymStore&) {}
QString unitName() { return QStringLiteral("kg"); }
QString weightNumber(std::int64_t grams) { return kilos(grams); }
QString weightText(std::int64_t grams) { return kilos(grams) + QStringLiteral(" kg"); }
std::optional<std::int64_t> parseWeight(const QString& text) { return parseGrams(text); }

}  // namespace hermes::gym

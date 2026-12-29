// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/units.hpp"

#include "hermes/gym/format.hpp"

#include <QLocale>
#include <QStringList>

#include <array>
#include <cmath>

namespace hermes::gym {

namespace {
constexpr char POUNDS[] = "pounds";
constexpr double POUND = 453.59237;
Unit chosen = Unit::Kilograms;

QString plain(double number) { return QString::number(number, 'g', 7); }
std::int64_t halfPounds(std::int64_t grams) { return std::llround(static_cast<double>(grams) / POUND * 2); }
}  // namespace

Unit unit() { return chosen; }

void useUnit(GymStore& store, Unit unit) {
    chosen = unit;
    store.set(POUNDS, unit == Unit::Pounds ? 1 : 0);
}

void readUnit(const GymStore& store) { chosen = store.setting(POUNDS, 0) ? Unit::Pounds : Unit::Kilograms; }

QString unitName() { return chosen == Unit::Pounds ? QStringLiteral("lb") : QStringLiteral("kg"); }

double unitGrams() { return chosen == Unit::Pounds ? POUND : 1000; }

QString weightNumber(std::int64_t grams) {
    if (chosen == Unit::Pounds) return plain(static_cast<double>(halfPounds(grams)) / 2);
    // Two decimals hold the smallest plate; what was typed in pounds would have three.
    return plain(static_cast<double>(std::llround(static_cast<double>(grams) / 10)) / 100);
}

QString weightText(std::int64_t grams) { return QStringLiteral("%1 %2").arg(weightNumber(grams), unitName()); }

std::optional<std::int64_t> parseWeight(const QString& text) {
    const auto thousandths = parseGrams(text);
    if (!thousandths || chosen == Unit::Kilograms) return thousandths;
    return std::llround(static_cast<double>(*thousandths) / 1000 * POUND);
}

QString wholeWeight(double grams) { return QLocale(QLocale::English).toString(std::llround(grams / unitGrams())); }

double weightStepGrams(const LibraryExercise* exercise) {
    if (chosen == Unit::Kilograms) return static_cast<double>(weightStep(exercise));
    const bool fine = exercise && (exercise->equipment == Equipment::Cable || exercise->equipment == Equipment::Bodyweight);
    return (fine ? 2.5 : 5) * POUND;
}

std::vector<double> poundPlatesPerSide(std::int64_t grams) {
    // In quarter pounds: half of the half pounds beside the bar.
    std::int64_t left = halfPounds(grams) - 90;
    std::vector<double> plates;
    for (const int plate : {180, 140, 100, 40, 20, 10})
        for (; left >= plate; left -= plate) plates.push_back(plate / 4.0);
    if (left != 0) return {};
    return plates;
}

QString platesText(std::int64_t grams) {
    QStringList plates;
    if (chosen == Unit::Pounds)
        for (const double plate : poundPlatesPerSide(grams)) plates << plain(plate);
    else
        for (const std::int64_t plate : platesPerSide(grams)) plates << weightNumber(plate);
    return plates.join(QStringLiteral(" + "));
}

}  // namespace hermes::gym

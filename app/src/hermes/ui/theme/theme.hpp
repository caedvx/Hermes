// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QEasingCurve>
#include <QFont>

namespace hermes::ui {

namespace colors {
inline const QColor Ground{0x0C, 0x0D, 0x0E};
inline const QColor Panel{0x14, 0x16, 0x18};
inline const QColor Raised{0x25, 0x29, 0x2C};
inline const QColor Ink{0xF2, 0xF3, 0xF3};
inline const QColor Ink2{0xC3, 0xC8, 0xCA};
inline const QColor Ink3{0x96, 0x9D, 0xA1};
/// Worked muscles and routes; thin marks need the brighter one.
inline const QColor Accent{0xBC, 0x14, 0x2C};
inline const QColor AccentMark{0xE0, 0x2A, 0x46};
/// What is still to do, beside the accent for what is done.
inline const QColor Target{0x2A, 0x82, 0xC4};
inline QColor white(double alpha) { return QColor::fromRgbF(1, 1, 1, static_cast<float>(alpha)); }
inline const QColor Line = white(0.07);
inline const QColor Edge = white(0.13);
}  // namespace colors

namespace motion {
inline constexpr int QUICK = 160;
inline constexpr int MOVE = 280;
QEasingCurve expoOut();
/// HERMES_SLOWMO stretches every duration so motion can be filmed.
int ms(int duration);
}  // namespace motion

namespace touch {
inline constexpr double TARGET = 48;
inline constexpr double GUTTER = 20;
inline constexpr double HOLD_MS = 450;
}  // namespace touch

/// Always the phone layout; the desktop window stands in for a phone.
inline constexpr bool isPhone() { return true; }

namespace type {
/// Call once the QGuiApplication exists.
void loadFonts();
/// Geist at `px` logical pixels with figures of equal width.
QFont text(double px, QFont::Weight weight = QFont::Medium);
}  // namespace type

}  // namespace hermes::ui

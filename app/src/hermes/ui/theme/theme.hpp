// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QEasingCurve>
#include <QFont>

namespace hermes::ui {

namespace colors {
/// Dark at first; useScheme() swaps all of them, for what is made or painted after it, on the main thread only.
inline QColor Ground{0x0C, 0x0D, 0x0E};
inline QColor Panel{0x14, 0x16, 0x18};
inline QColor Raised{0x25, 0x29, 0x2C};
/// What is typed into, in the light set apart from what is pressed.
inline QColor Field{0x25, 0x29, 0x2C};
inline QColor Ink{0xF2, 0xF3, 0xF3};
inline QColor Ink2{0xC3, 0xC8, 0xCA};
inline QColor Ink3{0x96, 0x9D, 0xA1};
/// Worked muscles and routes; thin marks need the brighter one.
inline QColor Accent{0xBC, 0x14, 0x2C};
inline QColor AccentMark{0xE0, 0x2A, 0x46};
/// What is still to do, beside the accent for what is done.
inline QColor Target{0x2A, 0x82, 0xC4};
/// Bars that are not the highlighted one.
inline QColor Bar{0x3A, 0x41, 0x45};
/// Behind a small picture in a row.
inline QColor Tile{0x1F, 0x23, 0x26};
/// A row a finger carries.
inline QColor Lifted{0x22, 0x26, 0x29};
/// The main button, from its top to its foot, and its words.
inline QColor Action{0xFB, 0xFB, 0xFB};
inline QColor ActionFoot{0xE4, 0xE6, 0xE6};
inline QColor OnAction{0x0C, 0x0D, 0x0E};
/// The muscle figure where nothing was trained: its muscles, the rest of it, and the first step of its scale.
inline QColor FigureMuscle{0x70, 0x7A, 0x81};
inline QColor FigureSkin{0x54, 0x5C, 0x62};
inline QColor FigureIdle{0x4A, 0x51, 0x56};
/// The ink, seen through: white in the dark, black in the light.
QColor white(double alpha);
inline QColor Line = QColor::fromRgbF(1, 1, 1, 0.07F);
inline QColor Edge = QColor::fromRgbF(1, 1, 1, 0.13F);
/// `ground` under a finger.
QColor pressed(const QColor& ground);
bool light();
void useScheme(bool light);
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
/// How much larger the phone's owner wants text, from 0.8 to 1.6. HERMES_TEXT_SCALE is stronger than what is set here.
void setScale(double scale);
double scale();
/// `px` in the owner's size: small text grows by all of the scale, from 60 on by nothing.
double sized(double px);
/// A height made for one line of small text, with room for the larger one.
double high(double px);
/// Geist in the owner's size, `px` at a scale of one, with figures of equal width.
QFont text(double px, QFont::Weight weight = QFont::Medium);
/// Just so many pixels, for text that fills a measured space.
QFont exact(double px, QFont::Weight weight = QFont::Medium);
}  // namespace type

}  // namespace hermes::ui

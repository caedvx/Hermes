// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/theme/theme.hpp"

#include <QFontDatabase>
#include <QPointF>

#include <cmath>

namespace hermes::ui {

namespace {
bool isLight = false;
}

namespace colors {

QColor white(double alpha) {
    QColor color = isLight ? QColor(0x12, 0x14, 0x16) : QColor(Qt::white);
    color.setAlphaF(static_cast<float>(alpha));
    return color;
}

bool light() { return isLight; }

void useScheme(bool light) {
    const auto pick = [light](QRgb dark, QRgb bright) { return QColor(light ? bright : dark); };
    isLight = light;
    Ground = pick(0x0C0D0E, 0xF6F6F5);
    Panel = pick(0x141618, 0xFFFFFF);
    Raised = pick(0x25292C, 0xE6E9E9);
    Ink = pick(0xF2F3F3, 0x121416);
    Ink2 = pick(0xC3C8CA, 0x3E4549);
    Ink3 = pick(0x969DA1, 0x626A6F);
    Accent = pick(0xBC142C, 0xBC142C);
    AccentMark = pick(0xE02A46, 0xB0122A);
    Target = pick(0x2A82C4, 0x1F6FAE);
    Bar = pick(0x3A4145, 0xC4CACD);
    Tile = pick(0x1F2326, 0xE3E6E7);
    Line = white(light ? 0.10 : 0.07);
    Edge = white(light ? 0.16 : 0.13);
}

}  // namespace colors

QEasingCurve motion::expoOut() {
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(0.22, 1.0), QPointF(0.36, 1.0), QPointF(1.0, 1.0));
    return curve;
}

int motion::ms(int duration) {
    static const double slow = [] {
        bool ok = false;
        const double factor = qEnvironmentVariable("HERMES_SLOWMO").toDouble(&ok);
        return ok && factor > 0 ? factor : 1.0;
    }();
    return static_cast<int>(std::lround(duration * slow));
}

void type::loadFonts() {
    for (const char* file : {"geist_medium", "geist_semi_bold", "geist_bold"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(QLatin1StringView(file)));
}

QFont type::text(double px, QFont::Weight weight) {
    QFont font(QStringLiteral("Geist"));
    font.setPixelSize(static_cast<int>(std::lround(px)));
    font.setWeight(weight);
    if (px >= 24) font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * px);
    font.setFeature("tnum", 1);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

}  // namespace hermes::ui

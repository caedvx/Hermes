// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/theme/theme.hpp"

#include <QFontDatabase>
#include <QPointF>

#include <algorithm>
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

QColor pressed(const QColor& ground) { return isLight ? ground.darker(108) : ground.lighter(132); }

bool light() { return isLight; }

void useScheme(bool light) {
    const auto pick = [light](QRgb dark, QRgb bright) { return QColor(light ? bright : dark); };
    isLight = light;
    Ground = pick(0x0C0D0E, 0xF6F6F5);
    Panel = pick(0x141618, 0xFFFFFF);
    Raised = pick(0x25292C, 0xE6E9E9);
    Field = pick(0x25292C, 0xFFFFFF);
    Ink = pick(0xF2F3F3, 0x121416);
    Ink2 = pick(0xC3C8CA, 0x3E4549);
    Ink3 = pick(0x969DA1, 0x626A6F);
    Accent = pick(0xBC142C, 0xBC142C);
    AccentMark = pick(0xE02A46, 0xB0122A);
    Target = pick(0x2A82C4, 0x1F6FAE);
    Bar = pick(0x3A4145, 0xC4CACD);
    Tile = pick(0x1F2326, 0xE3E6E7);
    Lifted = pick(0x222629, 0xFFFFFF);
    Action = pick(0xFBFBFB, 0x2B2E31);
    ActionFoot = pick(0xE4E6E6, 0x17191B);
    OnAction = pick(0x0C0D0E, 0xF6F6F5);
    FigureMuscle = pick(0x707A81, 0xACB3B8);
    FigureSkin = pick(0x545C62, 0x8A9298);
    FigureIdle = pick(0x4A5156, 0xB4BBC0);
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

namespace {
double wanted(double scale) {
    bool forced = false;
    const double other = qEnvironmentVariable("HERMES_TEXT_SCALE").toDouble(&forced);
    return std::clamp(forced ? other : scale, 0.8, 1.6);
}
double chosen = wanted(1);
QFont geist(double px, double spacing, QFont::Weight weight) {
    QFont font(QStringLiteral("Geist"));
    font.setPixelSize(static_cast<int>(std::lround(px)));
    font.setWeight(weight);
    if (spacing != 0) font.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
    font.setFeature("tnum", 1);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}
double spacing(double px) { return px >= 24 ? -0.025 * px : 0; }
}  // namespace

void type::setScale(double scale) { chosen = wanted(scale); }

double type::scale() { return chosen; }

double type::sized(double px) { return px * (1 + (chosen - 1) * std::clamp((60 - px) / 42, 0.0, 1.0)); }

double type::high(double px) { return px * (1 + std::max(0.0, chosen - 1) * 0.3); }

QFont type::text(double px, QFont::Weight weight) { return geist(sized(px), spacing(px) * sized(px) / px, weight); }

QFont type::exact(double px, QFont::Weight weight) { return geist(px, spacing(px), weight); }

}  // namespace hermes::ui

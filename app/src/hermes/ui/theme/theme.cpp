// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/theme/theme.hpp"

#include <QFontDatabase>
#include <QPointF>

#include <cmath>

namespace hermes::ui {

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

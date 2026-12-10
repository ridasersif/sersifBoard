#include "OneColorBackgroundView.h"

#include <algorithm>  // for clamp
#include <cmath>      // for lround
#include <cstdint>    // for uint32_t

#include "model/BackgroundConfig.h"               // for BackgroundConfig
#include "view/background/BackgroundView.h"       // for view
#include "view/background/PlainBackgroundView.h"  // for PlainBackgroundView

using namespace background_config_strings;
using namespace srb::view;

namespace {
Color lerpColor(Color a, Color b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto mix = [t](uint8_t x, uint8_t y) -> uint8_t {
        return static_cast<uint8_t>(std::clamp(std::lround(x + (y - x) * t), 0L, 255L));
    };
    return Color{mix(a.red, b.red), mix(a.green, b.green), mix(a.blue, b.blue)};
}

double rgbDistanceSq(Color a, Color b) {
    const double dr = (static_cast<double>(a.red) - b.red) / 255.0;
    const double dg = (static_cast<double>(a.green) - b.green) / 255.0;
    const double db = (static_cast<double>(a.blue) - b.blue) / 255.0;
    return dr * dr + dg * dg + db * db;
}
}  // namespace

Color OneColorBackgroundView::adaptLineColorToBoard(Color bg, Color candidate, bool isNeutralDefault) {
    const double bgLum = bg.getRelativeLuminance();

    if (!bg.isLight()) {
        // Dark or medium-dark chalkboard: keep lines chalk-like and hue-harmonized
        if (isNeutralDefault) {
            Color base = lerpColor(bg, Color{0xf8fafcU}, bgLum < 0.14 ? 0.44 : 0.56);
            double t = 0.48;
            while (base.getRelativeLuminance() < bgLum + 0.28 && t <= 0.90) {
                t += 0.12;
                base = lerpColor(bg, Color{0xf8fafcU}, t);
            }
            return base;
        }
        // Colored chalk line (e.g. red margin, Seyes blue, millimeter orange)
        Color res = candidate;
        double t = 0.0;
        while ((res.getRelativeLuminance() < bgLum + 0.24 || rgbDistanceSq(bg, res) < 0.08) && t < 0.85) {
            t += 0.20;
            res = lerpColor(candidate, Color{0xf8fafcU}, t);
        }
        return res;
    }

    // Light or tinted board: harmonize neutral paper lines with paper hue & enforce clear contrast
    const int maxC = std::max({bg.red, bg.green, bg.blue});
    const int minC = std::min({bg.red, bg.green, bg.blue});
    const bool isTinted = (maxC - minC) > 12;

    Color res = candidate;
    if (isNeutralDefault && isTinted) {
        const Color tintedDark = lerpColor(bg, Color{0x1e293bU}, 0.42);
        res = lerpColor(candidate, tintedDark, 0.52);
    }

    const double minDrop = isTinted ? 0.22 : 0.18;
    double step = 0.0;
    while ((res.getRelativeLuminance() > bgLum - minDrop || rgbDistanceSq(bg, res) < 0.05) && step < 0.85) {
        step += 0.18;
        res = lerpColor(res, Color{0x0f172aU}, 0.24);
    }
    return res;
}

OneColorBackgroundView::OneColorBackgroundView(double pageWidth, double pageHeight, Color backgroundColor,
                                               const BackgroundConfig& config, double defaultLineWidth,
                                               Color defaultLineColor, Color altDefaultLineColor):
        PlainBackgroundView(pageWidth, pageHeight, backgroundColor), lineWidth(defaultLineWidth) {

    config.loadValue(CFG_LINE_WIDTH, lineWidth);

    uint32_t hexColor = 0;
    if (backgroundColor.isLight()) {
        if (config.loadValueHex(CFG_FOREGROUND_COLOR_1, hexColor)) {
            foregroundColor = adaptLineColorToBoard(backgroundColor, Color(hexColor), false);
        } else {
            foregroundColor = adaptLineColorToBoard(backgroundColor, defaultLineColor, true);
        }
    } else {
        if (config.loadValueHex(CFG_ALT_FOREGROUND_COLOR_1, hexColor) ||
            config.loadValueHex(CFG_FOREGROUND_COLOR_1, hexColor)) {
            foregroundColor = adaptLineColorToBoard(backgroundColor, Color(hexColor), false);
        } else {
            foregroundColor = adaptLineColorToBoard(backgroundColor, altDefaultLineColor, true);
        }
        if (this->lineWidth < 0.85) {
            this->lineWidth = 0.85;
        }
    }
}

void srb::view::OneColorBackgroundView::multiplyLineWidth(double factor) { lineWidth *= factor; }

Color OneColorBackgroundView::getColorOr(const BackgroundConfig& config, const std::string& str,
                                         const Color& defaultColor) {
    if (uint32_t hexColor; config.loadValueHex(str, hexColor)) {
        return Color(hexColor);
    }
    return defaultColor;
}

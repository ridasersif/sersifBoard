#include "OneColorBackgroundView.h"

#include <algorithm>  // for clamp
#include <cmath>      // for lround
#include <cstdint>    // for uint32_t

#include "model/BackgroundConfig.h"               // for BackgroundConfig
#include "view/background/BackgroundView.h"       // for view
#include "view/background/PlainBackgroundView.h"  // for PlainBackgroundView

using namespace background_config_strings;
using namespace xoj::view;

namespace {
Color ensureDarkBoardLineContrast(Color bg, Color candidate) {
    if (candidate.getRelativeLuminance() >= bg.getRelativeLuminance() + 0.28) {
        return candidate;
    }
    auto lerp = [](uint8_t a, uint8_t b, double t) -> uint8_t {
        return static_cast<uint8_t>(std::clamp(std::lround(a + (b - a) * t), 0L, 255L));
    };
    return Color{lerp(bg.red, 248, 0.62), lerp(bg.green, 250, 0.62), lerp(bg.blue, 252, 0.62)};
}
}  // namespace

OneColorBackgroundView::OneColorBackgroundView(double pageWidth, double pageHeight, Color backgroundColor,
                                               const BackgroundConfig& config, double defaultLineWidth,
                                               Color defaultLineColor, Color altDefaultLineColor):
        PlainBackgroundView(pageWidth, pageHeight, backgroundColor), lineWidth(defaultLineWidth) {

    config.loadValue(CFG_LINE_WIDTH, lineWidth);

    if (backgroundColor.isLight()) {
        foregroundColor = getColorOr(config, CFG_FOREGROUND_COLOR_1, defaultLineColor);
    } else {
        foregroundColor = ensureDarkBoardLineContrast(
                backgroundColor, getColorOr(config, CFG_ALT_FOREGROUND_COLOR_1, altDefaultLineColor));
        if (this->lineWidth < 0.85) {
            this->lineWidth = 0.85;
        }
    }
}

void xoj::view::OneColorBackgroundView::multiplyLineWidth(double factor) { lineWidth *= factor; }

Color OneColorBackgroundView::getColorOr(const BackgroundConfig& config, const std::string& str,
                                         const Color& defaultColor) {
    if (uint32_t hexColor; config.loadValueHex(str, hexColor)) {
        return Color(hexColor);
    }
    return defaultColor;
}

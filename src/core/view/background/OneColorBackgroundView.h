/*
 * Sersif Board
 *
 * Class for backgrounds with lineWidth and a line color
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string

#include "util/Color.h"  // for Color

#include "PlainBackgroundView.h"  // for PlainBackgroundView

class BackgroundConfig;

namespace srb::view {
class OneColorBackgroundView: public PlainBackgroundView {
public:
    OneColorBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config,
                           double defaultLineWidth, Color defaultLineColor, Color altDefaultLineColor);
    virtual ~OneColorBackgroundView() = default;

    void multiplyLineWidth(double factor);

protected:
    /**
     * @brief Get the config's Hex value associated to the config string and make it a color.
     * Fallback to defaultColor if the value does not exist in config.
     */
    static Color getColorOr(const BackgroundConfig& config, const std::string& str, const Color& defaultColor);

    /**
     * @brief Adapt a ruling/margin line color cleanly to the current board background so lines remain
     * visually harmonious and readable on pure white, tinted pastel paper, and dark chalkboards alike.
     */
    static Color adaptLineColorToBoard(Color bg, Color candidate, bool isNeutralDefault);

protected:
    Color foregroundColor;
    double lineWidth;
};
};  // namespace srb::view

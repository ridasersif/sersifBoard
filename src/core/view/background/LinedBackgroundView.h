/*
 * Sersif Board
 *
 * Class for lined backgrounds (= ruled + vertical margin line)
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>  // for cairo_t

#include "model/BackgroundConfig.h"  // for BackgroundConfig
#include "util/Color.h"              // for Color

#include "RuledBackgroundView.h"  // for RuledBackgroundView

namespace srb::view {
class LinedBackgroundView: public RuledBackgroundView {
public:
    LinedBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config);
    virtual ~LinedBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

protected:
    Color vLineColor;
    double margin = 72.0;  // default = 1 inch. Negative values put the margin on the right hand side.

    constexpr static Color DEFAULT_V_LINE_COLOR = Colors::srb_deeppink;
    constexpr static Color ALT_DEFAULT_V_LINE_COLOR = Colors::srb_midnightblue;
};
};  // namespace srb::view

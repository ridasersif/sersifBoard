/*
 * Sersif Board
 *
 * Class for staves backgrounds
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>  // for cairo_t

#include "util/Color.h"  // for Color

#include "OneColorBackgroundView.h"  // for OneColorBackgroundView

class BackgroundConfig;

namespace srb::view {
class StavesBackgroundView: public OneColorBackgroundView {
public:
    StavesBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config);
    virtual ~StavesBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

protected:
    constexpr static Color DEFAULT_LINE_COLOR = Colors::black;
    constexpr static Color ALT_DEFAULT_LINE_COLOR = Colors::white;
    constexpr static double DEFAULT_LINE_WIDTH = 0.5;

    constexpr static double HEADER_SIZE = 80.0;
    constexpr static double FOOTER_SIZE = 60.0;
    constexpr static double MARGIN = 50.0;
    constexpr static double STAVES_SPACING = 40.0;  // Between two staves
    constexpr static double LINES_SPACING = 5.0;    // Between two lines within a staff
};
};  // namespace srb::view

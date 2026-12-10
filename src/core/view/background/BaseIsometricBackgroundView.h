/*
 * Sersif Board
 *
 * Base class for isometric backgrounds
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
class BaseIsometricBackgroundView: public OneColorBackgroundView {
public:
    BaseIsometricBackgroundView(double pageWidth, double pageHeight, Color backgroundColor,
                                const BackgroundConfig& config, double defaultLineWidth);
    virtual ~BaseIsometricBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

protected:
    virtual void paintGrid(cairo_t* cr, int cols, int rows, double xstep, double ystep, double xOffset,
                           double yOffset) const = 0;

protected:
    double triangleSize = 14.17;  // 5mm

    constexpr static Color DEFAULT_LINE_COLOR = Colors::srb_silver;
    constexpr static Color ALT_DEFAULT_LINE_COLOR = Colors::srb_darkslategray;
};
};  // namespace srb::view

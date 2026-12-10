/*
 * Sersif Board
 *
 * Class for isometric graph backgrounds
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>  // for cairo_t

#include "util/Color.h"  // for Color

#include "BaseIsometricBackgroundView.h"  // for BaseIsometricBackgroundView

class BackgroundConfig;

namespace srb::view {
class IsoDottedBackgroundView: public BaseIsometricBackgroundView {
public:
    IsoDottedBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config);
    virtual ~IsoDottedBackgroundView() = default;

protected:
    virtual void paintGrid(cairo_t* cr, int cols, int rows, double xstep, double ystep, double xOffset,
                           double yOffset) const override;

protected:
    constexpr static double DEFAULT_LINE_WIDTH = 1.5;
};
};  // namespace srb::view

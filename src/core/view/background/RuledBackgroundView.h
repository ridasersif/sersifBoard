/*
 * Sersif Board
 *
 * Class for ruled backgrounds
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
class RuledBackgroundView: public OneColorBackgroundView {
public:
    RuledBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config);
    virtual ~RuledBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

protected:
    double lineSpacing = 24.0;  // Between two horizontal lines

    constexpr static Color DEFAULT_H_LINE_COLOR = Colors::srb_dodgerblue;
    constexpr static Color ALT_DEFAULT_H_LINE_COLOR = Colors::srb_darkslategray;
    constexpr static double DEFAULT_LINE_WIDTH = 0.5;

    constexpr static double HEADER_SIZE = 80.0;
    constexpr static double FOOTER_SIZE = 60.0;
};
};  // namespace srb::view

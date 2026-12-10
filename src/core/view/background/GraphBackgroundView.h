/*
 * Sersif Board
 *
 * Class for graph backgrounds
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
class GraphBackgroundView: public OneColorBackgroundView {
public:
    GraphBackgroundView(double pageWidth, double pageHeight, Color backgroundColor, const BackgroundConfig& config);
    virtual ~GraphBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

protected:
    bool roundUpMargin = false;
    double margin = 0.0;
    double squareSize = 14.17;  // 5mm
    int boldLineInterval = 0;   // 0 means no bold lines, otherwise every Nth line is bold
    double boldLineWidth = 1.5;

    constexpr static Color DEFAULT_LINE_COLOR = Colors::srb_silver;
    constexpr static Color ALT_DEFAULT_LINE_COLOR = Colors::srb_darkslategray;
    constexpr static double DEFAULT_LINE_WIDTH = 0.5;
    constexpr static double DEFAULT_BOLD_LINE_WIDTH = 1.5;
};
};  // namespace srb::view

/*
 * Sersif Board
 *
 * Class for plain backgrounds
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <utility>  // for pair

#include <cairo.h>  // for cairo_t

#include "util/Color.h"  // for Color

#include "BackgroundView.h"  // for BackgroundView

namespace srb::view {
class PlainBackgroundView: public BackgroundView {
public:
    static constexpr size_t MAX_SCALED_CACHE_BYTES = 48 * 1024 * 1024;

    PlainBackgroundView(double pageWidth, double pageHeight, Color backgroundColor);
    virtual ~PlainBackgroundView() = default;

    virtual void draw(cairo_t* cr) const override;

    static void clearCaches();
    static size_t getScaledCacheBytes();

protected:
    Color backgroundColor;

    static std::pair<int, int> getIndexBounds(double min, double max, double step, double margin, double length);
};
};  // namespace srb::view

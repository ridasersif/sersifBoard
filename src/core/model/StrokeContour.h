/*
 * Sersif Board
 *
 * Helper class to add the contour of a stroke to a cairo context
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <vector>  // for vector

#include <cairo.h>

class Point;

namespace srb::view {
class StrokeContour final {
public:
    explicit StrokeContour(const std::vector<Point>& path);
    ~StrokeContour();
    void addToCairo(cairo_t* cr) const;
    void drawDebug(cairo_t* cr) const;

private:
    const std::vector<Point>& path;
};

class StrokeContourDashes final {
public:
    StrokeContourDashes(const std::vector<Point>& path, const std::vector<double>& dashPattern);
    ~StrokeContourDashes();
    /// Returns the new dash offset (= dashoffset + path length)
    double addToCairo(cairo_t* cr, double dashoffset) const;
    void drawDebug(cairo_t* cr) const;

private:
    const std::vector<Point>& path;
    const std::vector<double>& dashPattern;
};
};  // namespace srb::view

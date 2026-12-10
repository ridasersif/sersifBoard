/*
 * Sersif Board
 *
 * Range
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <limits>

namespace srb::util {
template <typename Float>
class Rectangle;
template <typename Float>
struct Point;
};

class Range final {
public:
    Range() = default;  // Empty range
    Range(double x, double y): minX(x), minY(y), maxX(x), maxY(y) {}
    Range(double minX, double minY, double maxX, double maxY): minX(minX), minY(minY), maxX(maxX), maxY(maxY) {}
    explicit Range(const srb::util::Rectangle<double>& r);

    void addPoint(double x, double y);
    void addPoint(const srb::util::Point<double>& p);

    [[nodiscard]] Range unite(const Range& other) const;
    [[nodiscard]] Range intersect(const Range& other) const;

    [[nodiscard]] double getX() const;
    [[nodiscard]] double getY() const;
    [[nodiscard]] double getWidth() const;
    [[nodiscard]] double getHeight() const;

    void addPadding(double padding);
    void translate(double dx, double dy);

    [[nodiscard]] bool empty() const;
    [[nodiscard]] bool isValid() const;  ///< A valid range is in particular not empty
    [[nodiscard]] bool contains(double x, double y) const;
    [[nodiscard]] bool contains(const srb::util::Rectangle<double>& r) const;

    double minX = std::numeric_limits<double>::max();
    double minY = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double maxY = std::numeric_limits<double>::lowest();
};

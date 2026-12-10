/*
 * Sersif Board
 *
 * Spotlight mode radial dim overlay for focused teaching
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>

#include "util/Rectangle.h"

class SpotlightOverlay {
public:
    static constexpr double MIN_RADIUS = 60.0;
    static constexpr double MAX_RADIUS = 360.0;
    static constexpr double DEFAULT_RADIUS = 140.0;
    static constexpr double MIN_DIM_OPACITY = 0.25;
    static constexpr double MAX_DIM_OPACITY = 0.92;
    static constexpr double DEFAULT_DIM_OPACITY = 0.70;
    static constexpr double DIRTY_MARGIN = 6.0;

    SpotlightOverlay() = default;

    void setEnabled(bool enabled);
    bool isEnabled() const;

    void setRadius(double r);
    double getRadius() const;

    void setDimOpacity(double a);
    double getDimOpacity() const;

    srb::util::Rectangle<int> updatePointer(double widgetX, double widgetY);
    void clearPointer();

    bool hasPointerPosition() const;
    double getPointerX() const;
    double getPointerY() const;

    void draw(cairo_t* cr, int viewportWidth, int viewportHeight) const;

private:
    srb::util::Rectangle<int> circleBounds(double cx, double cy) const;

    bool enabled = false;
    double radius = DEFAULT_RADIUS;
    double dimOpacity = DEFAULT_DIM_OPACITY;
    bool hasPointer = false;
    double pointerX = 0.0;
    double pointerY = 0.0;
    mutable bool centerCircleDrawn = false;
    mutable double lastCenterX = 0.0;
    mutable double lastCenterY = 0.0;
};

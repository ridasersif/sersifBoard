#include "SpotlightOverlay.h"

#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void SpotlightOverlay::setEnabled(bool enabled) {
    this->enabled = enabled;
    if (!enabled) {
        this->centerCircleDrawn = false;
    }
}

auto SpotlightOverlay::isEnabled() const -> bool { return this->enabled; }

void SpotlightOverlay::setRadius(double r) {
    if (!std::isfinite(r)) {
        this->radius = DEFAULT_RADIUS;
        return;
    }
    this->radius = std::clamp(r, MIN_RADIUS, MAX_RADIUS);
}

auto SpotlightOverlay::getRadius() const -> double { return this->radius; }

void SpotlightOverlay::setDimOpacity(double a) {
    if (!std::isfinite(a)) {
        this->dimOpacity = DEFAULT_DIM_OPACITY;
        return;
    }
    this->dimOpacity = std::clamp(a, MIN_DIM_OPACITY, MAX_DIM_OPACITY);
}

auto SpotlightOverlay::getDimOpacity() const -> double { return this->dimOpacity; }

auto SpotlightOverlay::circleBounds(double cx, double cy) const -> srb::util::Rectangle<int> {
    const double pad = this->radius + DIRTY_MARGIN;
    const int minX = static_cast<int>(std::floor(cx - pad));
    const int minY = static_cast<int>(std::floor(cy - pad));
    const int maxX = static_cast<int>(std::ceil(cx + pad));
    const int maxY = static_cast<int>(std::ceil(cy + pad));
    return {minX, minY, std::max(0, maxX - minX), std::max(0, maxY - minY)};
}

auto SpotlightOverlay::updatePointer(double widgetX, double widgetY) -> srb::util::Rectangle<int> {
    if (!std::isfinite(widgetX) || !std::isfinite(widgetY)) {
        return {};
    }
    auto dirty = circleBounds(widgetX, widgetY);
    if (this->hasPointer) {
        dirty.unite(circleBounds(this->pointerX, this->pointerY));
    } else if (this->centerCircleDrawn) {
        dirty.unite(circleBounds(this->lastCenterX, this->lastCenterY));
    }
    this->centerCircleDrawn = false;
    this->pointerX = widgetX;
    this->pointerY = widgetY;
    this->hasPointer = true;
    return dirty;
}

void SpotlightOverlay::clearPointer() {
    this->hasPointer = false;
    this->centerCircleDrawn = false;
}

auto SpotlightOverlay::hasPointerPosition() const -> bool { return this->hasPointer; }

auto SpotlightOverlay::getPointerX() const -> double { return this->pointerX; }

auto SpotlightOverlay::getPointerY() const -> double { return this->pointerY; }

void SpotlightOverlay::draw(cairo_t* cr, int viewportWidth, int viewportHeight) const {
    if (!this->enabled || !cr || viewportWidth <= 0 || viewportHeight <= 0) {
        return;
    }

    const double px = this->hasPointer ? this->pointerX : (static_cast<double>(viewportWidth) * 0.5);
    const double py = this->hasPointer ? this->pointerY : (static_cast<double>(viewportHeight) * 0.5);
    if (!this->hasPointer) {
        this->centerCircleDrawn = true;
        this->lastCenterX = px;
        this->lastCenterY = py;
    }

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    cairo_pattern_t* pat = cairo_pattern_create_radial(px, py, this->radius * 0.62, px, py, this->radius);
    cairo_pattern_add_color_stop_rgba(pat, 0.0, 5.0 / 255.0, 10.0 / 255.0, 20.0 / 255.0, 0.0);
    cairo_pattern_add_color_stop_rgba(pat, 0.72, 5.0 / 255.0, 10.0 / 255.0, 20.0 / 255.0, this->dimOpacity * 0.25);
    cairo_pattern_add_color_stop_rgba(pat, 1.0, 5.0 / 255.0, 10.0 / 255.0, 20.0 / 255.0, this->dimOpacity);

    cairo_set_source(cr, pat);
    cairo_rectangle(cr, 0.0, 0.0, static_cast<double>(viewportWidth), static_cast<double>(viewportHeight));
    cairo_fill(cr);
    cairo_pattern_destroy(pat);

    cairo_arc(cr, px, py, this->radius * 0.88, 0.0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);

    cairo_restore(cr);
}

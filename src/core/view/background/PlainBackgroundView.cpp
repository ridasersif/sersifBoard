#include "PlainBackgroundView.h"

#include <algorithm>  // for max, min
#include <cstdint>

#include "util/raii/CairoWrappers.h"
#include "util/safe_casts.h"                 // for ceil_cast, floor_cast
#include "view/background/BackgroundView.h"  // for BackgroundView, view

using namespace xoj::view;

namespace {
constexpr Color CHALK_GREEN_COLOR{0x074b38U};
constexpr Color CHALK_BLACK_COLOR{0x13161cU};
constexpr int CHALK_TEX_W = 1024;
constexpr int CHALK_TEX_H = 724;

double nextRand01(uint32_t& state) {
    state = state * 1664525U + 1013904223U;
    return static_cast<double>(state >> 8) / static_cast<double>(0x00FFFFFFU);
}

xoj::util::CairoSurfaceSPtr buildChalkboardSurface(Color baseColor, uint32_t seed) {
    xoj::util::CairoSurfaceSPtr surf(
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, CHALK_TEX_W, CHALK_TEX_H), xoj::util::adopt);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    // 1. Matte chalkboard base slate
    Util::cairo_set_source_rgbi(cr.get(), baseColor);
    cairo_paint(cr.get());

    const bool isGreen = (baseColor == CHALK_GREEN_COLOR);
    const double crR = isGreen ? 0.88 : 0.90;
    const double crG = isGreen ? 0.96 : 0.92;
    const double crB = isGreen ? 0.92 : 0.95;

    // 2. Subtle center chalk wear & dark edge vignette
    {
        cairo_pattern_t* vig = cairo_pattern_create_radial(
                CHALK_TEX_W * 0.50, CHALK_TEX_H * 0.48, CHALK_TEX_W * 0.12,
                CHALK_TEX_W * 0.50, CHALK_TEX_H * 0.50, CHALK_TEX_W * 0.66);
        cairo_pattern_add_color_stop_rgba(vig, 0.0, crR, crG, crB, 0.045);
        cairo_pattern_add_color_stop_rgba(vig, 0.55, 0.0, 0.0, 0.0, 0.0);
        cairo_pattern_add_color_stop_rgba(vig, 1.0, 0.0, 0.0, 0.0, 0.18);
        cairo_set_source(cr.get(), vig);
        cairo_paint(cr.get());
        cairo_pattern_destroy(vig);
    }

    uint32_t rng = seed;

    // 3. Soft chalk-dust smudges from repeatedly writing and erasing
    for (int i = 0; i < 24; ++i) {
        const double cx = (0.10 + 0.80 * nextRand01(rng)) * CHALK_TEX_W;
        const double cy = (0.12 + 0.76 * nextRand01(rng)) * CHALK_TEX_H;
        const double rx = (70.0 + 135.0 * nextRand01(rng));
        const double ry = (38.0 + 82.0 * nextRand01(rng));
        const double alpha = 0.015 + 0.026 * nextRand01(rng);

        cairo_save(cr.get());
        cairo_translate(cr.get(), cx, cy);
        cairo_rotate(cr.get(), -0.35 + 0.70 * nextRand01(rng));
        cairo_scale(cr.get(), 1.0, ry / rx);
        cairo_pattern_t* bloom = cairo_pattern_create_radial(0.0, 0.0, 0.0, 0.0, 0.0, rx);
        cairo_pattern_add_color_stop_rgba(bloom, 0.0, crR, crG, crB, alpha);
        cairo_pattern_add_color_stop_rgba(bloom, 0.6, crR, crG, crB, alpha * 0.42);
        cairo_pattern_add_color_stop_rgba(bloom, 1.0, crR, crG, crB, 0.0);
        cairo_set_source(cr.get(), bloom);
        cairo_arc(cr.get(), 0.0, 0.0, rx, 0.0, 6.2831853);
        cairo_fill(cr.get());
        cairo_pattern_destroy(bloom);
        cairo_restore(cr.get());
    }

    // 4. Sweeping chalkboard eraser / sponge wipe arcs
    cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
    for (int i = 0; i < 16; ++i) {
        const double x0 = (0.08 + 0.65 * nextRand01(rng)) * CHALK_TEX_W;
        const double y0 = (0.14 + 0.72 * nextRand01(rng)) * CHALK_TEX_H;
        const double dx = (140.0 + 240.0 * nextRand01(rng));
        const double dy = -55.0 + 110.0 * nextRand01(rng);
        const double cx1 = x0 + dx * 0.35;
        const double cy1 = y0 + dy * 0.15 + (-45.0 + 90.0 * nextRand01(rng));
        const double cx2 = x0 + dx * 0.70;
        const double cy2 = y0 + dy * 0.85 + (-45.0 + 90.0 * nextRand01(rng));
        cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.014 + 0.018 * nextRand01(rng));
        cairo_set_line_width(cr.get(), 24.0 + 34.0 * nextRand01(rng));
        cairo_move_to(cr.get(), x0, y0);
        cairo_curve_to(cr.get(), cx1, cy1, cx2, cy2, x0 + dx, y0 + dy);
        cairo_stroke(cr.get());
    }

    // 5. Faint ghosted chalk residue streaks where lines of text/formulas were erased
    for (int i = 0; i < 10; ++i) {
        const double x0 = (0.08 + 0.45 * nextRand01(rng)) * CHALK_TEX_W;
        const double y0 = (0.16 + 0.68 * nextRand01(rng)) * CHALK_TEX_H;
        const double len = 90.0 + 220.0 * nextRand01(rng);
        cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.012 + 0.014 * nextRand01(rng));
        cairo_set_line_width(cr.get(), 6.0 + 8.0 * nextRand01(rng));
        cairo_move_to(cr.get(), x0, y0);
        cairo_line_to(cr.get(), x0 + len, y0 + (-4.0 + 8.0 * nextRand01(rng)));
        cairo_stroke(cr.get());
    }

    // 6. Fine chalk dust micro-grain across the board
    for (int i = 0; i < 650; ++i) {
        const double px = nextRand01(rng) * CHALK_TEX_W;
        const double py = nextRand01(rng) * CHALK_TEX_H;
        const double r = 0.5 + 1.15 * nextRand01(rng);
        cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.02 + 0.055 * nextRand01(rng));
        cairo_arc(cr.get(), px, py, r, 0.0, 6.2831853);
        cairo_fill(cr.get());
    }

    return surf;
}

cairo_surface_t* getCachedChalkboardTexture(Color c) {
    if (c == CHALK_GREEN_COLOR) {
        static const xoj::util::CairoSurfaceSPtr tex = buildChalkboardSurface(CHALK_GREEN_COLOR, 0x53451FU);
        return tex.get();
    }
    if (c == CHALK_BLACK_COLOR) {
        static const xoj::util::CairoSurfaceSPtr tex = buildChalkboardSurface(CHALK_BLACK_COLOR, 0xB1AC9U);
        return tex.get();
    }
    return nullptr;
}
}  // namespace

PlainBackgroundView::PlainBackgroundView(double pageWidth, double pageHeight, Color backgroundColor):
        BackgroundView(pageWidth, pageHeight), backgroundColor(backgroundColor) {}

void PlainBackgroundView::draw(cairo_t* cr) const {
    if (cairo_surface_t* chalkTex = getCachedChalkboardTexture(this->backgroundColor)) {
        cairo_save(cr);
        cairo_scale(cr, this->pageWidth / static_cast<double>(CHALK_TEX_W),
                    this->pageHeight / static_cast<double>(CHALK_TEX_H));
        cairo_set_source_surface(cr, chalkTex, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
        cairo_paint(cr);
        cairo_restore(cr);
        return;
    }
    Util::cairo_set_source_rgbi(cr, this->backgroundColor);
    cairo_paint(cr);
}

std::pair<int, int> PlainBackgroundView::getIndexBounds(double min, double max, double step, double margin,
                                                        double length) {
    return {ceil_cast<int>(std::max(min, margin) / step), floor_cast<int>(std::min(max, length - margin) / step)};
}

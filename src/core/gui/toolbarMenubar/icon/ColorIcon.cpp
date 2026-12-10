#include "ColorIcon.h"

#include <algorithm>  // for clamp
#include <cmath>      // for M_PI, atan2, fabs, fmod, hypot
#include <cstdint>    // for uint32_t, uint8_t

#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"

namespace ColorIcon {
namespace {
void hsvToRgb(double hDeg, double s, double v, double& outR, double& outG, double& outB) {
    const double h = std::fmod(std::fmod(hDeg, 360.0) + 360.0, 360.0) / 60.0;
    const double c = v * s;
    const double x = c * (1.0 - std::fabs(std::fmod(h, 2.0) - 1.0));
    const double m = v - c;

    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    if (h < 1.0) {
        r = c;
        g = x;
    } else if (h < 2.0) {
        r = x;
        g = c;
    } else if (h < 3.0) {
        g = c;
        b = x;
    } else if (h < 4.0) {
        g = x;
        b = c;
    } else if (h < 5.0) {
        r = x;
        b = c;
    } else {
        r = c;
        b = x;
    }
    outR = r + m;
    outG = g + m;
    outB = b + m;
}
}  // namespace
namespace {
auto drawColorSurface(Color color, int size, int scale, bool circle, std::optional<Color> secondaryColor)
        -> srb::util::CairoSurfaceSPtr {
    srb::util::CairoSurfaceSPtr buf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size * scale, size * scale),
                                    srb::util::adopt);
    cairo_surface_set_device_scale(buf.get(), scale, scale);
    srb::util::CairoSPtr cr(cairo_create(buf.get()), srb::util::adopt);

    Util::cairo_set_source_rgbi(cr.get(), color, 1);

    constexpr double PADDING = 1.0;

    if (circle) {
        const double mid = 0.5 * size;
        const double radius = mid - PADDING;
        cairo_arc(cr.get(), mid, mid, radius, 0, 2 * M_PI);
        cairo_fill_preserve(cr.get());

        // Crisp subtle luminous rim so ultra-dark swatches pop on dark crimson pill and light swatches stay defined
        cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.36);
        cairo_set_line_width(cr.get(), 0.9);
        cairo_stroke(cr.get());
    } else {
        cairo_rectangle(cr.get(), PADDING, PADDING, size - 2 * PADDING, size - 2 * PADDING);
        cairo_fill_preserve(cr.get());

        cairo_set_source_rgba(cr.get(), 0.06, 0.09, 0.16, 0.28);
        cairo_set_line_width(cr.get(), 1.0);
        cairo_stroke(cr.get());
    }

    if (secondaryColor) {
        Util::cairo_set_source_rgbi(cr.get(), secondaryColor.value(), 1);

        const double indicatorMid = size - 2 * PADDING;
        const double indicatorRadius = (0.5 * size) - PADDING;
        cairo_arc(cr.get(), indicatorMid, indicatorMid, indicatorRadius, M_PI, M_PI / 2);
        cairo_fill_preserve(cr.get());

        cairo_set_source_rgba(cr.get(), 0.06, 0.09, 0.16, 0.28);
        cairo_set_line_width(cr.get(), 0.85);
        cairo_stroke(cr.get());
    }

    return buf;
}
}  // namespace

/**
 * Create a new GtkImage with preview color (2x HiDPI crispness)
 */
auto newGtkImage(Color color, int size, bool circle, std::optional<Color> secondaryColor) -> GtkWidget* {
    constexpr int SCALE = 2;
    auto surface = drawColorSurface(color, size, SCALE, circle, secondaryColor);
    GtkWidget* w = gtk_image_new_from_surface(surface.get());
    gtk_widget_show(w);
    return w;
}

/**
 * Create a smooth, vivid full-spectrum rainbow color wheel GtkImage
 */
auto newColorWheelGtkImage(Color activeColor, int size) -> GtkWidget* {
    constexpr int SCALE = 2;
    const int pxSize = size * SCALE;
    srb::util::CairoSurfaceSPtr buf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pxSize, pxSize),
                                    srb::util::adopt);
    cairo_surface_flush(buf.get());

    unsigned char* data = cairo_image_surface_get_data(buf.get());
    const int stride = cairo_image_surface_get_stride(buf.get());
    const double pxCenter = 0.5 * pxSize;
    const double pxRadius = (0.5 * size - 1.0) * SCALE;

    for (int y = 0; y < pxSize; ++y) {
        auto* row = reinterpret_cast<uint32_t*>(data + y * stride);
        for (int x = 0; x < pxSize; ++x) {
            const double dx = (x + 0.5) - pxCenter;
            const double dy = (y + 0.5) - pxCenter;
            const double dist = std::hypot(dx, dy);
            const double cov = std::clamp(pxRadius + 0.5 - dist, 0.0, 1.0);
            if (cov <= 0.0) {
                row[x] = 0U;
                continue;
            }
            const double normR = std::clamp(dist / pxRadius, 0.0, 1.0);
            const double angleDeg = std::atan2(dy, dx) * (180.0 / M_PI);
            // Smooth full-spectrum rainbow matching mockup COLOR_SELECT
            const double hueDeg = std::fmod(angleDeg + 450.0, 360.0);
            const double sat = std::clamp(0.18 + 0.82 * std::pow(normR, 0.72), 0.0, 1.0);
            double r = 1.0;
            double g = 1.0;
            double b = 1.0;
            hsvToRgb(hueDeg, sat, 1.0, r, g, b);

            const auto a8 = static_cast<uint8_t>(std::lround(cov * 255.0));
            const auto r8 = static_cast<uint8_t>(std::lround(r * cov * 255.0));
            const auto g8 = static_cast<uint8_t>(std::lround(g * cov * 255.0));
            const auto b8 = static_cast<uint8_t>(std::lround(b * cov * 255.0));
            row[x] = (static_cast<uint32_t>(a8) << 24) | (static_cast<uint32_t>(r8) << 16) |
                     (static_cast<uint32_t>(g8) << 8) | static_cast<uint32_t>(b8);
        }
    }
    cairo_surface_mark_dirty(buf.get());
    cairo_surface_set_device_scale(buf.get(), SCALE, SCALE);

    srb::util::CairoSPtr cr(cairo_create(buf.get()), srb::util::adopt);
    const double cx = 0.5 * size;
    const double cy = 0.5 * size;
    const double r = cx - 1.0;

    // Crisp subtle white outer rim so rainbow wheel pops cleanly on all 6 themes
    cairo_arc(cr.get(), cx, cy, r - 0.35, 0, 2 * M_PI);
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.85);
    cairo_set_line_width(cr.get(), 0.9);
    cairo_stroke(cr.get());

    // Center indicator dot reflecting activeColor inside crisp white halo
    cairo_arc(cr.get(), cx, cy, r * 0.30, 0, 2 * M_PI);
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.96);
    cairo_fill(cr.get());

    cairo_arc(cr.get(), cx, cy, r * 0.19, 0, 2 * M_PI);
    Util::cairo_set_source_rgbi(cr.get(), activeColor, 1.0);
    cairo_fill_preserve(cr.get());
    cairo_set_source_rgba(cr.get(), 0.06, 0.09, 0.16, 0.25);
    cairo_set_line_width(cr.get(), 0.5);
    cairo_stroke(cr.get());

    GtkWidget* w = gtk_image_new_from_surface(buf.get());
    gtk_widget_show(w);
    return w;
}

/**
 * Create a new GdkPixbuf* with preview color
 */
auto newGdkPixbuf(Color color, int size, bool circle, std::optional<Color> secondaryColor)
        -> srb::util::GObjectSPtr<GdkPixbuf> {
    auto buf = drawColorSurface(color, size, 1, circle, secondaryColor);
    return srb::util::GObjectSPtr<GdkPixbuf>(gdk_pixbuf_get_from_surface(buf.get(), 0, 0, size, size),
                                             srb::util::adopt);
}
};  // namespace ColorIcon

#include "ColorIcon.h"

#include <cmath>  // for M_PI

#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"

namespace ColorIcon {
namespace {
auto drawColorSurface(Color color, int size, int scale, bool circle, std::optional<Color> secondaryColor)
        -> xoj::util::CairoSurfaceSPtr {
    xoj::util::CairoSurfaceSPtr buf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size * scale, size * scale),
                                    xoj::util::adopt);
    cairo_surface_set_device_scale(buf.get(), scale, scale);
    xoj::util::CairoSPtr cr(cairo_create(buf.get()), xoj::util::adopt);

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
 * Create a sleek 4-sector chromatic wheel GtkImage matching modern board palettes
 */
auto newColorWheelGtkImage(Color activeColor, int size) -> GtkWidget* {
    constexpr int SCALE = 2;
    xoj::util::CairoSurfaceSPtr buf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size * SCALE, size * SCALE),
                                    xoj::util::adopt);
    cairo_surface_set_device_scale(buf.get(), SCALE, SCALE);
    xoj::util::CairoSPtr cr(cairo_create(buf.get()), xoj::util::adopt);

    const double cx = 0.5 * size;
    const double cy = 0.5 * size;
    const double r = cx - 1.0;

    // 4 vivid chromatic petals (top-right orange/coral, bottom-right violet/magenta, bottom-left cyan, top-left lime)
    struct Sector {
        double a0;
        double a1;
        double red;
        double green;
        double blue;
    };
    const Sector sectors[] = {
            {-M_PI * 0.5 + 0.08, 0.0 - 0.08, 0.97, 0.49, 0.24},         // Top-Right Coral Orange
            {0.0 + 0.08, M_PI * 0.5 - 0.08, 0.80, 0.28, 0.86},          // Bottom-Right Violet Magenta
            {M_PI * 0.5 + 0.08, M_PI - 0.08, 0.27, 0.75, 0.88},         // Bottom-Left Sky Cyan
            {M_PI + 0.08, M_PI * 1.5 - 0.08, 0.55, 0.80, 0.26},         // Top-Left Fresh Lime
    };

    for (const auto& s: sectors) {
        cairo_move_to(cr.get(), cx, cy);
        cairo_arc(cr.get(), cx, cy, r, s.a0, s.a1);
        cairo_close_path(cr.get());
        cairo_set_source_rgb(cr.get(), s.red, s.green, s.blue);
        cairo_fill(cr.get());
    }

    // Crisp white 4-point star separator lines in center
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.96);
    cairo_set_line_width(cr.get(), 1.5);
    cairo_move_to(cr.get(), cx - r, cy);
    cairo_line_to(cr.get(), cx + r, cy);
    cairo_move_to(cr.get(), cx, cy - r);
    cairo_line_to(cr.get(), cx, cy + r);
    cairo_stroke(cr.get());

    // Center diamond / dot reflecting custom selection subtly
    cairo_arc(cr.get(), cx, cy, r * 0.26, 0, 2 * M_PI);
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_fill(cr.get());

    cairo_arc(cr.get(), cx, cy, r * 0.14, 0, 2 * M_PI);
    Util::cairo_set_source_rgbi(cr.get(), activeColor, 0.92);
    cairo_fill(cr.get());

    GtkWidget* w = gtk_image_new_from_surface(buf.get());
    gtk_widget_show(w);
    return w;
}

/**
 * Create a new GdkPixbuf* with preview color
 */
auto newGdkPixbuf(Color color, int size, bool circle, std::optional<Color> secondaryColor)
        -> xoj::util::GObjectSPtr<GdkPixbuf> {
    auto buf = drawColorSurface(color, size, 1, circle, secondaryColor);
    return xoj::util::GObjectSPtr<GdkPixbuf>(gdk_pixbuf_get_from_surface(buf.get(), 0, 0, size, size),
                                             xoj::util::adopt);
}
};  // namespace ColorIcon

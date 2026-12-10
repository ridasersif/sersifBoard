#include "ImageBackgroundView.h"

#include <algorithm>  // for clamp, max, min
#include <cmath>      // for floor, ceil

#include <gdk-pixbuf/gdk-pixbuf.h>  // for gdk_pixbuf_get_height, gdk_pixbuf_new_subpixbuf
#include <gdk/gdk.h>                // for gdk_cairo_set_source_pixbuf

#include "model/BackgroundImage.h"           // for BackgroundImage
#include "util/raii/GObjectSPtr.h"           // for GObjectSPtr, adopt
#include "view/background/BackgroundView.h"  // for BackgroundView, view

using namespace srb::view;

ImageBackgroundView::ImageBackgroundView(double pageWidth, double pageHeight, const BackgroundImage& image):
        BackgroundView(pageWidth, pageHeight), image(image) {}

void ImageBackgroundView::draw(cairo_t* cr) const {
    const GdkPixbuf* pixbuff = this->image.getPixbuf();
    if (!pixbuff) {
        return;
    }

    const int width = gdk_pixbuf_get_width(pixbuff);
    const int height = gdk_pixbuf_get_height(pixbuff);
    if (width <= 0 || height <= 0 || this->pageWidth <= 0.0 || this->pageHeight <= 0.0) {
        return;
    }

    cairo_matrix_t matrix = {0};
    cairo_get_matrix(cr, &matrix);

    const double sx = this->pageWidth / width;
    const double sy = this->pageHeight / height;

    double cx1 = 0.0;
    double cy1 = 0.0;
    double cx2 = 0.0;
    double cy2 = 0.0;
    cairo_clip_extents(cr, &cx1, &cy1, &cx2, &cy2);

    cairo_scale(cr, sx, sy);

    cairo_surface_t* target = cairo_get_target(cr);
    const bool isImageTarget = (target != nullptr && cairo_surface_get_type(target) == CAIRO_SURFACE_TYPE_IMAGE);

    if (isImageTarget && cx2 > cx1 && cy2 > cy1) {
        const int px1 = std::clamp(static_cast<int>(std::floor(cx1 / sx)) - 1, 0, width);
        const int py1 = std::clamp(static_cast<int>(std::floor(cy1 / sy)) - 1, 0, height);
        const int px2 = std::clamp(static_cast<int>(std::ceil(cx2 / sx)) + 1, 0, width);
        const int py2 = std::clamp(static_cast<int>(std::ceil(cy2 / sy)) + 1, 0, height);
        const int pw = px2 - px1;
        const int ph = py2 - py1;
        if (pw <= 0 || ph <= 0) {
            cairo_set_matrix(cr, &matrix);
            return;
        }
        if (pw < width || ph < height) {
            srb::util::GObjectSPtr<GdkPixbuf> sub(
                    gdk_pixbuf_new_subpixbuf(const_cast<GdkPixbuf*>(pixbuff), px1, py1, pw, ph), srb::util::adopt);
            if (sub) {
                gdk_cairo_set_source_pixbuf(cr, sub.get(), px1, py1);
                cairo_paint(cr);
                cairo_set_matrix(cr, &matrix);
                return;
            }
        }
    }

    gdk_cairo_set_source_pixbuf(cr, pixbuff, 0, 0);
    cairo_paint(cr);

    cairo_set_matrix(cr, &matrix);
}

#include "StrokeToolFilledHighlighterView.h"

#include <vector>

#include "model/Point.h"
#include "util/Color.h"
#include "util/Range.h"
#include "util/raii/CairoWrappers.h"
#include "view/StrokeViewHelper.h"

using namespace srb::view;

StrokeToolFilledHighlighterView::StrokeToolFilledHighlighterView(const StrokeHandler* strokeHandler,
                                                                 const Stroke& stroke, Repaintable* parent):
        StrokeToolFilledView(strokeHandler, stroke, parent) {}

StrokeToolFilledHighlighterView::~StrokeToolFilledHighlighterView() noexcept = default;

void StrokeToolFilledHighlighterView::draw(cairo_t* cr) const {

    this->flushBufferTo(this->drawScratch);
    const std::vector<Point>& pts = this->drawScratch;
    if (pts.empty()) {
        // The input sequence has probably been cancelled. This view should soon be deleted
        return;
    }

    this->filling.appendSegments(pts);

    bool justInitialized = false;
    if (!this->mask.isInitialized()) {
        // Initialize mask on first call
        this->mask = this->createMask(cr);
        if (!mask.isInitialized()) {
            /*
             * The user might be drawing on a page that is not visible at all:
             * e.g. https://github.com/xournalpp/xournalpp/pull/4158#issuecomment-1385954494
             */
            return;
        }
        justInitialized = true;
    }

    this->expandDrawnRange(pts);

    if (this->singleDot) {
        this->drawDot(this->mask.get(), pts.back());
    } else if (pts.size() > 1 || justInitialized) {
        /*
         * Upon adding a segment, the filling can actually shrink.
         * We wipe the portion of the mask that can change: the convex hull of the added points + the first point
         */
        Range wipe(filling.firstPoint.x, filling.firstPoint.y);

        for (const auto& p: pts) {
            wipe.addPoint(p.x, p.y);
        }

        if (wipe.isValid()) {
            wipe.addPadding(0.5 * this->strokeWidth + 1.0);
            this->mask.wipeRange(wipe);

            /*
             * Draw both the filling and the stroke alike on the mask, clipped to the wiped region
             */
            srb::util::CairoSaveGuard maskGuard(this->mask.get());
            cairo_rectangle(this->mask.get(), wipe.minX, wipe.minY, wipe.getWidth(), wipe.getHeight());
            cairo_clip(this->mask.get());

            cairo_set_line_width(this->mask.get(), this->strokeWidth);
            StrokeViewHelper::pathToCairo(this->mask.get(), this->filling.contour);
            cairo_fill_preserve(this->mask.get());
            cairo_stroke(this->mask.get());
        }
    }

    srb::util::CairoSaveGuard saveGuard(cr);
    Util::cairo_set_source_argb(cr, this->strokeColor);
    cairo_set_operator(cr, this->cairoOp);

    if (this->drawnRange.isValid()) {
        double cx1 = 0.0, cy1 = 0.0, cx2 = 0.0, cy2 = 0.0;
        cairo_clip_extents(cr, &cx1, &cy1, &cx2, &cy2);
        if (cx1 < this->drawnRange.minX || cy1 < this->drawnRange.minY || cx2 > this->drawnRange.maxX ||
            cy2 > this->drawnRange.maxY) {
            cairo_rectangle(cr, this->drawnRange.minX, this->drawnRange.minY, this->drawnRange.getWidth(),
                            this->drawnRange.getHeight());
            cairo_clip(cr);
        }
    }

    this->mask.blitTo(cr);
}

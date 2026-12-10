#include "StrokeToolView.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <numeric>

#include "control/tools/StrokeHandler.h"
#include "model/LineStyle.h"
#include "model/Stroke.h"
#include "util/Assert.h"
#include "util/Color.h"
#include "util/PairView.h"
#include "util/Range.h"
#include "util/raii/CairoWrappers.h"  // for CairoSaveGuard
#include "view/Repaintable.h"
#include "view/StrokeViewHelper.h"

using namespace srb::view;

StrokeToolView::StrokeToolView(const StrokeHandler* strokeHandler, const Stroke& stroke, Repaintable* parent):
        BaseStrokeToolView(parent, stroke), strokeHandler(strokeHandler), pointBuffer(stroke.getPointVector()) {
    this->registerToPool(strokeHandler->getViewPool());
    parent->flagDirtyRegion(Range(stroke.getBoundingBox()));
}

StrokeToolView::~StrokeToolView() noexcept { this->unregisterFromPool(); }

bool StrokeToolView::isViewOf(const OverlayBase* overlay) const { return overlay == this->strokeHandler; }

void StrokeToolView::draw(cairo_t* cr) const {

    this->flushBufferTo(this->drawScratch);
    const std::vector<Point>& pts = this->drawScratch;
    if (pts.empty()) {
        // The input sequence has probably been cancelled. This view should soon be deleted
        return;
    }
    // pts.front() is the last point we painted on the mask during the last iteration (see flushBufferTo())

    if (!mask.isInitialized()) {
        // Initialize the mask on first call
        mask = createMask(cr);
        if (!mask.isInitialized()) {
            /*
             * The user might be drawing on a page that is not visible at all:
             * e.g. https://github.com/xournalpp/xournalpp/pull/4158#issuecomment-1385954494
             */
            return;
        }
    }

    this->expandDrawnRange(pts);

    srb::util::CairoSaveGuard saveGuard(cr);
    cairo_set_operator(cr, this->cairoOp);

    this->drawFilling(cr, pts);  // Noop in the base class.

    Util::cairo_set_source_argb(cr, strokeColor);

    if (pts.size() > 1) {
        // Draw the new segments on the mask
        if (pts.front().z == Point::NO_PRESSURE) {
            StrokeViewHelper::drawNoPressure(this->mask.get(), pts, this->strokeWidth, this->lineStyle,
                                             this->dashOffset);
            if (this->lineStyle.hasDashes()) {
                // Keep the offset up to date, so we do not have to redraw the entire stroke every time.
                PairView segments(pts);
                this->dashOffset =
                        std::transform_reduce(segments.begin(), segments.end(), this->dashOffset, std::plus<>(),
                                              [](auto& seg) { return seg.front().lineLengthTo(seg.back()); });
            }
        } else {
            this->dashOffset =
                    StrokeViewHelper::drawWithPressure(this->mask.get(), pts, this->lineStyle, this->dashOffset);
        }
    } else if (this->singleDot) {
        this->drawDot(this->mask.get(), pts.back());
    }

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

void StrokeToolView::on(StrokeToolView::AddPointRequest, const Point& p) {
    this->singleDot = false;
    srb_assert(!this->pointBuffer.empty());  // front() is the last point we painted on the mask (see flushBuffer())
    Point lastPoint = this->pointBuffer.back();
    this->pointBuffer.emplace_back(p);
    this->parent->flagDirtyRegion(this->getRepaintRange(lastPoint, p));
}

void StrokeToolView::on(StrokeToolView::ThickenFirstPointRequest, double newWidth) {
    srb_assert(newWidth > 0.0);
    srb_assert(this->pointBuffer.size() == 1);
    Point& p = this->pointBuffer.back();
    srb_assert(p.z <= newWidth);  // Thicken means thicken
    p.z = newWidth;
    Range rg = Range(p.x, p.y);
    rg.addPadding(0.5 * newWidth + 1.0);
    this->parent->flagDirtyRegion(rg);
}

void StrokeToolView::deleteOn(StrokeToolView::CancellationRequest, const Range& rg) {
    this->pointBuffer.clear();
    this->parent->drawAndDeleteToolView(this, rg);
}

void StrokeToolView::on(StrokeToolView::StrokeReplacementRequest, const Stroke& newStroke) {
    if (this->mask.isInitialized()) {
        // only wipe mask it actually exists (the view has already been drawn at least once)
        this->mask.wipe();
    }
    this->drawnRange = Range();
    this->pointBuffer = newStroke.getPointVector();
    this->dashOffset = 0;
    this->strokeWidth = newStroke.getWidth();
    srb_assert(this->strokeColor == strokeColorWithAlpha(newStroke));
    srb_assert(this->lineStyle == newStroke.getLineStyle());
}

void StrokeToolView::deleteOn(StrokeToolView::FinalizationRequest, const Range& rg) {
    this->parent->drawAndDeleteToolView(this, rg);
}

auto StrokeToolView::getRepaintRange(const Point& lastPoint, const Point& addedPoint) const -> Range {
    const double lastWidth = lastPoint.z == Point::NO_PRESSURE ? this->strokeWidth : lastPoint.z;
    const double addedWidth = addedPoint.z == Point::NO_PRESSURE ? this->strokeWidth : addedPoint.z;
    const double width = std::max(lastWidth, addedWidth);
    Range rg(lastPoint.x, lastPoint.y);
    rg.addPoint(addedPoint.x, addedPoint.y);
    rg.addPadding(0.5 * width + 1.0);
    return rg;
}

void StrokeToolView::drawDot(cairo_t* cr, const Point& p) const {
    cairo_set_line_width(cr, p.z == Point::NO_PRESSURE ? this->strokeWidth : p.z);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, p.x, p.y);
    cairo_line_to(cr, p.x, p.y);
    cairo_stroke(cr);
}

void StrokeToolView::flushBufferTo(std::vector<Point>& out) const {
    out.clear();
    std::swap(this->pointBuffer, out);
    if (!out.empty()) {
        // Keep the last point in the buffer - to be used in the next iteration
        if (this->pointBuffer.capacity() < 8) {
            this->pointBuffer.reserve(8);
        }
        this->pointBuffer.emplace_back(out.back());
    }
}

void StrokeToolView::expandDrawnRange(const std::vector<Point>& pts) const {
    double maxW = this->strokeWidth;
    Range segRg;
    for (const auto& p: pts) {
        segRg.addPoint(p.x, p.y);
        if (p.z != Point::NO_PRESSURE && p.z > maxW) {
            maxW = p.z;
        }
    }
    if (segRg.isValid()) {
        segRg.addPadding(0.5 * maxW + 1.0);
        this->drawnRange = this->drawnRange.unite(segRg);
    }
}

std::vector<Point> StrokeToolView::flushBuffer() const {
    std::vector<Point> pts;
    this->flushBufferTo(pts);
    return pts;
}

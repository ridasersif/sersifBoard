#include "StrokeToolFilledView.h"

#include <algorithm>

#include "model/Stroke.h"
#include "util/Assert.h"
#include "util/Color.h"
#include "util/Range.h"
#include "view/Repaintable.h"
#include "view/StrokeViewHelper.h"

using namespace srb::view;

static const Point& setupFirstPoint(const Stroke& s) {
    const auto& pts = s.getPointVector();
    srb_assert(!pts.empty());
    return pts.front();
}

StrokeToolFilledView::StrokeToolFilledView(const StrokeHandler* strokeHandler, const Stroke& stroke,
                                           Repaintable* parent):
        StrokeToolView(strokeHandler, stroke, parent), filling(stroke.getFill() / 255.0, setupFirstPoint(stroke)) {}

StrokeToolFilledView::~StrokeToolFilledView() noexcept = default;

void StrokeToolFilledView::drawFilling(cairo_t* cr, const std::vector<Point>& pts) const {
    this->filling.appendSegments(pts);
    /*
     * Draw the filling directly (not through the mask)
     *   Upon adding a segment, the filling can actually shrink, making it easier to redraw the filling every time.
     */
    StrokeViewHelper::pathToCairo(cr, this->filling.contour);
    Util::cairo_set_source_rgbi(cr, strokeColor, this->filling.alpha);
    cairo_fill(cr);
}

void StrokeToolFilledView::on(StrokeToolView::AddPointRequest, const Point& p) {
    this->singleDot = false;
    srb_assert(!this->pointBuffer.empty());
    Point lastPoint = this->pointBuffer.back();
    this->pointBuffer.emplace_back(p);
    Range rg(lastPoint.x, lastPoint.y);
    rg.addPoint(p.x, p.y);
    // Add the first point, so that the range covers all the filling changes and closing edge
    rg.addPoint(this->filling.firstPoint.x, this->filling.firstPoint.y);
    const double lastWidth = lastPoint.z == Point::NO_PRESSURE ? this->strokeWidth : lastPoint.z;
    const double addedWidth = p.z == Point::NO_PRESSURE ? this->strokeWidth : p.z;
    rg.addPadding(0.5 * std::max({lastWidth, addedWidth, this->strokeWidth}) + 1.0);
    this->parent->flagDirtyRegion(rg);
}

void StrokeToolFilledView::on(StrokeToolView::StrokeReplacementRequest, const Stroke& newStroke) {
    StrokeToolView::on(STROKE_REPLACEMENT_REQUEST, newStroke);
    this->filling.contour = this->pointBuffer;
    if (!this->pointBuffer.empty()) {
        const Point& fp = this->pointBuffer.front();
        this->filling.firstPoint = srb::util::Point<double>(fp.x, fp.y);
    }
}

void StrokeToolFilledView::FillingData::appendSegments(const std::vector<Point>& pts) {
    srb_assert(!pts.empty());
    // Add new points to the contour
    // contour.back() == pts.front(), so we skip it.
    std::copy(std::next(pts.begin()), pts.end(), std::back_inserter(contour));
}

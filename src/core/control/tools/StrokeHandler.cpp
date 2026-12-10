#include "StrokeHandler.h"

#include <algorithm>  // for max, min
#include <cmath>      // for ceil, pow, abs
#include <limits>     // for numeric_limits
#include <memory>     // for unique_ptr, mak...
#include <utility>    // for move
#include <vector>     // for vector

#include <gdk/gdk.h>  // for GdkEventKey

#include "control/Control.h"                          // for Control
#include "control/ToolEnums.h"                        // for DRAWING_TYPE_ST...
#include "control/ToolHandler.h"                      // for ToolHandler
#include "control/layer/LayerController.h"            // for LayerController
#include "control/settings/Settings.h"                // for Settings
#include "control/settings/SettingsEnums.h"           // for EmptyLastPageAppendType
#include "control/shaperecognizer/ShapeRecognizer.h"  // for ShapeRecognizer
#include "control/tools/InputHandler.h"               // for InputHandler::P...
#include "control/tools/ProInkEngine.h"               // for ProInkEngine
#include "control/tools/SnapToGridInputHandler.h"     // for SnapToGridInput...
#include "control/tools/StrokeStabilizerEnum.h"       // for AveragingMethod...
#include "gui/inputdevices/PositionInputData.h"       // for PositionInputData
#include "model/Document.h"                           // for Document
#include "model/Element.h"
#include "model/Layer.h"                                    // for Layer
#include "model/LineStyle.h"                                // for LineStyle
#include "model/Stroke.h"                                   // for Stroke, STROKE_...
#include "model/SrbPage.h"                                  // for SrbPage
#include "undo/InsertUndoAction.h"                          // for InsertUndoAction
#include "undo/RecognizerUndoAction.h"                      // for RecognizerUndoA...
#include "undo/UndoRedoHandler.h"                           // for UndoRedoHandler
#include "util/Assert.h"                                    // for srb_assert
#include "util/DispatchPool.h"                              // for DispatchPool
#include "util/Range.h"                                     // for Range
#include "util/Rectangle.h"                                 // for Rectangle, util
#include "view/overlays/StrokeToolFilledHighlighterView.h"  // for StrokeToolFilledHighlighterView
#include "view/overlays/StrokeToolFilledView.h"             // for StrokeToolFilledView
#include "view/overlays/StrokeToolView.h"                   // for StrokeToolView

#include "StrokeStabilizer.h"  // for Base, get

using srb::util::Rectangle;

StrokeHandler::StrokeHandler(Control* control, const PageRef& page):
        InputHandler(control, page),
        snappingHandler(control->getSettings()),
        stabilizer(StrokeStabilizer::get(control->getSettings())),
        viewPool(std::make_shared<srb::util::DispatchPool<srb::view::StrokeToolView>>()) {
    snappingHandler.setPageRef(page);
}

StrokeHandler::~StrokeHandler() = default;

auto StrokeHandler::onKeyPressEvent(const KeyEvent&) -> bool { return false; }
auto StrokeHandler::onKeyReleaseEvent(const KeyEvent&) -> bool { return false; }

auto StrokeHandler::onMotionNotifyEvent(const PositionInputData& pos, double zoom) -> bool {
    if (!stroke) {
        return false;
    }

    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.pressure)) {
        return true;
    }

    if (pos.pressure == 0 || (pos.pressure < 0.0 && pos.pressure != Point::NO_PRESSURE)) {
        /**
         * Some devices emit a move event with pressure 0 when lifting the stylus tip
         * Ignore those events (and negative non-NO_PRESSURE values)
         */
        return true;
    }

    const double safeZoom = (std::isfinite(zoom) && zoom > 0.0) ? zoom : 1.0;
    this->currentZoom = safeZoom;
    const double rawPageX = pos.x / safeZoom;
    const double rawPageY = pos.y / safeZoom;

    const double stepDx = rawPageX - this->lastRawPageX;
    const double stepDy = rawPageY - this->lastRawPageY;
    const double stepDist = std::hypot(stepDx, stepDy);
    if (stepDist >= 0.25) {
        this->lastDirX = stepDx / stepDist;
        this->lastDirY = stepDy / stepDist;
    }
    const double rawDt = (pos.timestamp > this->lastMotionTimestamp)
                                 ? static_cast<double>(pos.timestamp - this->lastMotionTimestamp) * 0.001
                                 : 0.008;
    const double dtSeconds = std::clamp(rawDt, 0.002, 0.1);
    this->lastExitSpeed = stepDist / dtSeconds;
    this->lastRawPageX = rawPageX;
    this->lastRawPageY = rawPageY;
    this->lastMotionTimestamp = pos.timestamp;

    Settings* settings = control->getSettings();
    double effectivePressure = pos.pressure;
    if (this->hasPressure && (effectivePressure == Point::NO_PRESSURE || effectivePressure <= 0.0)) {
        const double fallbackP =
                (this->oneEuroFilter.isInitialized() && this->oneEuroFilter.getLastRawPressure() > 0.0)
                        ? this->oneEuroFilter.getLastRawPressure()
                        : 0.5;
        effectivePressure = fallbackP;
    }
    if (this->hasPressure && stroke->getToolType() == StrokeTool::PEN && settings->isTiltSensitivityEnabled() &&
        pos.hasTilt) {
        this->lastTiltFactor =
                ProInkEngine::computeTiltWidthFactor(pos.tiltX, pos.tiltY, this->lastDirX, this->lastDirY, true);
        if (effectivePressure > 0.0) {
            effectivePressure *= this->lastTiltFactor;
        }
    } else {
        this->lastTiltFactor = 1.0;
    }

    const size_t countBeforePaint = stroke->getPointCount();
    if (this->useProInkSmoothing) {
        const Point filtered = this->oneEuroFilter.filter(rawPageX, rawPageY, effectivePressure, pos.timestamp);
        paintTo(filtered);
    } else {
        PositionInputData effectivePos = pos;
        effectivePos.pressure = effectivePressure;
        stabilizer->processEvent(effectivePos);
    }
    const bool addedPoint = stroke->getPointCount() > countBeforePaint;

    if (this->usePredictiveInk) {
        const size_t n = stroke->getPointCount();
        srb::view::StrokeToolView::PredictedTail msg{};
        if (addedPoint && stepDist >= 0.25 && rawDt <= 0.08 && n >= 2) {
            const auto& pts = stroke->getPointVector();
            const auto lookahead =
                    ProInkEngine::predictTail(pts[n - 2], pts[n - 1], dtSeconds, safeZoom, this->hasPressure);
            if (lookahead.count >= 1) {
                msg.pts[0] = pts[n - 1];
                const size_t copyCount = std::min(lookahead.count, size_t{3});
                for (size_t i = 0; i < copyCount; ++i) {
                    msg.pts[i + 1] = lookahead.pts[i];
                }
                msg.count = copyCount + 1;
            }
        }
        this->viewPool->dispatch(srb::view::StrokeToolView::PREDICTED_PATH_REQUEST, msg);
    }

    return true;
}

void StrokeHandler::paintTo(Point point) {
    if (this->hasPressure && point.z > 0.0) {
        point.z *= this->stroke->getWidth();
    }

    size_t pointCount = stroke->getPointCount();

    if (pointCount > 0) {
        Point endPoint = stroke->getPoint(pointCount - 1);
        double distance = point.lineLengthTo(endPoint);
        if (distance < PIXEL_MOTION_THRESHOLD) {  //(!validMotion(point, endPoint)) {
            if (pointCount == 1 && this->hasPressure && endPoint.z < point.z) {
                // Record the possible increase in pressure for the first point
                this->stroke->setLastPressure(point.z);
                this->viewPool->dispatch(srb::view::StrokeToolView::THICKEN_FIRST_POINT_REQUEST, point.z);
            }
            return;
        }
        if (this->hasPressure) {
            /**
             * Both device and tool are pressure sensitive
             */
            if (const double widthDelta = point.z - endPoint.z;
                -widthDelta > MAX_WIDTH_VARIATION || widthDelta > MAX_WIDTH_VARIATION) {
                /**
                 * If the width variation is to big, decompose into shorter segments.
                 * Those segments can not be shorter than PIXEL_MOTION_THRESHOLD
                 */
                double nbSteps = std::min(std::ceil(std::abs(widthDelta) / MAX_WIDTH_VARIATION),
                                          std::floor(distance / PIXEL_MOTION_THRESHOLD));
                double stepLength = 1.0 / nbSteps;
                Point increment((point.x - endPoint.x) * stepLength, (point.y - endPoint.y) * stepLength,
                                widthDelta * stepLength);
                endPoint.z += increment.z;

                for (int i = 1; i < static_cast<int>(nbSteps); i++) {  // The last step is done below
                    endPoint.x += increment.x;
                    endPoint.y += increment.y;
                    endPoint.z += increment.z;
                    drawSegmentTo(endPoint);
                }
            }
        }
    }
    drawSegmentTo(point);
}

void StrokeHandler::drawSegmentTo(const Point& point) {

    this->stroke->addPoint(this->hasPressure ? point : Point(point.x, point.y));
    this->viewPool->dispatch(srb::view::StrokeToolView::ADD_POINT_REQUEST, this->stroke->getPointVector().back());
    return;
}

void StrokeHandler::onSequenceCancelEvent() {
    if (this->stroke) {
        this->viewPool->dispatchAndClear(srb::view::StrokeToolView::CANCELLATION_REQUEST,
                                         Range(this->stroke->getBoundingBox()));
        stroke.reset();
    }
}

void StrokeHandler::finalizeStroke(double pressure) {
    if (!stroke) {
        return;
    }

    if (this->usePredictiveInk) {
        srb::view::StrokeToolView::PredictedTail emptyMsg{};
        this->viewPool->dispatch(srb::view::StrokeToolView::PREDICTED_PATH_REQUEST, emptyMsg);
    }

    if (this->useProInkSmoothing && this->oneEuroFilter.isInitialized() && stroke->getPointCount() >= 1) {
        const double flushPressure = (this->hasPressure && std::isfinite(pressure) && pressure > 0.0)
                                             ? pressure * this->lastTiltFactor
                                             : this->oneEuroFilter.getLastRawPressure();
        const Point rawEnd(this->oneEuroFilter.getLastRawX(), this->oneEuroFilter.getLastRawY(), flushPressure);
        const Point& lastPt = stroke->getPointVector().back();
        if (rawEnd.lineLengthTo(lastPt) >= PIXEL_MOTION_THRESHOLD) {
            paintTo(rawEnd);
        }
    }

    /**
     * The stabilizer may have added a gap between the end of the stroke and the input device
     * Fill this gap.
     */
    stabilizer->finalizeStroke();

    // Backward compatibility and also easier to handle for me;-)
    // I cannot draw a line with one point, to draw a visible line I need two points,
    // twice the same Point is also OK
    if (auto const& pv = stroke->getPointVector(); pv.size() == 1) {
        const Point pt = pv.front();  // Make a copy, otherwise stroke->addPoint(pt); in UB
        if (this->hasPressure) {
            // Pressure inference provides a pressure value to the last event. Most devices set this value to 0.
            const double validReleaseP = (std::isfinite(pressure) && pressure > 0.0) ? pressure : 0.0;
            const double newPressure = std::max(pt.z, validReleaseP * this->lastTiltFactor * this->stroke->getWidth());
            if (newPressure > 0.0) {
                this->stroke->setLastPressure(newPressure);
                this->viewPool->dispatch(srb::view::StrokeToolView::THICKEN_FIRST_POINT_REQUEST, newPressure);
            }
        }
        stroke->addPoint(pt);
    }

    stroke->freeUnusedPointItems();
}

void StrokeHandler::onButtonReleaseEvent(const PositionInputData& pos, double zoom) {
    if (!stroke) {
        return;
    }
    finalizeStroke(pos.pressure);

    Layer* layer = page->getSelectedLayer();

    UndoRedoHandler* undo = control->getUndoRedoHandler();
    undo->addUndoAction(std::make_unique<InsertUndoAction>(page, layer, stroke.get()));

    Settings* settings = control->getSettings();
    if (settings->getEmptyLastPageAppend() == EmptyLastPageAppendType::OnDrawOfLastPage) {
        auto* doc = control->getDocument();
        doc->lock_shared();
        auto pdfPageCount = doc->getPdfPageCount();
        auto lastPage = doc->getPageCount() - 1;
        doc->unlock_shared();
        if (pdfPageCount == 0) {
            auto currentPage = control->getCurrentPageNo();
            if (currentPage == lastPage) {
                control->insertNewPage(currentPage + 1, true);
            }
        }
    }

    ToolHandler* h = control->getToolHandler();
    if (h->getDrawingType() == DRAWING_TYPE_SHAPE_RECOGNIZER) {
        ShapeRecognizer reco;

        auto recognized = reco.recognizePatterns(stroke.get(), control->getSettings()->getStrokeRecognizerMinSize());

        if (recognized) {
            // strokeRecognizerDetected handles the repainting and the deletion of the views.
            strokeRecognizerDetected(std::move(recognized), layer);
            return;
        }
    }

    bool tapered = false;
    Range repaintRange;
    if (settings->isCalligraphyTaperEnabled() && stroke->getToolType() == StrokeTool::PEN) {
        const Range oldRange(stroke->getBoundingBox());
        ProInkEngine::TaperConfig taperCfg{};
        taperCfg.exitSpeedBoost = std::clamp(1.0 + (this->lastExitSpeed / 1200.0) * 0.4, 1.0, 1.4);
        if (ProInkEngine::applyCalligraphyTaper(*stroke, stroke->getWidth(), taperCfg)) {
            tapered = true;
            repaintRange = oldRange.unite(Range(stroke->getBoundingBox()));
        }
    }

    auto ptr = stroke.get();
    Document* doc = control->getDocument();
    doc->lock();
    layer->addElement(std::move(stroke));
    doc->unlock();

    if (tapered) {
        this->viewPool->dispatch(srb::view::StrokeToolView::STROKE_REPLACEMENT_REQUEST, *ptr);
        this->viewPool->dispatchAndClear(srb::view::StrokeToolView::FINALIZATION_REQUEST, repaintRange);
    } else {
        // Blitt the stroke to the page's buffer and delete all views.
        // Passing the empty Range() as no actual redrawing is necessary at this point
        this->viewPool->dispatchAndClear(srb::view::StrokeToolView::FINALIZATION_REQUEST, Range());
    }

    page->fireElementChanged(ptr);
}

void StrokeHandler::strokeRecognizerDetected(std::unique_ptr<Stroke> recognized, Layer* layer) {
    recognized->setWidth(stroke->hasPressure() ? stroke->getAvgPressure() : stroke->getWidth());

    // snapping
    if (control->getSettings()->getSnapRecognizedShapesEnabled()) {
        Rectangle<double> oldSnappedBounds = recognized->getSnappedBounds();
        Point topLeft = Point(oldSnappedBounds.x, oldSnappedBounds.y);
        Point topLeftSnapped = snappingHandler.snapToGrid(topLeft, false);

        recognized->move(topLeftSnapped.x - topLeft.x, topLeftSnapped.y - topLeft.y);
        Rectangle<double> snappedBounds = recognized->getSnappedBounds();
        Point belowRight = Point(snappedBounds.x + snappedBounds.width, snappedBounds.y + snappedBounds.height);
        Point belowRightSnapped = snappingHandler.snapToGrid(belowRight, false);

        double fx = (std::abs(snappedBounds.width) > std::numeric_limits<double>::epsilon()) ?
                            (belowRightSnapped.x - topLeftSnapped.x) / snappedBounds.width :
                            1;
        double fy = (std::abs(snappedBounds.height) > std::numeric_limits<double>::epsilon()) ?
                            (belowRightSnapped.y - topLeftSnapped.y) / snappedBounds.height :
                            1;
        recognized->scale(topLeftSnapped.x, topLeftSnapped.y, fx, fy, 0, false);
    }

    UndoRedoHandler* undo = control->getUndoRedoHandler();
    auto recognizedPtr = recognized.get();
    auto strokePtr = stroke.get();
    undo->addUndoAction(std::make_unique<RecognizerUndoAction>(page, layer, std::move(stroke), recognizedPtr));

    Document* doc = control->getDocument();
    doc->lock();
    layer->addElement(std::move(recognized));
    doc->unlock();

    Range range = Range(recognizedPtr->getBoundingBox()).unite(Range(strokePtr->getBoundingBox()));

    this->viewPool->dispatch(srb::view::StrokeToolView::STROKE_REPLACEMENT_REQUEST, *recognizedPtr);

    // Blitt the new stroke to the page's buffer, delete all the views and refresh the area (so the recognized stroke
    // gets displayed instead of the old one).
    this->viewPool->dispatchAndClear(srb::view::StrokeToolView::FINALIZATION_REQUEST, range);
    page->fireElementChanged(recognizedPtr);
}

void StrokeHandler::onButtonPressEvent(const PositionInputData& pos, double zoom) {
    srb_assert(!stroke);

    this->currentZoom = (std::isfinite(zoom) && zoom > 0.0) ? zoom : 1.0;
    const double safeX = std::isfinite(pos.x) ? pos.x : 0.0;
    const double safeY = std::isfinite(pos.y) ? pos.y : 0.0;
    this->buttonDownPoint.x = safeX / this->currentZoom;
    this->buttonDownPoint.y = safeY / this->currentZoom;

    stroke = createStroke(this->control);

    this->hasPressure =
            this->stroke->getToolType().isPressureSensitive() && std::isfinite(pos.pressure) && pos.pressure > 0.0;

    Settings* settings = control->getSettings();
    const ToolType activeTool = control->getToolHandler()->getToolType();
    const bool isPenOrHighlighter = (activeTool == TOOL_PEN || activeTool == TOOL_HIGHLIGHTER);
    const bool userStabilizerActive =
            settings->getStabilizerAveragingMethod() != StrokeStabilizer::AveragingMethod::NONE ||
            settings->getStabilizerPreprocessor() != StrokeStabilizer::Preprocessor::NONE;
    this->useProInkSmoothing = settings->isProInkSmoothingEnabled() && isPenOrHighlighter && !userStabilizerActive;
    this->usePredictiveInk =
            settings->isPredictiveInkEnabled() && (activeTool == TOOL_PEN) && (stroke->getFill() == -1);

    this->lastTiltFactor = 1.0;
    if (this->hasPressure && stroke->getToolType() == StrokeTool::PEN && settings->isTiltSensitivityEnabled() &&
        pos.hasTilt) {
        this->lastTiltFactor = ProInkEngine::computeTiltWidthFactor(pos.tiltX, pos.tiltY, 0.0, 0.0, true);
    }

    const double effectivePressure = this->hasPressure ? pos.pressure * this->lastTiltFactor : Point::NO_PRESSURE;
    const double width = this->hasPressure ? effectivePressure * stroke->getWidth() : Point::NO_PRESSURE;
    stroke->addPoint(Point(this->buttonDownPoint.x, this->buttonDownPoint.y, width));

    this->lastRawPageX = this->buttonDownPoint.x;
    this->lastRawPageY = this->buttonDownPoint.y;
    this->lastDirX = 0.0;
    this->lastDirY = 0.0;
    this->lastMotionTimestamp = pos.timestamp;
    this->lastExitSpeed = 0.0;
    this->oneEuroFilter.reset(this->buttonDownPoint.x, this->buttonDownPoint.y, effectivePressure, pos.timestamp);

    PositionInputData stabilizerPos = pos;
    if (this->hasPressure) {
        stabilizerPos.pressure = effectivePressure;
    }
    stabilizer->initialize(this, this->currentZoom, stabilizerPos);
}

void StrokeHandler::onButtonDoublePressEvent(const PositionInputData&, double) {
    // nothing to do
}

auto StrokeHandler::createView(srb::view::Repaintable* parent) const -> std::unique_ptr<srb::view::OverlayView> {
    srb_assert(this->stroke);
    const Stroke& s = *this->stroke;
    if (s.getFill() != -1) {
        if (s.getToolType() == StrokeTool::HIGHLIGHTER) {
            // Filled highlighter requires to wipe the mask entirely at every iteration
            // It has a dedicated view class.
            return std::make_unique<srb::view::StrokeToolFilledHighlighterView>(this, s, parent);
        } else {
            return std::make_unique<srb::view::StrokeToolFilledView>(this, s, parent);
        }
    } else {
        return std::make_unique<srb::view::StrokeToolView>(this, s, parent);
    }
}

auto StrokeHandler::getViewPool() const -> const std::shared_ptr<srb::util::DispatchPool<srb::view::StrokeToolView>>& {
    return viewPool;
}

/*
 * Sersif Board
 *
 * View active stroke tool - abstract base class
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include <cairo.h>

#include "control/tools/ProInkEngine.h"
#include "util/DispatchPool.h"
#include "util/Range.h"
#include "view/Mask.h"

#include "BaseStrokeToolView.h"

class StrokeHandler;
class Point;
class Stroke;
class OverlayBase;

namespace srb::view {
class Repaintable;

class StrokeToolView: public BaseStrokeToolView, public srb::util::Listener<StrokeToolView> {
public:
    StrokeToolView(const StrokeHandler* strokeHandler, const Stroke& stroke, Repaintable* parent);
    virtual ~StrokeToolView() noexcept;

    bool isViewOf(const OverlayBase* overlay) const override;

    void draw(cairo_t* cr) const override;

    /**
     * Listener interface
     */
    static constexpr struct AddPointRequest {
    } ADD_POINT_REQUEST = {};
    virtual void on(AddPointRequest, const Point& p);

    using PredictedTail = ProInkEngine::PredictedTail;

    static constexpr struct PredictedPathRequest {
    } PREDICTED_PATH_REQUEST = {};
    virtual void on(PredictedPathRequest, const PredictedTail& tail);

    static constexpr struct ThickenFirstPointRequest {
    } THICKEN_FIRST_POINT_REQUEST = {};
    void on(ThickenFirstPointRequest, double newPressure);

    static constexpr struct StrokeReplacementRequest {
    } STROKE_REPLACEMENT_REQUEST = {};
    virtual void on(StrokeReplacementRequest, const Stroke& newStroke);

    static constexpr struct CancellationRequest {
    } CANCELLATION_REQUEST = {};
    void deleteOn(CancellationRequest, const Range& rg);

    /**
     * @brief Called before the corresponding StrokeHandler's destruction
     */
    static constexpr struct FinalizationRequest {
    } FINALIZATION_REQUEST = {};
    void deleteOn(FinalizationRequest, const Range& rg);

protected:
    /**
     * @brief Compute the bounding box of the given segment, taking stroke width into account.
     */
    auto getRepaintRange(const Point& lastPoint, const Point& addedPoint) const -> Range;

    void drawDot(cairo_t* cr, const Point& p) const;

    /**
     * @brief (Thread-safe) Flush the communication buffer and returns its content.
     */
    std::vector<Point> flushBuffer() const;

    /**
     * @brief Flush the communication buffer into a reusable scratch vector without per-frame heap allocations.
     */
    void flushBufferTo(std::vector<Point>& out) const;

    void expandDrawnRange(const std::vector<Point>& pts) const;

    // Nothing in the base class
    virtual void drawFilling(cairo_t*, const std::vector<Point>&) const {}

protected:
    const StrokeHandler* strokeHandler;

protected:
    bool singleDot = true;

    /**
     * @brief offset for drawing dashes (if any)
     *      In effect, this stores the length of the path already drawn to the mask.
     */
    mutable double dashOffset = 0;

    /**
     * @brief Controller/View communication buffer
     *      Those are in the same thread. Add mutex protection if this changes
     */
    mutable std::vector<Point> pointBuffer;  // Todo: implement a lock-free fifo?
    mutable std::vector<Point> drawScratch;
    mutable Range drawnRange;

    mutable std::array<Point, 4> predictedTail{};
    mutable size_t predictedCount = 0;
    mutable Range predictedDirtyRange;
    mutable Range pendingSegmentRange;
    mutable std::vector<Point> predictedScratch;

    /**
     * @brief Drawing mask.
     *
     * The stroke is drawn to the mask and the mask is then blitted wherever needed.
     * Upon calls to draw(), the buffer is flushed and the corresponding part of stroke is added to the mask.
     */
    mutable Mask mask;
};
};  // namespace srb::view

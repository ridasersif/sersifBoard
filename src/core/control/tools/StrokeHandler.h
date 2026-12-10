/*
 * Sersif Board
 *
 * Handles input of strokes
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstdint>  // for uint32_t
#include <memory>   // for unique_ptr

#include <gdk/gdk.h>  // for GdkEventKey

#include "control/tools/ProInkEngine.h"  // for OneEuroFilter
#include "model/PageRef.h"               // for PageRef
#include "model/Point.h"                 // for Point

#include "InputHandler.h"            // for InputHandler
#include "SnapToGridInputHandler.h"  // for SnapToGridInputHandler

class Control;
class Layer;
class PositionInputData;
class Stroke;

namespace srb::util {
template <class T>
class DispatchPool;
};

namespace srb::view {
class OverlayView;
class Repaintable;
class StrokeToolView;
};  // namespace srb::view

namespace StrokeStabilizer {
class Base;
class Active;
}  // namespace StrokeStabilizer

/**
 * @brief The stroke handler draws a stroke on a SrbPageView
 *
 * The stroke is drawn using a cairo_surface_t* as a mask:
 * As the pointer moves on the canvas single segments are
 * drawn opaquely on the initially transparent masking
 * surface. The surface is used to mask the stroke
 * when drawing it to the SrbPageView
 */
class StrokeHandler: public InputHandler {
public:
    StrokeHandler(Control* control, const PageRef& page);
    ~StrokeHandler() override;

    void onSequenceCancelEvent() override;
    bool onMotionNotifyEvent(const PositionInputData& pos, double zoom) override;
    void onButtonReleaseEvent(const PositionInputData& pos, double zoom) override;
    void onButtonPressEvent(const PositionInputData& pos, double zoom) override;
    void onButtonDoublePressEvent(const PositionInputData& pos, double zoom) override;
    bool onKeyPressEvent(const KeyEvent& event) override;
    bool onKeyReleaseEvent(const KeyEvent& event) override;

    /**
     * @brief Add a straight line to the stroke (if the movement is valid).
     * The line may be subdivided into smaller segments if the pressure variation is too big.
     * @param point The endpoint of the added line
     */
    void paintTo(Point point);

    auto createView(srb::view::Repaintable* parent) const -> std::unique_ptr<srb::view::OverlayView> override;

    const std::shared_ptr<srb::util::DispatchPool<srb::view::StrokeToolView>>& getViewPool() const;

protected:
    /**
     * @brief Unconditionally add a segment to the stroke.
     * Warning: it does not set the width properly nor test if the motion is valid. Use paintTo instead.
     * @param point The endpoint of the added segment
     */
    void drawSegmentTo(const Point& point);

    void strokeRecognizerDetected(std::unique_ptr<Stroke> recognized, Layer* layer);

    /// Finalizes the stroke using the provided pressure as last point
    void finalizeStroke(double pressure);

protected:
    Point buttonDownPoint;  // used for tapSelect and filtering - never snapped to grid.
    SnapToGridInputHandler snappingHandler;

    bool hasPressure;

private:
    /**
     * @brief Pointer to the Stabilizer instance
     */
    std::unique_ptr<StrokeStabilizer::Base> stabilizer;

    std::shared_ptr<srb::util::DispatchPool<srb::view::StrokeToolView>> viewPool;

    ProInkEngine::OneEuroFilter oneEuroFilter;
    bool useProInkSmoothing = false;
    bool usePredictiveInk = false;
    double currentZoom = 1.0;
    double lastRawPageX = 0.0;
    double lastRawPageY = 0.0;
    double lastDirX = 0.0;
    double lastDirY = 0.0;
    uint32_t lastMotionTimestamp = 0;
    double lastTiltFactor = 1.0;
    double lastExitSpeed = 0.0;

    friend class StrokeStabilizer::Active;

    static constexpr double MAX_WIDTH_VARIATION = 0.3;
};

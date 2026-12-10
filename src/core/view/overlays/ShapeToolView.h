/*
 * Sersif Board
 *
 * View active shape tools (rectangle, ellipse and so on)
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <cairo.h>  // for cairo_t

#include "util/DispatchPool.h"  // for Listener

#include "BaseShapeOrSplineToolView.h"

class BaseShapeHandler;
class OverlayBase;
class Range;

namespace srb::view {
class Repaintable;

class ShapeToolView final: public BaseShapeOrSplineToolView, public srb::util::Listener<ShapeToolView> {

public:
    ShapeToolView(const BaseShapeHandler* handler, Repaintable* parent);
    ~ShapeToolView() noexcept override;

    /**
     * @brief Draws the overlay to the given context
     */
    void draw(cairo_t* cr) const override;

    bool isViewOf(const OverlayBase* overlay) const override;

    /**
     * Listener interface
     */
    static constexpr struct FlagDirtyRegionRequest {
    } FLAG_DIRTY_REGION = {};
    void on(FlagDirtyRegionRequest, const Range& rg);


    static constexpr struct FinalizationRequest {
    } FINALIZATION_REQUEST = {};
    /**
     * @brief Called before the corresponding BaseShapeHandler's destruction
     * @param rg The bounding box of the entire stroke
     */
    void deleteOn(FinalizationRequest, const Range& rg);

private:
    const BaseShapeHandler* toolHandler;
};
};  // namespace srb::view

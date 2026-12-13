/*
 * Sersif Board
 *
 * View active stroke tool -- for filled highlighter only
 *      In this case, the mask needs to be wiped at every iteration, and repainted to avoid rendering artefacts
 *
 * Copyright (C) 2026 Rida Sersif
 */
#pragma once

#include "StrokeToolFilledView.h"

namespace srb::view {
class StrokeToolFilledHighlighterView: public StrokeToolFilledView {
public:
    StrokeToolFilledHighlighterView(const StrokeHandler* strokeHandler, const Stroke& stroke, Repaintable* parent);
    virtual ~StrokeToolFilledHighlighterView() noexcept;

    void draw(cairo_t* cr) const override;
};
};  // namespace srb::view

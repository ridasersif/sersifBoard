/*
 * Sersif Board
 *
 * View active stroke tool -- for filled highlighter only
 *      In this case, the mask needs to be wiped at every iteration, and repainted to avoid artefacts like in
 *          https://github.com/xournalpp/xournalpp/issues/3709
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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

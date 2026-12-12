/*
 * Sersif Board
 *
 * Displays a text Element
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string
#include <vector>  // for vector

#include <pango/pangocairo.h>  // for PangoLayout, cairo_t

#include "util/raii/GObjectSPtr.h"

#include "View.h"  // for ElementView

class Text;

class srb::view::TextView: public srb::view::ElementView {
public:
    TextView(const Text* t);
    virtual ~TextView();

    /**
     * Draws a Text model to a cairo surface
     */
    void draw(const Context& ctx) const override;

    /**
     * Initialize a Pango layout
     */
    static srb::util::GObjectSPtr<PangoLayout> initPango(cairo_t* cr, const Text* t);

private:
    const Text* text;
};

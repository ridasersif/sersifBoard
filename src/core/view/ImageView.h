/*
 * Sersif Board
 *
 * Displays a Image Element
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include "View.h"

class Image;

class srb::view::ImageView: public srb::view::ElementView {
public:
    ImageView(const Image* image);
    virtual ~ImageView();

    /**
     * Draws an Image element
     */
    void draw(const Context& ctx) const override;

private:
    const Image* image;
};

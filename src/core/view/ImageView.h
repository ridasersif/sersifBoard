/*
 * Sersif Board
 *
 * Displays a Image Element
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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

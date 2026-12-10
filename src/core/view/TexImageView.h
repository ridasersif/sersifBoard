/*
 * Sersif Board
 *
 * Displays a TexImage Element
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "View.h"

class TexImage;

class srb::view::TexImageView: public srb::view::ElementView {
public:
    TexImageView(const TexImage* texImage);
    virtual ~TexImageView();

    /**
     * Draws a TexImage model
     */
    void draw(const Context& ctx) const override;

private:
    const TexImage* texImage;
};

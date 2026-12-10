/*
 * Sersif Board
 *
 * Handles input to draw an coordinate system
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <vector>  // for vector

#include "model/PageRef.h"  // for PageRef

#include "BaseShapeHandler.h"  // for BaseShapeHandler

class BoardView;

class CoordinateSystemHandler: public BaseShapeHandler {
public:
    CoordinateSystemHandler(Control* control, const PageRef& page, bool flipShift = false, bool flipControl = false);
    ~CoordinateSystemHandler() override;

private:
    auto createShape(bool isAltDown, bool isShiftDown, bool isControlDown)
            -> std::pair<std::vector<Point>, Range> override;
};

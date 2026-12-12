/*
 * Sersif Board
 *
 * Handles input to draw an arrow
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>  // for vector

#include "model/PageRef.h"  // for PageRef

#include "BaseShapeHandler.h"  // for BaseShapeHandler

class Point;
class Control;

class ArrowHandler: public BaseShapeHandler {
public:
    ArrowHandler(Control* control, const PageRef& page, bool doubleEnded);
    ~ArrowHandler() override;

private:
    auto createShape(bool isAltDown, bool isShiftDown, bool isControlDown)
            -> std::pair<std::vector<Point>, Range> override;
    bool doubleEnded = false;
};

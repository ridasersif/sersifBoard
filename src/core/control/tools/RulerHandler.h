/*
 * Sersif Board
 *
 * Handles input of the ruler
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>

#include "model/PageRef.h"  // for PageRef

#include "BaseShapeHandler.h"  // for BaseShapeHandler

class Point;
class Control;

class RulerHandler: public BaseShapeHandler {
public:
    RulerHandler(Control* control, const PageRef& page);
    ~RulerHandler() override;

private:
    auto createShape(bool isAltDown, bool isShiftDown, bool isControlDown)
            -> std::pair<std::vector<Point>, Range> override;
};

/*
 * Sersif Board
 *
 * Input handler for the compass.
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "GeometryToolInputHandler.h"

class Stroke;
class GeometryToolController;
struct InputEvent;

/**
 * @brief Input handler for the compass
 *
 * Only the pointer handling (mouse / stylus) is defined in this class.
 * The rest comes from the GeometryToolHandler
 * */
class CompassInputHandler: public GeometryToolInputHandler {

public:
    explicit CompassInputHandler(BoardView* boardView, GeometryToolController* controller);
    ~CompassInputHandler() noexcept override;

private:
    /**
     * @brief handles input from mouse and stylus for the compass
     */
    bool handlePointer(InputEvent const& event) override;

    double lastProj = NAN;

    double getMinHeight() const override;
    double getMaxHeight() const override;
};

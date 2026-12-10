/*
 * Sersif Board
 *
 * Zoom change listener
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class ZoomListener {
public:
    virtual void zoomChanged() = 0;
    virtual void zoomRangeValuesChanged();

    virtual ~ZoomListener();
};

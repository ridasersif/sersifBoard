/*
 * Sersif Board
 *
 * Zoom change listener
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

class ZoomListener {
public:
    virtual void zoomChanged() = 0;
    virtual void zoomRangeValuesChanged();

    virtual ~ZoomListener();
};

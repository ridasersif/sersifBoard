/*
 * Sersif Board
 *
 * Layer Controller listener
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class LayerController;

class LayerCtrlListener {
public:
    LayerCtrlListener();
    virtual ~LayerCtrlListener();

public:
    void registerListener(LayerController* handler);
    void unregisterListener();

    virtual void rebuildLayerMenu() = 0;
    virtual void layerVisibilityChanged() = 0;
    virtual void updateSelectedLayer() = 0;

private:
    LayerController* handler;
};

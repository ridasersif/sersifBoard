/*
 * Sersif Board
 *
 * Undo action for merging layer down
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <string>   // for string

#include "model/Layer.h"    // for Layer, Layer::Index
#include "model/PageRef.h"  // for PageRef

#include "UndoAction.h"  // for UndoAction

class LayerController;
class Control;

class MergeLayerDownUndoAction: public UndoAction {
public:
    MergeLayerDownUndoAction(LayerController* layerController, const PageRef& page, Layer* upperLayer,
                             Layer::Index upperLayerPos, Layer* lowerLayer, size_t selectedPage);

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;

    std::string getText() override;

private:
    LayerController* layerController;

    Layer* upperLayer;
    std::vector<const Element*> upperLayerElements;
    Layer::Index upperLayerPos;
    Layer::Index upperLayerID;

    Layer* lowerLayer;
    Layer::Index lowerLayerID;

    size_t selectedPage;
};

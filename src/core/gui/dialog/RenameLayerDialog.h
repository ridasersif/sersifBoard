/*
 * Sersif Board
 *
 * The rename layer dialog
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gtk/gtk.h>

#include "util/raii/GtkWindowUPtr.h"

class GladeSearchpath;
class Layer;
class LayerController;
class UndoRedoHandler;

class RenameLayerDialog {
public:
    RenameLayerDialog(GladeSearchpath* gladeSearchPath, UndoRedoHandler* undo, LayerController* lc, Layer* l);

    inline GtkWindow* getWindow() const { return window.get(); }

private:
    LayerController* lc;
    UndoRedoHandler* undo;
    Layer* l;

    srb::util::GtkWindowUPtr window;
    GtkEntry* layerNameEntry;
};

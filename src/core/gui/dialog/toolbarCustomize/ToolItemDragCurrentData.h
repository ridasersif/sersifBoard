/*
 * Sersif Board
 *
 * Toolbar drag & drop helper class
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>

#include <gtk/gtk.h>  // for GtkWidget

#include "gui/ToolitemDragDrop.h"  // for ToolItemDragDropData (ptr only)

class AbstractToolItem;
struct NamedColor;

class ToolItemDragCurrentData {
private:
    ToolItemDragCurrentData();
    virtual ~ToolItemDragCurrentData();

public:
    static void clearData();
    static void setData(ToolItemDragDropData* d);
    static void setData(ToolItemType type, int id, AbstractToolItem* item);
    static void setData(GtkWidget* widget);
    static void setDataColor(int id, size_t paletteColorIndex);
    static const ToolItemDragDropData* getData();

private:
    static std::unique_ptr<ToolItemDragDropData> data;
};

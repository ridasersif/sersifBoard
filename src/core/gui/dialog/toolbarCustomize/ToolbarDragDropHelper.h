/*
 * Sersif Board
 *
 * Toolbar drag and drop helpers
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gdk/gdk.h>  // for GdkAtom, GdkDragContext, _GdkAtom
#include <gtk/gtk.h>  // for GtkWidget, GtkTargetEntry

namespace ToolbarDragDropHelper {
void dragDestAddToolbar(GtkWidget* target);
void dragSourceAddToolbar(GtkWidget* widget);

auto gdk_context_set_icon_from_image(GdkDragContext* ctx, GtkWidget* image) -> bool;

extern const GdkAtom atomToolItem;
extern const GtkTargetEntry dropTargetEntry;
};  // namespace ToolbarDragDropHelper

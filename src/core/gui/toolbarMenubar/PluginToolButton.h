/*
 * Sersif Board
 *
 * Part of the customizable toolbars
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string, allocator

#include <gtk/gtk.h>  // for GtkWidget, GtkToolItem

#include "AbstractToolItem.h"  // for AbstractToolItem

struct ToolbarButtonEntry;

class PluginToolButton: public AbstractToolItem {
public:
    PluginToolButton(ToolbarButtonEntry* t);

    ~PluginToolButton() override;
    std::string getToolDisplayName() const override;

protected:
    srb::util::WidgetSPtr createItem(bool horizontal) override;
    GtkWidget* getNewToolIcon() const override;

private:
    ToolbarButtonEntry* t;
};

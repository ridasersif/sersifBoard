/*
 * Sersif Board
 *
 * A spacer
 *
 * Copyright (C) 2026 Rida Sersif
 */
#pragma once

#include <gtk/gtk.h>  // for GtkWidget

#include "AbstractToolItem.h"  // for AbstractToolItem

class SpacerItem: public AbstractToolItem {
public:
    SpacerItem(const char* id);
    ~SpacerItem() override = default;

public:
    std::string getToolDisplayName() const override;

protected:
    srb::util::WidgetSPtr createItem(bool horizontal) override;

    GtkWidget* getNewToolIcon() const override;
};

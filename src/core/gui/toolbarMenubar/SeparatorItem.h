/*
 * Sersif Board
 *
 * A separator
 *
 * Copyright (C) 2026 Rida Sersif
 */
#pragma once

#include <gtk/gtk.h>  // for GtkWidget

#include "AbstractToolItem.h"  // for AbstractToolItem

class SeparatorItem: public AbstractToolItem {
public:
    SeparatorItem(const char* id);
    ~SeparatorItem() override = default;

public:
    std::string getToolDisplayName() const override;

protected:
    srb::util::WidgetSPtr createItem(bool horizontal) override;

    GtkWidget* getNewToolIcon() const override;
};

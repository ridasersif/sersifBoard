/*
 * Sersif Board
 *
 * A spacer
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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

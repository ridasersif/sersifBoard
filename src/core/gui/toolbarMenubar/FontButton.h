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

#include <string>  // for string

#include <gtk/gtk.h>  // for GtkWidget

#include "control/actions/ActionRef.h"

#include "AbstractToolItem.h"

class ActionDatabase;

class FontButton: public AbstractToolItem {
public:
    FontButton(std::string id, ActionDatabase& db);
    ~FontButton() override = default;

public:
    GtkWidget* getNewToolIcon() const override;
    std::string getToolDisplayName() const override;

    srb::util::WidgetSPtr createItem(bool horizontal) override;

private:
    ActionRef gAction;  ///< Points to the GAction corresponding to Action::FONT
};

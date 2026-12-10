/*
 * Sersif Board
 *
 * Submenu for toolbar selection
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "util/raii/GObjectSPtr.h"

#include "AbstractSubmenu.h"

class Settings;
class ToolMenuHandler;
class ToolbarData;
class MainWindow;

class ToolbarSelectionSubmenu final: public Submenu {
public:
    ToolbarSelectionSubmenu(MainWindow* win, Settings* settings, ToolMenuHandler* toolbar);
    ~ToolbarSelectionSubmenu();

public:
    void update(ToolMenuHandler* toolbarHandler, const ToolbarData* selectedToolbar);

    void setDisabled(bool disabled) override;
    void addToMenubar(Menubar& menubar) override;

private:
    srb::util::GObjectSPtr<GMenu> stockConfigurationsSection;
    srb::util::GObjectSPtr<GMenu> customConfigurationsSection;
    srb::util::GObjectSPtr<GSimpleAction> gAction;
};

/*
 * Sersif Board
 *
 * Handles page selection menu
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gio/gio.h>  // for GMenu, GSimpleAction

#include "gui/menus/PageTypeSelectionMenuBase.h"
#include "util/raii/GObjectSPtr.h"

#include "AbstractSubmenu.h"

class PageTypeHandler;
class Settings;
class PageBackgroundChangeController;

class PageTypeSubmenu final: public Submenu, public PageTypeSelectionMenuBase {
public:
    PageTypeSubmenu(PageTypeHandler* typesHandler, PageBackgroundChangeController* controller, const Settings* settings,
                    GtkApplicationWindow* win);
    ~PageTypeSubmenu() = default;

    void setDisabled(bool disabled) override;
    void addToMenubar(Menubar& menubar) override;

private:
    void entrySelected(const PageTypeInfo*) override;

    PageBackgroundChangeController* controller;

    srb::util::GObjectSPtr<GMenu> generatedPageTypesSection;
    srb::util::GObjectSPtr<GMenu> specialPageTypesSection;
    srb::util::GObjectSPtr<GMenu> applyToAllPagesSection;
    srb::util::GObjectSPtr<GSimpleAction> applyToAllPagesAction;
};

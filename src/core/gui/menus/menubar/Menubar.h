/*
 * Sersif Board
 *
 * The Main menu bar
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <gio/gio.h>  // for GMenu, GMenuItem...

#include "util/raii/GObjectSPtr.h"

class GladeSearchpath;
class MainWindow;

class RecentDocumentsSubmenu;
class ToolbarSelectionSubmenu;
class PageTypeSubmenu;

class Menubar {
public:
    Menubar();
    ~Menubar() noexcept;

    void populate(const GladeSearchpath* gladeSearchPath, MainWindow* win);

public:
    inline GMenuModel* getModel() const { return menu; }
    inline ToolbarSelectionSubmenu& getToolbarSelectionSubmenu() const { return *toolbarSelectionSubmenu; }
    inline PageTypeSubmenu& getPageTypeSubmenu() const { return *pageTypeSubmenu; }

    void setDisabled(bool disabled);

    void setUndoDescription(const std::string& description);
    void setRedoDescription(const std::string& description);

    template <typename gobj, typename Fun>
    gobj* get(const std::string_view& name, Fun&& converter) const {
        gobj* w = converter(gtk_builder_get_object(const_cast<GtkBuilder*>(builder.get()), name.data()));
        if (w == nullptr) {
            g_warning("Menubar::get: Could not find menu object: \"%s\"", name.data());
        }
        return w;
    }

private:
    srb::util::GObjectSPtr<GtkBuilder> builder;
    GMenuModel* menu;  // owned by `builder`

    // Dynamically created submenus -- also add to forEachSubmenu() below
    std::unique_ptr<RecentDocumentsSubmenu> recentDocumentsSubmenu;
    std::unique_ptr<ToolbarSelectionSubmenu> toolbarSelectionSubmenu;
    std::unique_ptr<PageTypeSubmenu> pageTypeSubmenu;

    template <class Fun>
    void forEachSubmenu(Fun&& fun) {
        fun(*recentDocumentsSubmenu);
        fun(*toolbarSelectionSubmenu);
        fun(*pageTypeSubmenu);
    }

    GMenu* undoRedoSection;  // owned by `builder`
};

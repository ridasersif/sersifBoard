/*
 * Sersif Board
 *
 * The recent opened files
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gio/gio.h>  // for GMenu
#include <glib.h>     // for gulong
#include <gtk/gtk.h>

#include "control/RecentManager.h"
#include "util/raii/GObjectSPtr.h"

#include "AbstractSubmenu.h"

class Control;
class Menubar;

/**
 * @brief Handles the GtkMenu displaying the recent files
 */
class RecentDocumentsSubmenu final: public Submenu {
public:
    RecentDocumentsSubmenu(Control* control, GtkApplicationWindow* win);
    ~RecentDocumentsSubmenu();

    /**
     * Updates the menu of recent files
     */
    void updateMenu();

    void setDisabled(bool disabled) override;
    void addToMenubar(Menubar& menubar) override;

private:
    static void openFileCallback(GSimpleAction* ga, GVariant* parameter, RecentDocumentsSubmenu* self);
    static void removeFileCallback(GSimpleAction* ga, GVariant* parameter, RecentDocumentsSubmenu* self);

    gulong recentHandlerId{};

    TinyVector<fs::path, RecentManager::MAX_RECENT> xoppFiles;
    TinyVector<fs::path, RecentManager::MAX_RECENT> pdfFiles;
    Control* control;

    /**
     * Keep one menu for each section!
     * Using a single menu with two sections does not work: when adding this to the suitable submenu in the main
     * menubar, it would give
     * <submenu>
     *  <section>
     *   <section>
     *    ...
     *   </section>
     *   <section>
     *    ...
     *   </section>
     *  </section>
     * </submenu>
     * and the section separator does not appear in this case...
     */
    srb::util::GObjectSPtr<GMenu> recentFilesSubmenu;
    srb::util::GObjectSPtr<GMenu> menuXoppFiles;
    srb::util::GObjectSPtr<GMenu> menuPdfFiles;
    srb::util::GObjectSPtr<GSimpleAction> openFileAction;
    srb::util::GObjectSPtr<GSimpleAction> clearListAction;
    srb::util::GObjectSPtr<GSimpleAction> removeFileAction;
};

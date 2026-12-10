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

#include <memory>
#include <vector>  // for vector

#include <gtk/gtk.h>  // for GtkWidget

#include "gui/menus/PageTypeSelectionMenuBase.h"
#include "util/raii/GObjectSPtr.h"

namespace srb::popup {
class PageTemplateDialog;
}
class PageTypeHandler;
class PageTypeInfo;
class Settings;

class PageTypeSelectionPopoverGridOnly final: public PageTypeSelectionMenuBase {
public:
    PageTypeSelectionPopoverGridOnly(PageTypeHandler* typesHandler, const Settings* settings,
                                     srb::popup::PageTemplateDialog* parent);
    ~PageTypeSelectionPopoverGridOnly() = default;

public:
    inline GtkWidget* getPopover() { return popover.get(); }

private:
    srb::util::WidgetSPtr createPopover();
    void entrySelected(const PageTypeInfo* info) override;

private:
    srb::popup::PageTemplateDialog* parent;
    srb::util::WidgetSPtr popover;
};

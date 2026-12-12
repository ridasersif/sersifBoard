/*
 * Sersif Board
 *
 * Dynamic toolbar button contributed by an enabled extension (`contributes.toolbarTools`).
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <string>

#include <gtk/gtk.h>

#include "AbstractToolItem.h"
#include "extensions/SersifExtensionService.h"

class ExtensionToolButton: public AbstractToolItem {
public:
    ExtensionToolButton(srb::ext::RegisteredToolbarTool tool, srb::ext::SersifExtensionService* svc,
                        std::string locale = "en");
    ~ExtensionToolButton() override;

    std::string getToolDisplayName() const override;
    [[nodiscard]] const srb::ext::RegisteredToolbarTool& getTool() const noexcept { return tool; }

protected:
    srb::util::WidgetSPtr createItem(bool horizontal) override;
    GtkWidget* getNewToolIcon() const override;

private:
    srb::ext::RegisteredToolbarTool tool;
    srb::ext::SersifExtensionService* svc = nullptr;
    std::string locale;
};

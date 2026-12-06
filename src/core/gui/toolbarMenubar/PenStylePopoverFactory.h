/*
 * Sersif Board
 *
 * Pen style, smoothing & tablet comfort studio popover
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gtk/gtk.h>

#include "gui/PopoverFactory.h"
#include "gui/toolbarMenubar/StylePopoverFactory.h"

class Settings;

class PenStylePopoverFactory final: public PopoverFactory {
public:
    PenStylePopoverFactory(Settings* settings, std::vector<StylePopoverFactory::Entry> lineStyleEntries);
    ~PenStylePopoverFactory() override = default;

    GtkWidget* createPopover() const override;

private:
    Settings* settings;
    std::vector<StylePopoverFactory::Entry> lineStyleEntries;
};

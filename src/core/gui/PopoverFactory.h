/*
 * Sersif Board
 *
 * Abstract class for creating popovers
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gtk/gtk.h>  // for GtkWidget

class PopoverFactory {
public:
    PopoverFactory() = default;
    virtual ~PopoverFactory() = default;

    /// Creates a GtkPopover. The returned ref is floating
    virtual GtkWidget* createPopover() const = 0;

    /// If true, clicking the arrow button opens a custom centered modal via showModal() instead of a GtkPopover
    virtual bool opensModal() const { return false; }
    virtual void showModal(GtkWidget* /*anchor*/) const {}
};

/*
 * Sersif Board
 *
 * Handle the Page Spin Widget
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <list>     // for list

#include <glib.h>     // for guint, gulong
#include <gtk/gtk.h>  // for GtkWidget, GtkSpinButton

#include "util/raii/GObjectSPtr.h"  // for WidgetSPtr
#include "util/raii/GSourceURef.h"

class SpinPageListener;

class SpinPageAdapter final {
public:
    SpinPageAdapter() = default;
    ~SpinPageAdapter() = default;

public:
    /**
     * Assumes ownership of widget
     */
    void setWidget(GtkWidget* widget);

    size_t getPage() const;
    void setPage(size_t page);
    void setMinMaxPage(size_t min, size_t max);

    void addListener(SpinPageListener* listener);
    void removeListener(SpinPageListener* listener);

private:
    static bool pageNrSpinChangedTimerCallback(SpinPageAdapter* adapter);
    static void pageNrSpinChangedCallback(GtkSpinButton* spinbutton, SpinPageAdapter* adapter);

    void firePageChanged();

private:
    srb::util::WidgetSPtr widget;
    gulong pageNrSpinChangedHandlerId = 0;
    size_t page = 0;

    srb::util::GSourceURef timeout;
    SpinPageListener* listener;

    size_t min = 0;
    size_t max = 0;
};

class SpinPageListener {
public:
    virtual void pageChanged(size_t page) = 0;
    virtual ~SpinPageListener();
};

/*
 * Sersif Board
 *
 * Goto-Page dialog
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>

#include <gtk/gtk.h>

#include "util/raii/GtkWindowUPtr.h"

class GladeSearchpath;

namespace srb::popup {
class GotoDialog {
public:
    GotoDialog(GladeSearchpath* gladeSearchPath, size_t initialPage, size_t maxPage,
               std::function<void(size_t)> callback);
    ~GotoDialog();

public:
    inline GtkWindow* getWindow() const { return window.get(); }

private:
    srb::util::GtkWindowUPtr window;
    GtkSpinButton* spinButton = nullptr;

    std::function<void(size_t)> callback;
};
};  // namespace srb::popup

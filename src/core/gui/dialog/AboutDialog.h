/*
 * Sersif Board
 *
 * The about dialog
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "util/raii/GtkWindowUPtr.h"

class GladeSearchpath;

namespace srb::popup {
class AboutDialog {
public:
    AboutDialog(GladeSearchpath* gladeSearchPath);
    ~AboutDialog();

    inline GtkWindow* getWindow() const { return window.get(); }

private:
    srb::util::GtkWindowUPtr window;
};
};  // namespace srb::popup

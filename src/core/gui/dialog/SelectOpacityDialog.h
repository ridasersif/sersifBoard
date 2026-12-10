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

#include <functional>

#include "control/ToolEnums.h"
#include "util/raii/GtkWindowUPtr.h"

class GladeSearchpath;

namespace srb::popup {
class SelectOpacityDialog {
public:
    SelectOpacityDialog(GladeSearchpath* gladeSearchPath, int alpha, OpacityFeature type,
                        std::function<void(int, OpacityFeature)> callback);
    ~SelectOpacityDialog();

    inline GtkWindow* getWindow() const { return window.get(); }

private:
    void setPreviewImage(int alpha);

private:
    srb::util::GtkWindowUPtr window;
    GtkImage* previewImage;
    GtkRange* alphaRange;

    OpacityFeature opacityFeature;
    std::function<void(int, OpacityFeature)> callback;
};
};  // namespace srb::popup

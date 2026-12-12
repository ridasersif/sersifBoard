/*
 * Sersif Board
 *
 * Dialog listing known devices
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>  // for vector

#include "util/raii/GtkWindowUPtr.h"

class Settings;
class GladeSearchpath;
class DeviceClassConfigGui;

class DeviceListDialog {
public:
    DeviceListDialog(GladeSearchpath* gladeSearchPath, Settings* settings);

public:
    inline GtkWindow* getWindow() const { return window.get(); }

private:
    void saveSettings();

private:
    Settings* settings;
    std::vector<DeviceClassConfigGui> deviceClassConfigs;

    srb::util::GtkWindowUPtr window;
};

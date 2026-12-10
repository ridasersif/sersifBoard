/*
 * Sersif Board
 *
 * Unified Sersif Board Settings Modal
 *
 * @author Sersif Board Contributors
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <string>

#include <gtk/gtk.h>

class Control;

class SersifSettingsModal {
public:
    static void show(GtkWindow* parent, Control* control, std::function<void(const std::string&)> onApplyTheme,
                     std::function<void()> onOpenSystemPrefs = nullptr, std::function<void()> onOpenAbout = nullptr,
                     std::function<void()> onRefreshLayout = nullptr,
                     std::function<void(const std::string&)> onApplyIconPack = nullptr,
                     std::function<void()> onReloadToolbars = nullptr);
};

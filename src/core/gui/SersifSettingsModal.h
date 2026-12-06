/*
 * Sersif Board
 *
 * Modular Sersif Studio Settings Modal (Themes, Pen & Tablet, Workspace, System)
 *
 * @author Sersif Académie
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
                     std::function<void()> onOpenSystemPrefs, std::function<void()> onOpenAbout = nullptr,
                     std::function<void()> onRefreshLayout = nullptr);
};

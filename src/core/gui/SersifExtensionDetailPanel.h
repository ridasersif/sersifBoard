/*
 * Sersif Board
 *
 * VS Code-style Extension Details View (opens in place of the whiteboard)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <string>

#include <gtk/gtk.h>

#include "service/MarketplaceService.h"

class Control;
class Plugin;
struct MenuEntry;

class SersifExtensionDetailPanel {
public:
    struct Callbacks {
        std::function<void(const sersif::service::MarketplaceExtension&)> onInstall;
        std::function<void(const std::string& pluginName, bool nextEnabled)> onToggleEnabled;
        std::function<void(const std::string& pluginName, const std::string& displayName)> onUninstall;
        std::function<void(Plugin*, MenuEntry*)> onExecuteAction;
        std::function<void()> onCloseRequested;
    };

    SersifExtensionDetailPanel(Control* control, Callbacks callbacks);
    ~SersifExtensionDetailPanel() = default;

    GtkWidget* getWidget() const;
    const std::string& getCurrentTitle() const;
    const std::string& getCurrentId() const;

    void showExtension(const sersif::service::MarketplaceExtension* marketExt, Plugin* installedPlugin,
                       bool isInstalling, bool userRemovable);

private:
    void rebuildContent(const sersif::service::MarketplaceExtension* marketExt, Plugin* installedPlugin,
                        bool isInstalling, bool userRemovable);

private:
    Control* control = nullptr;
    Callbacks callbacks;
    std::string currentId;
    std::string currentTitle;

    GtkWidget* rootScroll = nullptr;
    GtkWidget* contentWrap = nullptr;
};

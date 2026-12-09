/*
 * Sersif Board
 *
 * Plugin main controller
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gtk/gtk.h>  // for GtkApplicationWindow

#include "Plugin.h"
#include "filesystem.h"

class Control;
class ToolMenuHandler;

class PluginController final {
public:
    explicit PluginController(Control* control);

public:
    /**
     * Register toolbar item and all other UI stuff
     */
    void registerToolbar();

    /**
     * @brief Create menu entries (one submenu per enabled plugin with menu entries)
     * The data is owned by the Plugin's themselves - do not unref the GMenuModel*
     */
    std::vector<std::pair<std::string, GMenuModel*>> createMenuSections(GtkApplicationWindow* win);

    /**
     * Add toolbar buttons
     */
    void registerToolButtons(ToolMenuHandler* toolMenuHandler);

    /**
     * Show Plugin manager Dialog
     */
    void showPluginManager() const;

    const std::vector<std::unique_ptr<Plugin>>& getPlugins() const { return this->plugins; }

    /// Install or reload a plugin directory dynamically into the running session & persist enabled state.
    Plugin* installOrReloadUserPlugin(const fs::path& pluginDir, GtkApplicationWindow* win);

    /// Uninstall a user-installed plugin cleanly and persist settings.
    bool uninstallUserPlugin(const std::string& pluginName, const fs::path& pluginDir);

    /// Enable or disable a plugin and save to Settings.
    void setPluginEnabledAndPersist(const std::string& pluginName, bool enabled);

    void setMenuAddedCallback(std::function<void(const std::string&, GMenuModel*)> cb);

private:
    void persistPluginStates() const;

    /**
     * The main controller
     */
    Control* control;

    /**
     * All loaded Plugins, sorted by name and path
     * Todo: replace with boost::flat_map
     */
    std::vector<std::unique_ptr<Plugin>> plugins;
    size_t nextMenuActionId = 0;
    std::function<void(const std::string&, GMenuModel*)> menuAddedCallback;
};

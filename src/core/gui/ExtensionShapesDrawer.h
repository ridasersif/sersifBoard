/*
 * Sersif Board
 *
 * Compact left-docked Extension Shapes Drawer (~260 px GtkRevealer)
 * with search, localized 8-category filter pills, 2-column SVG thumbnail
 * grid, and 1-click spawn/switch into the 3D overlay.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <gtk/gtk.h>

#include "extensions/SersifExtensionService.h"

class Control;
class Floating3DInspectorPanel;
class Floating3DOverlayController;
class MainWindow;

class ExtensionShapesDrawer {
public:
    ExtensionShapesDrawer(MainWindow* mainWindow, Control* control, Floating3DOverlayController* overlayCtrl);
    ~ExtensionShapesDrawer();

    ExtensionShapesDrawer(const ExtensionShapesDrawer&) = delete;
    ExtensionShapesDrawer& operator=(const ExtensionShapesDrawer&) = delete;

    [[nodiscard]] GtkWidget* getWidget() const noexcept { return revealer; }
    [[nodiscard]] GtkWidget* getDetachedWindow() const noexcept { return detachedWindow; }
    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] bool isDetached() const noexcept { return detached; }
    [[nodiscard]] const std::string& getActiveExtensionId() const noexcept { return activeExtId; }

    void toggleForExtension(std::string_view extId);
    void openForExtension(std::string_view extId);
    void openInspectorForExtension(std::string_view extId);
    void syncForOverlayExtension(std::string_view extId);
    void closeDrawer();
    void refreshShapes();
    void updateTheme(bool isLight);

    void attachInspectorPanel(Floating3DInspectorPanel* inspector);
    void clearOverlayController() noexcept { overlayCtrl = nullptr; }
    void showShapesView();
    void showInspectorView();
    void toggleDetached();
    void dockBack();
    void onMainSidebarShown();

private:
    void buildUi();
    void detachToWindow();
    void rebuildCategoryPills();
    void rebuildGrid();
    [[nodiscard]] std::string resolveLocale() const;

    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    Floating3DOverlayController* overlayCtrl = nullptr;

    GtkCssProvider* cssProvider = nullptr;
    bool isLightTheme = false;
    bool syncingCategory = false;
    bool detached = false;

    std::string activeExtId;
    std::string activeCategory = "all";
    std::string searchQuery;
    std::vector<srb::ext::RegisteredShapeItem> cachedShapes;

    GtkWidget* revealer = nullptr;
    GtkWidget* viewStack = nullptr;
    GtkWidget* detachedWindow = nullptr;
    GtkWidget* drawerBox = nullptr;
    GtkWidget* headerIcon = nullptr;
    GtkWidget* headerTitle = nullptr;
    GtkWidget* detachBtn = nullptr;
    GtkWidget* activeShapeBannerBtn = nullptr;
    GtkWidget* searchEntry = nullptr;
    GtkWidget* categoryBox = nullptr;
    GtkWidget* flowBox = nullptr;
    GtkWidget* emptyLabel = nullptr;
    Floating3DInspectorPanel* embeddedInspector = nullptr;

    struct CatPill {
        std::string key;
        GtkWidget* btn = nullptr;
    };
    std::vector<CatPill> categoryPills;
};

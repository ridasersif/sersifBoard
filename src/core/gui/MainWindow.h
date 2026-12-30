/*
 * Sersif Board
 *
 * The Main window
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#pragma once

#include <array>    // for array
#include <atomic>   // for atomic_bool
#include <cstddef>  // for size_t
#include <memory>   // for unique_ptr
#include <optional> // for optional
#include <string>   // for string
#include <string_view>
#include <vector>   // for vector

#include <gdk/gdk.h>      // for GdkDragContext, GdkEvent
#include <glib-object.h>  // for GClosure
#include <glib.h>         // for gpointer, gboolean, gint
#include <gtk/gtk.h>      // for GtkWidget, GtkCheckMenu...

#include "gui/sidebar/ExtensionDetailsDialog.h"
#include "util/Point.h"
#include "util/raii/GObjectSPtr.h"

#include "GladeGui.h"            // for GladeGui
#include "ToolbarDefinitions.h"  // for TOOLBAR_DEFINITIONS_LEN

class Control;
class Layout;
class SpinPageAdapter;
class ScrollHandling;
class ToolMenuHandler;
class ToolbarData;
class ToolbarModel;
class BoardView;
class ExtensionShapesDrawer;
class Floating3DInspectorPanel;
class Floating3DOverlayController;
class FloatingSelectionBar;
class PdfFloatingToolbox;
class FloatingToolbox;
class GladeSearchpath;
class NewBoardHub;
class SersifPdfDockPanel;
class WelcomeScreen;

namespace srb::update {
struct UpdateCheckResult;
}

class Menubar;

typedef std::array<srb::util::WidgetSPtr, TOOLBAR_DEFINITIONS_LEN> ToolbarWidgetArray;

class MainWindow: public GladeGui {
public:
    MainWindow(GladeSearchpath* gladeSearchPath, Control* control, GtkApplication* parent);
    ~MainWindow() override;

    void populate(GladeSearchpath* gladeSearchPath);

public:
    GMenuModel* getMenuModel() const;

    void show(GtkWindow* parent) override;

    void toolbarSelected(const std::string& id);
    void toolbarSelected(ToolbarData* d);
    ToolbarData* getSelectedToolbar() const;

private:
    const ToolbarData* clearToolbar();
    void loadToolbar(ToolbarData* d);

public:
    /**
     * reloadToolbars reloads the currently selected toolbar
     *
     * This is especially useful when a change in the SettingsDialog should be reflected right away
     */
    void reloadToolbars();

    void updatePageNumbers(size_t page, size_t pagecount, size_t pdfpage);

    void setDocumentDisplayTitle(const std::string& docTitle);
    void syncSersifDirtyUiState(bool isDirty);

    void setMaximized(bool maximized);
    bool isMaximized() const;

    void setFullscreen(bool enabled) const;

    bool isDarkTheme() const;

    BoardView* getBoard() const;
    BoardView* getMainBoard() const;
    BoardView* getPdfBoard() const;
    BoardView* getBoardFor(const Control* ctrl) const;
    Control* getActiveControl() const;
    void setFocusedCanvas(bool isPdf);
    void notifySecondaryPageChanged(size_t page, size_t pagecount);

    void setMenubarVisible(bool visible);
    void setSidebarVisible(bool visible);
    void setToolbarVisible(bool visible);

    Control* getControl() const;

    PdfFloatingToolbox* getPdfToolbox() const;
    FloatingToolbox* getFloatingToolbox() const;

    void updateScrollbarSidebarPosition();

    void setUndoDescription(const std::string& description);
    void setRedoDescription(const std::string& description);

    ToolbarModel* getToolbarModel() const;
    ToolMenuHandler* getToolMenuHandler() const;

    void setDynamicallyGeneratedSubmenuDisabled(bool disabled);

    void updateToolbarMenu();
    void updateColorscheme();

    const ToolbarWidgetArray& getToolbarWidgets() const;
    const char* getToolbarName(GtkToolbar* toolbar) const;

    Layout* getLayout() const;

    [[maybe_unused]] Menubar* getMenubar() const;

    /**
     * Disable kinetic scrolling if there is a touchscreen device that was manually mapped to another enabled input
     * device class. This is required so the GtkScrolledWindow does not swallow all the events.
     */
    void setGtkTouchscreenScrollingForDeviceMapping();
    void setGtkTouchscreenScrollingEnabled(bool enabled);

    /// Infer the window's DPI from available monitor info and use it to set the default zoom value.
    void setDPI() const;

    bool isPdfPanelVisible() const { return pdfPanelVisible; }
    GtkWidget* getWinBoard() const { return winBoard; }
    GtkWidget* getMainOverlay() const;
    GtkWidget* getSersifCanvasOverlay() const { return sersifCanvasOverlay; }
    void syncCaptureButtonState(bool active);
    void syncSpotlightButtonState(bool active);
    FloatingSelectionBar* getFloatingSelectionBar() const { return floatingSelectionBar.get(); }
    Floating3DOverlayController* getFloating3DOverlay() const { return floating3DOverlay.get(); }
    Floating3DInspectorPanel* getFloating3DInspector() const { return floating3DInspector.get(); }
    ExtensionShapesDrawer* getExtensionShapesDrawer() const { return extensionShapesDrawer.get(); }
    void showNewBoardHub();
    void hideNewBoardHub();
    NewBoardHub* getNewBoardHub() const { return newBoardHub.get(); }
    void showWelcomeScreen();
    void hideWelcomeScreen();
    void refreshWelcomeScreen();
    void showWelcomeStatusNotice(const std::string& message);
    bool isWelcomeScreenVisible() const;
    WelcomeScreen* getWelcomeScreen() const { return welcomeScreen.get(); }
    void openExtensionDetails(ExtensionDetailsContext ctx);
    void closeExtensionDetails();
    [[nodiscard]] bool isExtensionDetailsOpen() const;
    void syncExtensionDetailsIfOpen(std::string_view extId,
                                    std::optional<srb::ext::InstalledExtensionRecord> installed,
                                    std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry);
    void showSersifSettingsModal();
    void showUpdateAvailableBanner(const srb::update::UpdateCheckResult& result);

private:
    void initBoardWidget();
    void initPdfWorkspace();
    void initSersifStudioChrome();
    void setPdfPanelVisible(bool visible);
    void onPdfDockButtonToggled(GtkToggleButton* sourceBtn);
    void applySersifTheme(const std::string& themeId, bool updateCanvasBg);
    void applySersifIconPack(const std::string& rawPackId);

    void createToolbar();

    /**
     * Update the position of the separator in the paned container, adjusting it to the saved sidebar width.
     * @param contentWidth should be the width of the paned container. The caller should retrieve the width
     * of the container before any modifications to it, as that will reset its allocation.
     */
    void updatePanedPosition(int contentWidth);

    /**
     * Window close Button is pressed
     */
    static bool deleteEventCallback(GtkWidget* widget, GdkEvent* event, Control* control);

    /**
     * Window is maximized/minimized
     */
    static void windowMaximizedCallback(GObject* window, GParamSpec*, MainWindow* win);

    /**
     * Callback for drag & drop files
     */
    static void dragDataRecived(GtkWidget* widget, GdkDragContext* dragContext, gint x, gint y, GtkSelectionData* data,
                                guint info, guint time, MainWindow* win);

    /**
     * Load Overall CSS file with custom icons, other styling and potentially, user changes
     */
    static void loadMainCSS(GladeSearchpath* gladeSearchPath, const gchar* cssFilename);

private:
    void finalizeSidebarHide();
    void applySersifGlobalThemeCss(const std::string& themeId);
    void refreshSersifProjectTabsBar();

    Control* control;

    std::unique_ptr<BoardView> boardView;
    GtkWidget* winBoard = nullptr;
    std::unique_ptr<ScrollHandling> scrollHandling;

    std::unique_ptr<Control> pdfControl;
    std::unique_ptr<ScrollHandling> pdfScrollHandling;
    std::unique_ptr<BoardView> pdfBoard;
    GtkWidget* winPdfBoard = nullptr;
    bool activeCanvasIsPdf = false;

    std::atomic_bool gtkTouchscreenScrollingEnabled{true};

    std::unique_ptr<PdfFloatingToolbox> pdfFloatingToolBox;
    std::unique_ptr<FloatingToolbox> floatingToolbox;
    GtkWidget* sersifHeaderBar = nullptr;
    GtkWidget* sersifMenuBar = nullptr;
    GtkWidget* sersifDocLabel = nullptr;
    GtkWidget* sersifPdfToggleBtn = nullptr;
    GtkWidget* sersifFsDock = nullptr;
    GtkWidget* sersifFsPdfBtn = nullptr;
    GtkWidget* sersifProjectTabsBar = nullptr;
    GtkWidget* sersifProjectTabsList = nullptr;
    GtkWidget* sersifAutosaveStatusLbl = nullptr;
    GtkWidget* sersifActiveTabLabel = nullptr;
    std::string sersifActiveTabBaseName;
    int sersifLastDirtyUiState = -1;
    std::vector<std::string> sersifLastRenderedTabs;
    std::string sersifLastRenderedActiveTab;
    bool sersifTabsBarInitialized = false;
    GtkWidget* sersifSidebarRevealer = nullptr;
    GtkWidget* sersifCaptureBtn = nullptr;
    GtkWidget* sersifSpotlightBtn = nullptr;
    GtkWidget* sersifFsSpotlightBtn = nullptr;
    GtkCssProvider* sersifGlobalThemeProvider = nullptr;
    std::string lastAppliedThemeCssId;
    std::string lastUnifiedIconsPath;
    bool sersifSyncingPdfBtns = false;
    bool sersifSyncingCaptureBtn = false;
    bool sersifSyncingSpotlightBtn = false;
    std::unique_ptr<SersifPdfDockPanel> sersifPdfPanel;
    srb::util::WidgetSPtr sersifPdfPanedWidget;
    guint pdfPanedResizeTimerId = 0;
    bool pdfPanelVisible = false;
    GtkWidget* sersifCanvasOverlay = nullptr;
    GtkWidget* sersifBoardWorkspaceRow = nullptr;
    std::unique_ptr<FloatingSelectionBar> floatingSelectionBar;
    std::unique_ptr<Floating3DOverlayController> floating3DOverlay;
    std::unique_ptr<Floating3DInspectorPanel> floating3DInspector;
    std::unique_ptr<ExtensionShapesDrawer> extensionShapesDrawer;
    std::unique_ptr<ExtensionDetailsDialog> extensionDetailsPage;
    std::vector<std::string> lastRenderedExtensionToolIds;
    std::shared_ptr<std::atomic_bool> mainAlive = std::make_shared<std::atomic_bool>(true);
    std::unique_ptr<NewBoardHub> newBoardHub;
    std::unique_ptr<WelcomeScreen> welcomeScreen;
    GtkWidget* updateBanner = nullptr;

    // Toolbars
    std::unique_ptr<ToolMenuHandler> toolbar;
    ToolbarData* selectedToolbar = nullptr;

    std::unique_ptr<Menubar> menubar;

    bool maximized = false;
    bool darkMode = false;
    bool modifiedGtkSettingsTheme = false;

    ToolbarWidgetArray toolbarWidgets;

    bool sidebarVisible = true;

    /// The last monitor the window has been moved to -- used for setting dpi
    GdkMonitor* lastMonitor = nullptr;

    srb::util::WidgetSPtr boxContainerWidget;
    srb::util::WidgetSPtr panedContainerWidget;
    srb::util::WidgetSPtr mainContentWidget;
    srb::util::WidgetSPtr sidebarWidget;
};

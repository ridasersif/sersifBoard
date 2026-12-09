/*
 * Sersif Board
 *
 * The Main window
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>    // for array
#include <atomic>   // for atomic_bool
#include <cstddef>  // for size_t
#include <memory>   // for unique_ptr
#include <string>   // for string

#include <gdk/gdk.h>      // for GdkDragContext, GdkEvent
#include <glib-object.h>  // for GClosure
#include <glib.h>         // for gpointer, gboolean, gint
#include <gtk/gtk.h>      // for GtkWidget, GtkCheckMenu...

#include "util/Point.h"
#include "util/raii/GObjectSPtr.h"

#include "GladeGui.h"            // for GladeGui
#include "SersifExtensionDetailPanel.h"
#include "ToolbarDefinitions.h"  // for TOOLBAR_DEFINITIONS_LEN

class Control;
class Layout;
class SpinPageAdapter;
class ScrollHandling;
class ToolMenuHandler;
class ToolbarData;
class ToolbarModel;
class XournalView;
class PdfFloatingToolbox;
class FloatingToolbox;
class GladeSearchpath;
class Sersif3DOverlayManager;
class SersifPdfDockPanel;
class SersifSelectionBarManager;

class Menubar;

typedef std::array<xoj::util::WidgetSPtr, TOOLBAR_DEFINITIONS_LEN> ToolbarWidgetArray;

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

    XournalView* getXournal() const;
    XournalView* getBoardXournal() const;
    XournalView* getPdfXournal() const;
    XournalView* getXournalFor(const Control* ctrl) const;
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
    GtkWidget* getWinXournal() const { return winXournal; }
    GtkWidget* getMainOverlay() const;
    GtkWidget* getSersifCanvasOverlay() const { return sersifCanvasOverlay; }
    Sersif3DOverlayManager* get3DOverlayManager() const { return sersif3DOverlayManager.get(); }
    SersifSelectionBarManager* getSelectionBarManager() const { return sersifSelectionBarManager.get(); }
    void syncCaptureButtonState(bool active);

    void openExtensionDetailView(const sersif::service::MarketplaceExtension* marketExt, Plugin* installedPlugin,
                                 bool isInstalling, bool userRemovable, SersifExtensionDetailPanel::Callbacks callbacks);
    void refreshExtensionDetailViewIfOpen(const std::string& extId,
                                          const sersif::service::MarketplaceExtension* marketExt,
                                          Plugin* installedPlugin, bool isInstalling, bool userRemovable);
    void closeExtensionDetailView();
    bool isExtensionDetailOpen() const { return extDetailOpen; }

private:
    void initXournalWidget();
    void initPdfWorkspace();
    void initSersifStudioChrome();
    void setPdfPanelVisible(bool visible);
    void onPdfDockButtonToggled(GtkToggleButton* sourceBtn);
    void applySersifTheme(const std::string& themeId, bool updateCanvasBg);
    void showSersifSettingsModal();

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

    std::unique_ptr<XournalView> xournal;
    GtkWidget* winXournal = nullptr;
    std::unique_ptr<ScrollHandling> scrollHandling;

    std::unique_ptr<Control> pdfControl;
    std::unique_ptr<ScrollHandling> pdfScrollHandling;
    std::unique_ptr<XournalView> pdfXournal;
    GtkWidget* winPdfXournal = nullptr;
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
    GtkWidget* sersifSidebarRevealer = nullptr;
    GtkWidget* sersifCaptureBtn = nullptr;
    GtkCssProvider* sersifGlobalThemeProvider = nullptr;
    bool sersifSyncingPdfBtns = false;
    bool sersifSyncingCaptureBtn = false;
    std::unique_ptr<SersifPdfDockPanel> sersifPdfPanel;
    xoj::util::WidgetSPtr sersifPdfPanedWidget;
    bool pdfPanelVisible = false;
    std::unique_ptr<SersifExtensionDetailPanel> sersifExtDetailPanel;
    std::unique_ptr<Sersif3DOverlayManager> sersif3DOverlayManager;
    std::unique_ptr<SersifSelectionBarManager> sersifSelectionBarManager;
    GtkWidget* sersifCanvasOverlay = nullptr;
    bool extDetailOpen = false;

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

    xoj::util::WidgetSPtr boxContainerWidget;
    xoj::util::WidgetSPtr panedContainerWidget;
    xoj::util::WidgetSPtr mainContentWidget;
    xoj::util::WidgetSPtr sidebarWidget;
};

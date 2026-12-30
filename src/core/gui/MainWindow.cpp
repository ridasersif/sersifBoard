#include "MainWindow.h"

#include <cairo.h>                  // for cairo_surface_destroy
#include <gdk-pixbuf/gdk-pixbuf.h>  // for gdk_pixbuf_new_fr...
#include <gdk/gdk.h>                // for gdk_screen_get_de...
#include <gio/gio.h>                // for g_cancellable_is_...
#include <gtk/gtkcssprovider.h>     // for gtk_css_provider_...

#include "control/AudioController.h"         // for AudioController
#include "control/Control.h"                 // for Control
#include "control/DeviceListHelper.h"        // for getSourceMapping
#include "control/ScrollHandler.h"           // for ScrollHandler
#include "control/actions/ActionDatabase.h"  // for ActionDatabase
#include "control/jobs/SersifScheduler.h"    // for SersifScheduler
#include "control/layer/LayerController.h"   // for LayerController
#include "control/settings/Settings.h"
#include "control/settings/SettingsEnums.h"  // for SCROLLBAR_HIDE_HO...
#include "control/zoom/ZoomControl.h"        // for ZoomControl
#include "extensions/CommandPaletteDialog.h"
#include "extensions/SersifExtensionService.h"          // for Settings
#include "gui/ExtensionShapesDrawer.h"                  // for ExtensionShapesDrawer
#include "gui/Floating3DInspectorPanel.h"               // for Floating3DInspectorPanel
#include "gui/Floating3DOverlayController.h"            // for Floating3DOverlayController
#include "gui/FloatingSelectionBar.h"                   // for FloatingSelectionBar
#include "gui/FloatingToolbox.h"                        // for FloatingToolbox
#include "gui/GladeGui.h"                               // for GladeGui
#include "gui/NewBoardHub.h"                            // for NewBoardHub
#include "gui/PdfFloatingToolbox.h"                     // for PdfFloatingToolbox
#include "gui/SearchBar.h"                              // for SearchBar
#include "gui/SersifPdfDockPanel.h"                     // for SersifPdfDockPanel
#include "gui/SersifSettingsModal.h"                    // for SersifSettingsModal
#include "gui/WelcomeScreen.h"                          // for WelcomeScreen
#include "gui/inputdevices/InputEvents.h"               // for INPUT_DEVICE_TOUC...
#include "gui/menus/menubar/Menubar.h"                  // for Menubar
#include "gui/menus/menubar/ToolbarSelectionSubmenu.h"  // for ToolbarSelectionSubmenu
#include "gui/scroll/ScrollHandling.h"                  // for ScrollHandling
#include "gui/sidebar/Sidebar.h"                        // for Sidebar
#include "gui/toolbarMenubar/ToolMenuHandler.h"         // for ToolMenuHandler
#include "gui/toolbarMenubar/model/ToolbarData.h"       // for ToolbarData
#include "gui/toolbarMenubar/model/ToolbarModel.h"      // for ToolbarModel
#include "gui/widgets/BoardWidget.h"                    // for gtk_sersif_board_get_l...
#include "gui/widgets/SpinPageAdapter.h"                // for SpinPageAdapter
#include "util/GListView.h"                             // for GListView, GListV...
#include "util/GtkUtil.h"                               // for getWidgetDPI
#include "util/PathUtil.h"                              // for getConfigFile
#include "util/PlaceholderString.h"                     // for PlaceholderString
#include "util/SrbMsgBox.h"                             // for SrbMsgBox
#include "util/StringUtils.h"                           // for char_cast
#include "util/UpdateCheck.h"                           // for UpdateCheckResult
#include "util/Util.h"                                  // for execInUiThread, npos
#include "util/glib_casts.h"                            // for wrap_for_once_v
#include "util/gtk4_helper.h"                           // for gtk_widget_get_width
#include "util/i18n.h"                                  // for FS, _F
#include "util/raii/CStringWrapper.h"                   // for OwnedCString

#include "BoardView.h"           // for BoardView
#include "GladeSearchpath.h"     // for GladeSearchpath
#include "SersifCursor.h"        // for SersifCursor
#include "ToolbarDefinitions.h"  // for TOOLBAR_DEFINITIO...
#include "config-dev.h"          // for TOOLBAR_CONFIG
#include "filesystem.h"          // for path, exists

#ifdef __APPLE__
// the following header file contains a definition of struct Point that conflicts with model/Point.h
#define Point Point_CF
#include <CoreFoundation/CoreFoundation.h>
#undef Point
#endif

using std::string;


static void themeCallback(GObject*, GParamSpec*, gpointer data) { static_cast<MainWindow*>(data)->updateColorscheme(); }

MainWindow::MainWindow(GladeSearchpath* gladeSearchPath, Control* control, GtkApplication* parent):
        GladeGui(gladeSearchPath, "main.glade", "mainWindow"),
        control(control),
        toolbar(std::make_unique<ToolMenuHandler>(control, this)),
        menubar(std::make_unique<Menubar>()) {
    gtk_window_set_application(GTK_WINDOW(getWindow()), parent);

    panedContainerWidget.reset(get("panelMainContents"), srb::util::ref);
    boxContainerWidget.reset(get("mainContentContainer"), srb::util::ref);
    mainContentWidget.reset(get("boxContents"), srb::util::ref);
    sidebarWidget.reset(get("sidebar"), srb::util::ref);

    loadMainCSS(gladeSearchPath, "sersifboard.css");

    GtkOverlay* overlay = GTK_OVERLAY(get("mainOverlay"));
    this->pdfFloatingToolBox = std::make_unique<PdfFloatingToolbox>(this, overlay);
    this->floatingToolbox = std::make_unique<FloatingToolbox>(this, overlay);

    for (size_t i = 0; i < TOOLBAR_DEFINITIONS_LEN; i++) {
        this->toolbarWidgets[i].reset(get(TOOLBAR_DEFINITIONS[i].guiName), srb::util::ref);
    }

    initBoardWidget();

    setSidebarVisible(control->getSettings()->isSidebarVisible());

    // Window handler
    g_signal_connect(this->window, "delete-event", srb::util::wrap_for_g_callback_v<deleteEventCallback>,
                     this->control);
#if GTK_MAJOR_VERSION == 3
    g_signal_connect(this->window, "notify::is-maximized", srb::util::wrap_for_g_callback_v<windowMaximizedCallback>,
                     this);
#else
    g_signal_connect(this->window, "notify::maximized", srb::util::wrap_for_g_callback_v<windowMaximizedCallback>,
                     this);
#endif

    g_signal_connect(
            this->window, "configure-event", G_CALLBACK(+[](GtkWidget* widget, GdkEvent*, gpointer self) -> gboolean {
                auto win = static_cast<MainWindow*>(self);
                GdkWindow* gdkWindow = gtk_widget_get_window(widget);
                GdkDisplay* display = gdkWindow ? gdk_window_get_display(gdkWindow) : nullptr;
                GdkMonitor* monitor = display ? gdk_display_get_monitor_at_window(display, gdkWindow) : nullptr;
                if (monitor && monitor != win->lastMonitor) {
                    win->lastMonitor = monitor;
                    const char* monitorName = gdk_monitor_get_model(monitor);
                    g_debug("Window moved to monitor \"%s\"", monitorName);
                    win->setDPI();
                }
                if (win && win->floating3DOverlay) {
                    win->floating3DOverlay->syncGeometry();
                }
                return false;
            }),
            this);

    // "watch over" all key events
    auto keyPropagate = +[](GtkWidget* w, GdkEvent* e, gpointer selfPtr) -> gboolean {
        auto* mw = static_cast<MainWindow*>(selfPtr);
        if (mw && e && e->type == GDK_KEY_PRESS) {
            const guint mods = e->key.state & gtk_accelerator_get_default_mod_mask();
            const bool ctrlShift =
                    ((mods & GDK_CONTROL_MASK) != 0) && ((mods & GDK_SHIFT_MASK) != 0) && ((mods & GDK_MOD1_MASK) == 0);
            if (ctrlShift && (e->key.keyval == GDK_KEY_K || e->key.keyval == GDK_KEY_k)) {
                srb::ext::CommandPaletteDialog::show(GTK_WINDOW(mw->window), mw->control);
                return TRUE;
            }
            if (ctrlShift && (e->key.keyval == GDK_KEY_X || e->key.keyval == GDK_KEY_x)) {
                if (mw->control && mw->control->getSidebar()) {
                    mw->control->getSidebar()->showExtensionsSidebar();
                    return TRUE;
                }
            }
        }
        if (mw && mw->welcomeScreen && mw->welcomeScreen->isVisible()) {
            if (e && e->type == GDK_KEY_PRESS && e->key.keyval == GDK_KEY_Escape) {
                if (mw->welcomeScreen->isDismissible()) {
                    mw->welcomeScreen->hide();
                }
                return TRUE;
            }
            if (e && (e->type == GDK_KEY_PRESS || e->type == GDK_KEY_RELEASE)) {
                const guint mods = e->key.state & gtk_accelerator_get_default_mod_mask();
                if ((mods & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_META_MASK)) == 0) {
                    const guint kv = e->key.keyval;
                    const bool isNavOrActivateKey =
                            (kv == GDK_KEY_Return || kv == GDK_KEY_KP_Enter || kv == GDK_KEY_space ||
                             kv == GDK_KEY_Tab || kv == GDK_KEY_ISO_Left_Tab || kv == GDK_KEY_Up ||
                             kv == GDK_KEY_Down || kv == GDK_KEY_Left || kv == GDK_KEY_Right);
                    GtkWidget* focus = gtk_window_get_focus(GTK_WINDOW(w));
                    const bool focusInWelcome =
                            focus && mw->welcomeScreen->getWidget() &&
                            (focus == mw->welcomeScreen->getWidget() ||
                             gtk_widget_is_ancestor(focus, mw->welcomeScreen->getWidget()));
                    if (!isNavOrActivateKey || !focusInWelcome) {
                        return TRUE;
                    }
                }
            }
        }
        if (mw && mw->newBoardHub && mw->newBoardHub->isVisible()) {
            if (e && e->type == GDK_KEY_PRESS && e->key.keyval == GDK_KEY_Escape) {
                mw->newBoardHub->hide();
                return TRUE;
            }
            if (e && (e->type == GDK_KEY_PRESS || e->type == GDK_KEY_RELEASE)) {
                const guint mods = e->key.state & gtk_accelerator_get_default_mod_mask();
                if ((mods & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_META_MASK)) == 0) {
                    return TRUE;
                }
            }
        }
        if (mw && mw->isExtensionDetailsOpen() && e && e->type == GDK_KEY_PRESS && e->key.keyval == GDK_KEY_Escape) {
            mw->closeExtensionDetails();
            return TRUE;
        }
        return gtk_window_propagate_key_event(GTK_WINDOW(w), (GdkEventKey*)(e));
    };
    g_signal_connect(this->window, "key-press-event", G_CALLBACK(keyPropagate), this);
    g_signal_connect(this->window, "key-release-event", G_CALLBACK(keyPropagate), this);

    updateScrollbarSidebarPosition();

    gtk_window_set_default_size(GTK_WINDOW(this->window), control->getSettings()->getMainWndWidth(),
                                control->getSettings()->getMainWndHeight());

    if (control->getSettings()->isMainWndMaximized()) {
        gtk_window_maximize(GTK_WINDOW(this->window));
    } else {
        gtk_window_unmaximize(GTK_WINDOW(this->window));
    }

    Util::execInUiThread([=]() {
        // Execute after the window is visible, else the check won't work
        control->setShowMenubar(control->getSettings()->isMenubarVisible());
    });

    // Drag and Drop
    g_signal_connect(this->window, "drag-data-received", G_CALLBACK(dragDataRecived), this);

    gtk_drag_dest_set(this->window, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(this->window);
    gtk_drag_dest_add_image_targets(this->window);
    gtk_drag_dest_add_text_targets(this->window);

    g_signal_connect(gtk_widget_get_settings(this->window), "notify::gtk-theme-name", G_CALLBACK(themeCallback), this);
    g_signal_connect(gtk_widget_get_settings(this->window), "notify::gtk-application-prefer-dark-theme",
                     G_CALLBACK(themeCallback), this);

    updateColorscheme();
}

void MainWindow::populate(GladeSearchpath* gladeSearchPath) {

    toolbar->populate(gladeSearchPath);
    menubar->populate(gladeSearchPath, this);

    initSersifStudioChrome();

    // need to create tool buttons registered in plugins, so they can be added to toolbars
    control->registerPluginToolButtons(this->toolbar.get());

    createToolbar();

    control->syncAdaptivePaletteToCurrentPage();

    setToolbarVisible(control->getSettings()->isToolbarVisible());
}

GMenuModel* MainWindow::getMenuModel() const { return menubar->getModel(); }

MainWindow::~MainWindow() {
    this->mainAlive->store(false);
    if (this->control && this->control->getExtensionService()) {
        this->control->getExtensionService()->setOverlayLaunchCallback(nullptr);
        this->control->getExtensionService()->setShapesDrawerToggleCallback(nullptr);
    }
    this->extensionShapesDrawer.reset();
    this->floating3DInspector.reset();
    this->extensionDetailsPage.reset();
    this->floating3DOverlay.reset();
    this->newBoardHub.reset();
    this->welcomeScreen.reset();
    this->floatingSelectionBar.reset();
    if (this->pdfPanedResizeTimerId != 0) {
        g_source_remove(this->pdfPanedResizeTimerId);
        this->pdfPanedResizeTimerId = 0;
    }
    if (this->sersifActiveTabLabel) {
        g_object_remove_weak_pointer(G_OBJECT(this->sersifActiveTabLabel),
                                     reinterpret_cast<gpointer*>(&this->sersifActiveTabLabel));
        this->sersifActiveTabLabel = nullptr;
    }
    if (this->updateBanner) {
        g_object_remove_weak_pointer(G_OBJECT(this->updateBanner), reinterpret_cast<gpointer*>(&this->updateBanner));
        this->updateBanner = nullptr;
    }
    this->sersifPdfPanel.reset();
    this->pdfBoard.reset();
    this->pdfScrollHandling.reset();
    this->pdfControl.reset();

    if (this->sersifGlobalThemeProvider) {
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->sersifGlobalThemeProvider));
        }
        g_object_unref(this->sersifGlobalThemeProvider);
        this->sersifGlobalThemeProvider = nullptr;
    }
}

void MainWindow::updateColorscheme() {
    g_signal_handlers_block_by_func(gtk_widget_get_settings(this->window),
                                    reinterpret_cast<gpointer>(G_CALLBACK(themeCallback)), this);

    const std::string sersifTheme = normalizeSersifTheme(control->getSettings()->getSersifTheme());
    this->darkMode = !isLightSersifTheme(sersifTheme);

    // Active Sersif Icon Pack search path (<uiPath>/icon-packs/<packId> -> <uiPath>/icons)
    {
        const std::string packId = normalizeSersifIconPack(control->getSettings()->getSersifIconPack());
        const auto uiPath = this->getGladeSearchPath()->getFirstSearchPath();
        const auto unifiedIcons = (uiPath / "icons");
        const std::string unifiedIconsStr = char_cast(unifiedIcons.u8string().c_str());

        std::error_code packEc;
        const auto packIcons = (uiPath / "icon-packs" / packId);
        const bool useCustomPack =
                (packId != "emoji") && fs::exists(packIcons, packEc) && fs::is_directory(packIcons, packEc);
        const std::string packIconsStr = char_cast(packIcons.u8string().c_str());
        const std::string primaryIconsStr = useCustomPack ? packIconsStr : unifiedIconsStr;

        GtkIconTheme* iconTheme = gtk_icon_theme_get_default();
        gchar** existingPaths = nullptr;
        gint existingCount = 0;
        gtk_icon_theme_get_search_path(iconTheme, &existingPaths, &existingCount);
        std::vector<std::string> rebuiltPaths;
        if (useCustomPack) {
            rebuiltPaths.push_back(packIconsStr);
        }
        rebuiltPaths.push_back(unifiedIconsStr);
        if (existingPaths) {
            std::error_code ec;
            for (gint i = 0; i < existingCount; ++i) {
                std::string p(existingPaths[i]);
                if (p.find("iconsLucide-") != std::string::npos || p.find("icon-packs") != std::string::npos) {
                    continue;
                }
                fs::path pFs(std::u8string_view(reinterpret_cast<const char8_t*>(p.data()), p.size()));
                ec.clear();
                if (p == unifiedIconsStr || (fs::exists(unifiedIcons, ec) && !ec && fs::exists(pFs, ec) && !ec &&
                                             fs::equivalent(pFs, unifiedIcons, ec) && !ec)) {
                    continue;
                }
                rebuiltPaths.emplace_back(std::move(p));
            }
        }
        bool matchesExisting = (this->lastUnifiedIconsPath == primaryIconsStr) && existingPaths != nullptr &&
                               existingCount >= 0 && static_cast<size_t>(existingCount) == rebuiltPaths.size();
        if (matchesExisting) {
            for (gint i = 0; i < existingCount; ++i) {
                if (rebuiltPaths[static_cast<size_t>(i)] != existingPaths[i]) {
                    matchesExisting = false;
                    break;
                }
            }
        }
        if (existingPaths) {
            g_strfreev(existingPaths);
        }
        if (!matchesExisting) {
            std::vector<const gchar*> cPaths;
            cPaths.reserve(rebuiltPaths.size());
            for (const auto& s: rebuiltPaths) {
                cPaths.push_back(s.c_str());
            }
            gtk_icon_theme_set_search_path(iconTheme, cPaths.data(), static_cast<gint>(cPaths.size()));
            gtk_icon_theme_rescan_if_needed(iconTheme);
            this->lastUnifiedIconsPath = primaryIconsStr;
            if (this->window) {
                gtk_widget_queue_draw(this->window);
            }
        }
    }

    GtkStyleContext* context = gtk_widget_get_style_context(GTK_WIDGET(this->window));
    GtkSettings* gtkSettings = gtk_widget_get_settings(this->window);
    gboolean curPreferDark = FALSE;
    g_object_get(gtkSettings, "gtk-application-prefer-dark-theme", &curPreferDark, nullptr);
    if (this->darkMode) {
        if (!gtk_style_context_has_class(context, "darkMode")) {
            gtk_style_context_add_class(context, "darkMode");
        }
        if (!curPreferDark) {
            g_object_set(gtkSettings, "gtk-application-prefer-dark-theme", TRUE, nullptr);
        }
    } else {
        if (gtk_style_context_has_class(context, "darkMode")) {
            gtk_style_context_remove_class(context, "darkMode");
        }
        if (curPreferDark) {
            g_object_set(gtkSettings, "gtk-application-prefer-dark-theme", FALSE, nullptr);
        }
    }

    g_debug("Sersif theme: %s (%s), icon theme: %s", sersifTheme.c_str(), this->darkMode ? "dark" : "light",
            iconThemeToString(control->getSettings()->getIconTheme()));

    g_signal_handlers_unblock_by_func(gtk_widget_get_settings(this->window), reinterpret_cast<gpointer>(themeCallback),
                                      this);
}

void MainWindow::initBoardWidget() {
    winBoard = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(winBoard), GTK_POLICY_EXTERNAL, GTK_POLICY_EXTERNAL);
    gtk_widget_set_visible(gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(winBoard)), FALSE);
    gtk_widget_set_visible(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(winBoard)), FALSE);

    setGtkTouchscreenScrollingForDeviceMapping();

    gtk_box_append(GTK_BOX(get("boxContents")), winBoard);

    scrollHandling = std::make_unique<ScrollHandling>(GTK_SCROLLED_WINDOW(winBoard));

    this->boardView = std::make_unique<BoardView>(winBoard, control, scrollHandling.get());

    control->getZoomControl()->initZoomHandler(this->window, winBoard, boardView.get(), control);
    gtk_widget_show_all(winBoard);

    if (GtkWidget* w = this->boardView->getWidget()) {
        gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_FOCUS_CHANGE_MASK);
        g_signal_connect(w, "enter-notify-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(false);
                             }
                             return FALSE;
                         }),
                         this);
        g_signal_connect(w, "focus-in-event", G_CALLBACK(+[](GtkWidget*, GdkEventFocus*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(false);
                             }
                             return FALSE;
                         }),
                         this);
    }
}

namespace {
void fitControlToPaneWidth(Control* ctrl);
}  // namespace

void MainWindow::initPdfWorkspace() {
    if (this->pdfControl) {
        return;
    }
    this->pdfControl = std::make_unique<Control>(this->control, this);
    this->winPdfBoard = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->winPdfBoard), GTK_POLICY_EXTERNAL, GTK_POLICY_EXTERNAL);
    gtk_widget_set_visible(gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(this->winPdfBoard)), FALSE);
    gtk_widget_set_visible(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(this->winPdfBoard)), FALSE);

    InputDeviceClass touchscreenClass =
            DeviceListHelper::getSourceMapping(GDK_SOURCE_TOUCHSCREEN, this->control->getSettings());
    bool touchScroll =
            touchscreenClass == INPUT_DEVICE_TOUCHSCREEN && !this->control->getSettings()->getTouchDrawingEnabled();
    if (!this->control->getSettings()->getGtkTouchInertialScrollingEnabled()) {
        touchScroll = false;
    }
    gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(this->winPdfBoard), touchScroll);

    this->pdfScrollHandling = std::make_unique<ScrollHandling>(GTK_SCROLLED_WINDOW(this->winPdfBoard));
    this->pdfBoard =
            std::make_unique<BoardView>(this->winPdfBoard, this->pdfControl.get(), this->pdfScrollHandling.get());
    this->pdfControl->getZoomControl()->initZoomHandler(this->window, this->winPdfBoard, this->pdfBoard.get(),
                                                        this->pdfControl.get());
    this->pdfControl->initSecondaryWindow(this);

    if (GtkWidget* w = this->pdfBoard->getWidget()) {
        gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_FOCUS_CHANGE_MASK);
        g_signal_connect(w, "enter-notify-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(true);
                             }
                             return FALSE;
                         }),
                         this);
        g_signal_connect(w, "focus-in-event", G_CALLBACK(+[](GtkWidget*, GdkEventFocus*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(true);
                             }
                             return FALSE;
                         }),
                         this);
    }

    gtk_widget_show_all(this->winPdfBoard);

    if (!this->sersifPdfPanedWidget) {
        this->sersifPdfPanedWidget.reset(gtk_paned_new(GTK_ORIENTATION_HORIZONTAL), srb::util::adopt);
        gtk_widget_set_name(this->sersifPdfPanedWidget.get(), "sersifPdfPaned");
        gtk_paned_set_wide_handle(GTK_PANED(this->sersifPdfPanedWidget.get()), TRUE);
        g_signal_connect(this->sersifPdfPanedWidget.get(), "notify::position",
                         G_CALLBACK(+[](GObject*, GParamSpec*, gpointer selfPtr) {
                             auto* mw = static_cast<MainWindow*>(selfPtr);
                             if (!mw || !mw->pdfPanelVisible) {
                                 return;
                             }
                             if (mw->pdfPanedResizeTimerId != 0) {
                                 g_source_remove(mw->pdfPanedResizeTimerId);
                                 mw->pdfPanedResizeTimerId = 0;
                             }
                             mw->pdfPanedResizeTimerId = g_timeout_add(
                                     45,
                                     +[](gpointer data) -> gboolean {
                                         auto* self = static_cast<MainWindow*>(data);
                                         self->pdfPanedResizeTimerId = 0;
                                         if (self->pdfPanelVisible) {
                                             fitControlToPaneWidth(self->control);
                                             fitControlToPaneWidth(self->pdfControl.get());
                                         }
                                         return G_SOURCE_REMOVE;
                                     },
                                     mw);
                         }),
                         this);
    }

    if (!this->sersifPdfPanel) {
        this->sersifPdfPanel = std::make_unique<SersifPdfDockPanel>(
                this, this->control, this->pdfControl.get(), this->winPdfBoard, this->pdfBoard.get(), [this]() {
                    if (this->sersifPdfToggleBtn) {
                        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifPdfToggleBtn), FALSE);
                    } else {
                        this->setPdfPanelVisible(false);
                    }
                });
    }
}

void MainWindow::setGtkTouchscreenScrollingForDeviceMapping() {
    InputDeviceClass touchscreenClass =
            DeviceListHelper::getSourceMapping(GDK_SOURCE_TOUCHSCREEN, this->getControl()->getSettings());

    setGtkTouchscreenScrollingEnabled(touchscreenClass == INPUT_DEVICE_TOUCHSCREEN &&
                                      !control->getSettings()->getTouchDrawingEnabled());
}

void MainWindow::setGtkTouchscreenScrollingEnabled(bool enabled) {
    if (!control->getSettings()->getGtkTouchInertialScrollingEnabled()) {
        enabled = false;
    }
    gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(winBoard), enabled);
    if (winPdfBoard) {
        gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(winPdfBoard), enabled);
    }
}

auto MainWindow::getLayout() const -> Layout* { return this->getBoard()->getLayout(); }

auto cancellable_cancel(GCancellable* cancel) -> bool {
    g_cancellable_cancel(cancel);

    g_warning("Timeout... Cancel loading URL");

    return false;
}

void MainWindow::dragDataRecived(GtkWidget* widget, GdkDragContext* dragContext, gint x, gint y, GtkSelectionData* data,
                                 guint info, guint time, MainWindow* win) {
    GtkWidget* source = gtk_drag_get_source_widget(dragContext);
    if (source && widget == gtk_widget_get_toplevel(source)) {
        gtk_drag_finish(dragContext, false, false, time);
        return;
    }

    guchar* text = gtk_selection_data_get_text(data);
    if (text) {
        win->hideWelcomeScreen();
        win->getActiveControl()->clipboardPasteText(reinterpret_cast<const char*>(text));

        g_free(text);
        gtk_drag_finish(dragContext, true, false, time);
        return;
    }

    srb::util::GObjectSPtr<GdkPixbuf> image(gtk_selection_data_get_pixbuf(data), srb::util::adopt);
    if (image) {
        win->hideWelcomeScreen();
        win->getActiveControl()->clipboardPasteImage(image.get());

        gtk_drag_finish(dragContext, true, false, time);
        return;
    }

    gchar** uris = gtk_selection_data_get_uris(data);
    if (uris) {
        for (int i = 0; uris[i] != nullptr && i < 3; i++) {
            const char* uri = uris[i];

            GCancellable* cancel = g_cancellable_new();
            auto cancelTimeout = g_timeout_add(3000, srb::util::wrap_for_once_v<cancellable_cancel>, cancel);

            srb::util::GObjectSPtr<GFile> file(g_file_new_for_uri(uri), srb::util::adopt);
            GError* err = nullptr;
            GFileInputStream* in = g_file_read(file.get(), cancel, &err);
            if (g_cancellable_is_cancelled(cancel)) {
                continue;
            }

            if (err == nullptr) {
                srb::util::GObjectSPtr<GdkPixbuf> pixbuf(
                        gdk_pixbuf_new_from_stream(G_INPUT_STREAM(in), cancel, nullptr), srb::util::adopt);
                if (g_cancellable_is_cancelled(cancel)) {
                    continue;
                }
                g_input_stream_close(G_INPUT_STREAM(in), cancel, nullptr);
                if (g_cancellable_is_cancelled(cancel)) {
                    continue;
                }

                if (pixbuf) {
                    win->hideWelcomeScreen();
                    win->control->clipboardPasteImage(pixbuf.get());
                }
            } else {
                g_error_free(err);
            }

            if (!g_cancellable_is_cancelled(cancel)) {
                g_source_remove(cancelTimeout);
            }
            g_object_unref(cancel);
        }

        gtk_drag_finish(dragContext, true, false, time);

        g_strfreev(uris);
    }

    gtk_drag_finish(dragContext, false, false, time);
}

auto MainWindow::getControl() const -> Control* { return control; }

void MainWindow::updateScrollbarSidebarPosition() {
    // Part 1: keep canvas scrollbars hidden cleanly (mouse wheel, touch & page nav remain active)
    auto hideCanvasScrollbars = [](GtkWidget* sw) {
        if (!sw || !GTK_IS_SCROLLED_WINDOW(sw)) {
            return;
        }
        GtkScrolledWindow* scrolledWindow = GTK_SCROLLED_WINDOW(sw);
        gtk_scrolled_window_set_policy(scrolledWindow, GTK_POLICY_EXTERNAL, GTK_POLICY_EXTERNAL);
        gtk_widget_set_visible(gtk_scrolled_window_get_hscrollbar(scrolledWindow), FALSE);
        gtk_widget_set_visible(gtk_scrolled_window_get_vscrollbar(scrolledWindow), FALSE);
    };
    hideCanvasScrollbars(this->winBoard);
    hideCanvasScrollbars(this->winPdfBoard);

    // Part 2: update sidebar position
    GtkPaned* paned = GTK_PANED(this->panedContainerWidget.get());

    // Allocation is reset when we switch up the contained elements. Fetch the
    // width here in case we need it afterwards.
    int contentWidth = gtk_widget_get_width(this->boxContainerWidget.get());

    bool sidebarRight = control->getSettings()->isSidebarOnRight();
    GtkWidget* sidebarSlot = this->sersifSidebarRevealer ? this->sersifSidebarRevealer : this->sidebarWidget.get();
    if (this->sersifSidebarRevealer) {
        gtk_revealer_set_transition_type(GTK_REVEALER(this->sersifSidebarRevealer),
                                         GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    }
    if (sidebarRight != (gtk_paned_get_child2(paned) == sidebarSlot)) {
        // switch sidebar and main content
        GtkWidget* mainContent = (gtk_widget_get_parent(mainContentWidget.get()) == GTK_WIDGET(paned)) ?
                                         this->mainContentWidget.get() :
                                         nullptr;
#if GTK_MAJOR_VERSION == 3
        if (mainContent) {
            gtk_container_remove(GTK_CONTAINER(paned), sidebarSlot);
            gtk_container_remove(GTK_CONTAINER(paned), mainContent);

            if (sidebarRight) {
                gtk_paned_pack1(paned, mainContent, true, false);
                gtk_paned_pack2(paned, sidebarSlot, false, false);
            } else {
                gtk_paned_pack1(paned, sidebarSlot, false, false);
                gtk_paned_pack2(paned, mainContent, true, false);
            }
        } else {
            gtk_container_remove(GTK_CONTAINER(paned), sidebarSlot);

            if (sidebarRight) {
                gtk_paned_pack2(paned, sidebarSlot, false, false);
            } else {
                gtk_paned_pack1(paned, sidebarSlot, false, false);
            }
        }
#else
        gtk_paned_set_start_child(paned, nullptr);
        gtk_paned_set_end_child(paned, nullptr);
        if (sidebarRight) {
            gtk_paned_set_start_child(paned, mainContent);
            gtk_paned_set_resize_start_child(paned, true);
            gtk_paned_set_shrink_start_child(paned, false);
            gtk_paned_set_end_child(paned, sidebarSlot);
            gtk_paned_set_resize_end_child(paned, false);
            gtk_paned_set_shrink_end_child(paned, false);
        } else {
            gtk_paned_set_end_child(paned, mainContent);
            gtk_paned_set_resize_end_child(paned, true);
            gtk_paned_set_shrink_end_child(paned, false);
            gtk_paned_set_start_child(paned, sidebarSlot);
            gtk_paned_set_resize_start_child(paned, false);
            gtk_paned_set_shrink_start_child(paned, false);
        }
#endif
    }

    if (this->sidebarVisible) {
        updatePanedPosition(contentWidth);
    }
    if (this->control && this->control->getSidebar()) {
        if (GtkWidget* actBar = this->control->getSidebar()->getActivityBar()) {
            if (GtkWidget* parentBox = gtk_widget_get_parent(actBar); GTK_IS_BOX(parentBox)) {
                gtk_box_reorder_child(GTK_BOX(parentBox), actBar, sidebarRight ? -1 : 0);
            }
        }
        this->control->getSidebar()->onSidebarVisibilityChanged(this->sidebarVisible);
    }
}

auto MainWindow::deleteEventCallback(GtkWidget* widget, GdkEvent* event, Control* control) -> bool {
    control->quit();

    return true;
}

void MainWindow::finalizeSidebarHide() {
    if (this->sidebarVisible) {
        return;
    }
    if (gtk_widget_get_parent(mainContentWidget.get()) == panedContainerWidget.get()) {
#if GTK_MAJOR_VERSION == 3
        gtk_container_remove(GTK_CONTAINER(panedContainerWidget.get()), mainContentWidget.get());
#else
        if (control->getSettings()->isSidebarOnRight()) {
            gtk_paned_set_start_child(GTK_PANED(panedContainerWidget.get()), nullptr);
        } else {
            gtk_paned_set_end_child(GTK_PANED(panedContainerWidget.get()), nullptr);
        }
#endif
    }
    if (gtk_widget_get_parent(panedContainerWidget.get()) == boxContainerWidget.get()) {
        gtk_box_remove(GTK_BOX(boxContainerWidget.get()), panedContainerWidget.get());
    }
    if (gtk_widget_get_parent(mainContentWidget.get()) != boxContainerWidget.get()) {
        gtk_box_append(GTK_BOX(boxContainerWidget.get()), mainContentWidget.get());
    }
    gtk_widget_set_visible(sidebarWidget.get(), FALSE);
}

void MainWindow::setSidebarVisible(bool visible) {
    if (!visible && this->sidebarVisible && (this->control->getSidebar() != nullptr)) {
        this->control->getSidebar()->saveSize();
    }

    if (visible != this->sidebarVisible) {
        if (!visible) {
            this->sidebarVisible = false;
            if (this->sersifSidebarRevealer && gtk_widget_get_mapped(this->window)) {
                gtk_revealer_set_reveal_child(GTK_REVEALER(this->sersifSidebarRevealer), FALSE);
            } else {
                if (this->sersifSidebarRevealer) {
                    gtk_revealer_set_reveal_child(GTK_REVEALER(this->sersifSidebarRevealer), FALSE);
                }
                finalizeSidebarHide();
            }
        } else {
            int contentWidth = gtk_widget_get_width(boxContainerWidget.get());

            if (this->sersifSidebarRevealer) {
                gtk_revealer_set_reveal_child(GTK_REVEALER(this->sersifSidebarRevealer), FALSE);
            }

            if (gtk_widget_get_parent(mainContentWidget.get()) == boxContainerWidget.get()) {
                gtk_box_remove(GTK_BOX(boxContainerWidget.get()), mainContentWidget.get());
            }

            if (gtk_widget_get_parent(mainContentWidget.get()) != panedContainerWidget.get()) {
#if GTK_MAJOR_VERSION == 3
                if (control->getSettings()->isSidebarOnRight()) {
                    gtk_paned_pack1(GTK_PANED(panedContainerWidget.get()), mainContentWidget.get(), true, false);
                } else {
                    gtk_paned_pack2(GTK_PANED(panedContainerWidget.get()), mainContentWidget.get(), true, false);
                }
#else
                if (control->getSettings()->isSidebarOnRight()) {
                    gtk_paned_set_start_child(GTK_PANED(panedContainerWidget.get()), mainContentWidget.get());
                } else {
                    gtk_paned_set_end_child(GTK_PANED(panedContainerWidget.get()), mainContentWidget.get());
                }
#endif
            }

            if (gtk_widget_get_parent(panedContainerWidget.get()) != boxContainerWidget.get()) {
                gtk_box_append(GTK_BOX(boxContainerWidget.get()), panedContainerWidget.get());
            }

            this->sidebarVisible = true;
            gtk_widget_set_visible(sidebarWidget.get(), TRUE);
            updatePanedPosition(contentWidth);

            if (this->sersifSidebarRevealer) {
                gtk_widget_show(this->sersifSidebarRevealer);
                if (gtk_widget_get_mapped(this->window)) {
                    g_idle_add(
                            [](gpointer selfPtr) -> gboolean {
                                auto* mw = static_cast<MainWindow*>(selfPtr);
                                if (mw && mw->sidebarVisible && mw->sersifSidebarRevealer) {
                                    gtk_revealer_set_reveal_child(GTK_REVEALER(mw->sersifSidebarRevealer), TRUE);
                                }
                                return G_SOURCE_REMOVE;
                            },
                            this);
                } else {
                    gtk_revealer_set_reveal_child(GTK_REVEALER(this->sersifSidebarRevealer), TRUE);
                }
            }
        }
    } else {
        if (this->sersifSidebarRevealer) {
            gtk_revealer_set_reveal_child(GTK_REVEALER(this->sersifSidebarRevealer), visible ? TRUE : FALSE);
        }
        gtk_widget_set_visible(sidebarWidget.get(), visible);
    }

    if (this->control && this->control->getSidebar()) {
        this->control->getSidebar()->onSidebarVisibilityChanged(this->sidebarVisible);
    }
    if (this->sidebarVisible && this->extensionShapesDrawer) {
        this->extensionShapesDrawer->onMainSidebarShown();
    }
}

/**
 * Invert the position of the paned widget and disconnect from the signal.
 * @param handlerId should be the ID of the signal handler that should be disconnected.
 */
static void invertPanedPosition(GtkWidget* widget, GtkAllocation* allocation, gulong* handlerId) {
    int newDividerPos = allocation->width - gtk_paned_get_position(GTK_PANED(widget));
    gtk_paned_set_position(GTK_PANED(widget), newDividerPos);

    // We only need to switch the position once, so disconnect the signal right away.
    g_signal_handler_disconnect(widget, *handlerId);
}

void MainWindow::updatePanedPosition(int contentWidth) {
    const int sbWidth = std::max(245, this->control->getSettings()->getSidebarWidth());
    if (!this->control->getSettings()->isSidebarOnRight()) {
        // Sidebar is on the left side.
        gtk_paned_set_position(GTK_PANED(this->panedContainerWidget.get()), sbWidth);
    } else {
        // Sidebar is on the right side.
        if (contentWidth > 0) {
            int dividerPos = contentWidth - sbWidth;
            gtk_paned_set_position(GTK_PANED(this->panedContainerWidget.get()), dividerPos);
        } else {
            // Allocation is unkown (window hasn't been shown yet). We have to wait for the signal.
            // Set position as if the sidebar was on the left side, and let the signal handler
            // simply invert the position when the allocation is known.
            gtk_paned_set_position(GTK_PANED(this->panedContainerWidget.get()), sbWidth);
            gulong* signal_id = new gulong{};
            *signal_id = g_signal_connect_data(
                    this->panedContainerWidget.get(), "size-allocate",
                    srb::util::wrap_for_g_callback_v<invertPanedPosition>, signal_id,
                    [](gpointer d, GClosure*) { delete reinterpret_cast<gulong*>(d); }, GConnectFlags(0));
        }
    }
}

static bool toolbarHasRealItems(GtkToolbar* tb) {
    if (!tb) {
        return false;
    }
    const int n = gtk_toolbar_get_n_items(tb);
    for (int i = 0; i < n; ++i) {
        GtkToolItem* item = gtk_toolbar_get_nth_item(tb, i);
        if (item && !GTK_IS_SEPARATOR_TOOL_ITEM(item)) {
            return true;
        }
    }
    return false;
}

void MainWindow::setToolbarVisible(bool visible) {
    Settings* settings = control->getSettings();

    settings->setToolbarVisible(visible);
    for (auto& w: this->toolbarWidgets) {
        gtk_widget_set_visible(w.get(), visible && toolbarHasRealItems(GTK_TOOLBAR(w.get())));
    }
}

void MainWindow::setMenubarVisible(bool visible) {
    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(this->getWindow()), false);
    if (this->sersifMenuBar) {
        gtk_widget_set_visible(this->sersifMenuBar, visible);
    }
}

void MainWindow::setMaximized(bool maximized) { this->maximized = maximized; }

auto MainWindow::isMaximized() const -> bool { return this->maximized; }

auto MainWindow::setFullscreen(bool enabled) const -> void {
    if (this->sersifFsDock) {
        gtk_widget_set_visible(this->sersifFsDock, enabled ? TRUE : FALSE);
    }
    if (enabled) {
        gtk_window_fullscreen(GTK_WINDOW(this->getWindow()));
    } else {
        gtk_window_unfullscreen(GTK_WINDOW(this->getWindow()));
    }
}

auto MainWindow::isDarkTheme() const -> bool { return this->darkMode; }

auto MainWindow::getBoard() const -> BoardView* {
    if (this->activeCanvasIsPdf && this->pdfPanelVisible && this->pdfBoard) {
        return this->pdfBoard.get();
    }
    return this->boardView.get();
}

auto MainWindow::getMainBoard() const -> BoardView* { return this->boardView.get(); }

auto MainWindow::getPdfBoard() const -> BoardView* { return this->pdfBoard.get(); }

auto MainWindow::getBoardFor(const Control* ctrl) const -> BoardView* {
    if (ctrl && this->pdfControl && ctrl == this->pdfControl.get()) {
        return this->pdfBoard.get();
    }
    return this->boardView.get();
}

auto MainWindow::getActiveControl() const -> Control* {
    if (this->activeCanvasIsPdf && this->pdfPanelVisible && this->pdfControl) {
        return this->pdfControl.get();
    }
    return this->control;
}

void MainWindow::setFocusedCanvas(bool isPdf) {
    bool wantPdf = isPdf && this->pdfPanelVisible && this->pdfControl && this->pdfBoard;
    if (wantPdf == this->activeCanvasIsPdf) {
        return;
    }
    this->activeCanvasIsPdf = wantPdf;
    if (auto* activeCtrl = getActiveControl()) {
        if (auto* c = activeCtrl->getCursor()) {
            c->updateCursor();
        }
        activeCtrl->syncActionDatabaseState();
    }
}

void MainWindow::notifySecondaryPageChanged(size_t page, size_t pagecount) {
    if (this->sersifPdfPanel) {
        this->sersifPdfPanel->updatePageInfo(page, pagecount);
    }
}

auto MainWindow::windowMaximizedCallback(GObject* window, GParamSpec*, MainWindow* win) -> void {
    win->setMaximized(gtk_window_is_maximized(GTK_WINDOW(window)));
}

void MainWindow::toolbarSelected(const std::string& id) {
    const auto& toolbars = toolbar->getModel()->getToolbars();
    auto it = std::find_if(toolbars.begin(), toolbars.end(), [&](const auto& d) { return d->getId() == id; });
    if (it == toolbars.end()) {
        it = std::find_if(toolbars.begin(), toolbars.end(), [](const auto& d) { return d->getId() == "Sersif Board"; });
    }
    if (it == toolbars.end() && !toolbars.empty()) {
        it = toolbars.begin();
    }
    toolbarSelected(it == toolbars.end() ? nullptr : it->get());
}

void MainWindow::toolbarSelected(ToolbarData* d) {
    if (!d || this->selectedToolbar == d) {
        return;
    }

    Settings* settings = control->getSettings();
    settings->setSelectedToolbar(d->getId());

    this->clearToolbar();
    this->loadToolbar(d);
}

auto MainWindow::clearToolbar() -> const ToolbarData* {
    if (this->selectedToolbar != nullptr) {
        for (size_t i = 0; i < TOOLBAR_DEFINITIONS_LEN; i++) {
            ToolMenuHandler::unloadToolbar(this->toolbarWidgets[i].get());
        }

        this->toolbar->freeDynamicToolbarItems();
    }
    return std::exchange(this->selectedToolbar, nullptr);
}

void MainWindow::loadToolbar(ToolbarData* d) {
    this->selectedToolbar = d;

    for (size_t i = 0; i < TOOLBAR_DEFINITIONS_LEN; i++) {
        this->toolbar->load(d, this->toolbarWidgets[i].get(), TOOLBAR_DEFINITIONS[i].propName,
                            TOOLBAR_DEFINITIONS[i].horizontal);
    }

    if (control && control->getSettings()) {
        const bool vis = control->getSettings()->isToolbarVisible();
        for (auto& w: this->toolbarWidgets) {
            gtk_widget_set_visible(w.get(), vis && toolbarHasRealItems(GTK_TOOLBAR(w.get())));
        }
    }
    this->floatingToolbox->flagRecalculateSizeRequired();
}

void MainWindow::reloadToolbars() {
    ToolbarData* d = getSelectedToolbar();
    this->clearToolbar();
    this->toolbarSelected(d);
    if (this->control) {
        if (this->toolbar) {
            this->toolbar->updateColorToolItems(this->control->getPalette());
            if (this->control->getSettings() &&
                this->control->getSettings()->getRecolorParameters().recolorizeMainView) {
                this->toolbar->updateColorToolItemsRecoloring(
                        this->control->getSettings()->getRecolorParameters().recolor);
            }
        }
        this->control->toolColorChanged();
        this->control->syncActionDatabaseState();
        if (auto* xv = this->control->getBoardView()) {
            xv->forceUpdatePagenumbers();
        }
        if (auto* lc = this->control->getLayerController()) {
            lc->fireRebuildLayerMenu();
        }
    }
}

auto MainWindow::getSelectedToolbar() const -> ToolbarData* { return this->selectedToolbar; }

auto MainWindow::getToolbarWidgets() const -> const ToolbarWidgetArray& { return toolbarWidgets; }

auto MainWindow::getToolbarName(GtkToolbar* toolbar) const -> const char* {
    for (size_t i = 0; i < TOOLBAR_DEFINITIONS_LEN; i++) {
        if (static_cast<void*>(this->toolbarWidgets[i].get()) == static_cast<void*>(toolbar)) {
            return TOOLBAR_DEFINITIONS[i].propName;
        }
    }

    return "";
}

void MainWindow::setDynamicallyGeneratedSubmenuDisabled(bool disabled) { menubar->setDisabled(disabled); }

void MainWindow::updateToolbarMenu() {
    menubar->getToolbarSelectionSubmenu().update(toolbar.get(), this->selectedToolbar);
}

void MainWindow::createToolbar() {
    toolbarSelected(control->getSettings()->getSelectedToolbar());

    this->control->getScheduler()->unblockRerenderZoom();
}

void MainWindow::updatePageNumbers(size_t page, size_t pagecount, size_t pdfpage) {
    toolbar->setPageInfo(page, pagecount, pdfpage);
}

void MainWindow::setDocumentDisplayTitle(const std::string& docTitle) {
    if (this->sersifDocLabel) {
        gtk_label_set_text(GTK_LABEL(this->sersifDocLabel), docTitle.c_str());
    }
}

void MainWindow::syncSersifDirtyUiState(bool isDirty) {
    const int stateInt = isDirty ? 1 : 0;
    if (this->sersifLastDirtyUiState == stateInt) {
        return;
    }
    this->sersifLastDirtyUiState = stateInt;

    if (this->sersifAutosaveStatusLbl && GTK_IS_LABEL(this->sersifAutosaveStatusLbl)) {
        if (isDirty) {
            gtk_label_set_text(GTK_LABEL(this->sersifAutosaveStatusLbl), _("● Unsaved…"));
            gtk_widget_remove_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-saved");
            gtk_widget_add_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-pending");
        } else {
            gtk_label_set_text(GTK_LABEL(this->sersifAutosaveStatusLbl), _("✓ Auto-save"));
            gtk_widget_remove_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-pending");
            gtk_widget_add_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-saved");
        }
    }

    if (this->sersifActiveTabLabel && GTK_IS_LABEL(this->sersifActiveTabLabel) &&
        !this->sersifActiveTabBaseName.empty()) {
        std::string txt = this->sersifActiveTabBaseName;
        if (isDirty) {
            txt += " •";
        }
        gtk_label_set_text(GTK_LABEL(this->sersifActiveTabLabel), txt.c_str());
    }
}

namespace {
void fitControlToPaneWidth(Control* ctrl) {
    if (!ctrl || !ctrl->getZoomControl() || !ctrl->getSettings()) {
        return;
    }
    auto* zc = ctrl->getZoomControl();
    if (!zc->isZoomPresentationMode() && !ctrl->getSettings()->isShowPairedPages()) {
        if (!zc->isZoomFitMode()) {
            zc->setZoomFitMode(true);
        }
        zc->updateZoomFitValue();
    }
}
}  // namespace

void MainWindow::initSersifStudioChrome() {
    if (this->sersifHeaderBar || !this->window) {
        return;
    }

    GtkWidget* headerBar = gtk_header_bar_new();
    gtk_widget_set_name(headerBar, "sersifHeaderBar");
#ifdef __APPLE__
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(headerBar), FALSE);
#else
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(headerBar), TRUE);
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(headerBar), ":minimize,maximize,close");
#endif
    this->sersifHeaderBar = headerBar;

    // Left: Dynamic theme-colored rounded-square "S" badge + "Sersif Board" title + Menubar
    GtkWidget* brandLeft = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(brandLeft, GTK_ALIGN_CENTER);

    GtkWidget* logoWidget = gtk_label_new("S");
    gtk_widget_set_name(logoWidget, "sersifBrandEmblem");
    gtk_widget_set_size_request(logoWidget, 26, 26);
    gtk_widget_set_valign(logoWidget, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(logoWidget, GTK_ALIGN_CENTER);
    gtk_label_set_xalign(GTK_LABEL(logoWidget), 0.5f);
    gtk_label_set_yalign(GTK_LABEL(logoWidget), 0.5f);
    gtk_box_append(GTK_BOX(brandLeft), logoWidget);

    GtkWidget* appTitle = gtk_label_new("Sersif Board");
    gtk_widget_add_css_class(appTitle, "sersif-brand-title");
    gtk_box_append(GTK_BOX(brandLeft), appTitle);

    gtk_header_bar_pack_start(GTK_HEADER_BAR(headerBar), brandLeft);

    if (GMenuModel* model = this->menubar->getModel()) {
        this->sersifMenuBar = gtk_menu_bar_new_from_model(model);
        gtk_widget_set_name(this->sersifMenuBar, "sersifTopMenubar");
        gtk_widget_set_valign(this->sersifMenuBar, GTK_ALIGN_CENTER);
        gtk_header_bar_pack_start(GTK_HEADER_BAR(headerBar), this->sersifMenuBar);

        GtkWidget* hdrSep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
        gtk_widget_add_css_class(hdrSep, "sersif-hdr-sep");
        gtk_widget_set_valign(hdrSep, GTK_ALIGN_CENTER);
        gtk_widget_set_size_request(hdrSep, 1, 20);
        gtk_header_bar_pack_start(GTK_HEADER_BAR(headerBar), hdrSep);
    }

    // Merge top toolbar (#tbTop1) directly into HeaderBar to keep chrome compact
    if (GtkWidget* tbTop1 = get("tbTop1")) {
        if (GtkWidget* oldParent = gtk_widget_get_parent(tbTop1)) {
            g_object_ref(tbTop1);
            gtk_container_remove(GTK_CONTAINER(oldParent), tbTop1);
            gtk_toolbar_set_show_arrow(GTK_TOOLBAR(tbTop1), TRUE);
            gtk_toolbar_set_icon_size(GTK_TOOLBAR(tbTop1), GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_widget_set_valign(tbTop1, GTK_ALIGN_CENTER);
            gtk_widget_set_hexpand(tbTop1, FALSE);
            gtk_widget_add_css_class(tbTop1, "sersif-header-toolbar");
            gtk_header_bar_pack_start(GTK_HEADER_BAR(headerBar), tbTop1);
            g_object_unref(tbTop1);
        }
    }

    if (GtkWidget* tbBottom1 = get("tbBottom1")) {
        gtk_toolbar_set_icon_size(GTK_TOOLBAR(tbBottom1), GTK_ICON_SIZE_MENU);
    }
    if (GtkWidget* tbBottom2 = get("tbBottom2")) {
        gtk_toolbar_set_icon_size(GTK_TOOLBAR(tbBottom2), GTK_ICON_SIZE_MENU);
    }

    GtkWidget* emptyTitleBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(emptyTitleBox, 0, 0);
    gtk_header_bar_set_title(GTK_HEADER_BAR(headerBar), "");
    gtk_header_bar_set_custom_title(GTK_HEADER_BAR(headerBar), emptyTitleBox);

    // Right: Settings + Export PDF + Side-by-side PDF dock + Region snip tool
    GtkWidget* btnSettings = gtk_button_new();
    gtk_button_set_image(GTK_BUTTON(btnSettings),
                         gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR));
    gtk_button_set_always_show_image(GTK_BUTTON(btnSettings), TRUE);
    gtk_widget_set_can_focus(btnSettings, false);
    gtk_widget_set_tooltip_text(btnSettings, _("Sersif Studio Settings & Themes"));
    gtk_widget_add_css_class(btnSettings, "sersif-hdr-gear-btn");
    g_signal_connect_swapped(btnSettings, "clicked", G_CALLBACK(+[](MainWindow* mw) { mw->showSersifSettingsModal(); }),
                             this);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), btnSettings);

    GtkWidget* btnExport = gtk_button_new_with_label(_("Export PDF"));
    gtk_widget_set_can_focus(btnExport, false);
    gtk_widget_set_tooltip_text(btnExport, _("Export active document to PDF"));
    gtk_actionable_set_action_name(GTK_ACTIONABLE(btnExport), "win.export-as-pdf");
    gtk_widget_add_css_class(btnExport, "sersif-brand-cta");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), btnExport);

    this->sersifPdfToggleBtn = gtk_toggle_button_new_with_label("PDF");
    GtkWidget* pdfToggleIcon = gtk_image_new_from_icon_name("sersif-pdf-doc", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(pdfToggleIcon), 16);
    gtk_button_set_image(GTK_BUTTON(this->sersifPdfToggleBtn), pdfToggleIcon);
    gtk_button_set_always_show_image(GTK_BUTTON(this->sersifPdfToggleBtn), TRUE);
    gtk_widget_set_can_focus(this->sersifPdfToggleBtn, false);
    gtk_widget_set_tooltip_text(this->sersifPdfToggleBtn, _("Open or annotate a PDF side-by-side"));
    gtk_widget_add_css_class(this->sersifPdfToggleBtn, "sersif-pdf-toggle-btn");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), this->sersifPdfToggleBtn);

    // Unified region capture button placed neatly in HeaderBar beside PDF (away from Pen tool)
    this->sersifCaptureBtn = gtk_toggle_button_new();
    GtkWidget* capIcon = gtk_image_new_from_icon_name("sersif-cut", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(capIcon), 16);
    gtk_button_set_image(GTK_BUTTON(this->sersifCaptureBtn), capIcon);
    gtk_button_set_always_show_image(GTK_BUTTON(this->sersifCaptureBtn), TRUE);
    gtk_widget_set_can_focus(this->sersifCaptureBtn, FALSE);
    gtk_widget_add_css_class(this->sersifCaptureBtn, "sersif-pdf-toggle-btn");
    gtk_widget_add_css_class(this->sersifCaptureBtn, "sersif-capture-tool-btn");
    gtk_widget_set_tooltip_text(this->sersifCaptureBtn, _("Snip and move region (Board ↔ PDF)"));
    g_signal_connect(this->sersifCaptureBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer selfPtr) {
                         auto* mw = static_cast<MainWindow*>(selfPtr);
                         if (!mw || mw->sersifSyncingCaptureBtn) {
                             return;
                         }
                         if (gtk_toggle_button_get_active(b)) {
                             mw->initPdfWorkspace();
                             if (mw->sersifPdfPanel) {
                                 mw->sersifPdfPanel->startUnifiedCapture();
                             }
                         } else if (mw->sersifPdfPanel) {
                             mw->sersifPdfPanel->cancelActiveCrop();
                         }
                     }),
                     this);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), this->sersifCaptureBtn);

    auto makeSpotlightIcon = []() -> GtkWidget* {
        GtkWidget* area = gtk_drawing_area_new();
        gtk_widget_set_size_request(area, 16, 16);
        g_signal_connect(area, "draw", G_CALLBACK(+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
                             GdkRGBA fg{};
                             GtkStyleContext* ctx = gtk_widget_get_style_context(w);
                             gtk_style_context_get_color(ctx, gtk_style_context_get_state(ctx), &fg);
                             gdk_cairo_set_source_rgba(cr, &fg);
                             cairo_set_line_width(cr, 1.5);
                             cairo_arc(cr, 8.0, 8.0, 5.5, 0.0, 2.0 * G_PI);
                             cairo_stroke(cr);
                             cairo_arc(cr, 8.0, 8.0, 2.4, 0.0, 2.0 * G_PI);
                             cairo_fill(cr);
                             return TRUE;
                         }),
                         nullptr);
        gtk_widget_show(area);
        return area;
    };

    this->sersifSpotlightBtn = gtk_toggle_button_new();
    gtk_widget_set_name(this->sersifSpotlightBtn, "sersifSpotlightBtn");
    gtk_container_add(GTK_CONTAINER(this->sersifSpotlightBtn), makeSpotlightIcon());
    gtk_widget_set_can_focus(this->sersifSpotlightBtn, FALSE);
    gtk_widget_add_css_class(this->sersifSpotlightBtn, "sersif-pdf-toggle-btn");
    gtk_widget_add_css_class(this->sersifSpotlightBtn, "sersif-spotlight-btn");
    gtk_widget_set_tooltip_text(this->sersifSpotlightBtn, _("Spotlight Mode (F8)"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifSpotlightBtn),
                                 (this->control && this->control->isSpotlightMode()) ? TRUE : FALSE);
    g_signal_connect(this->sersifSpotlightBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer selfPtr) {
                         auto* mw = static_cast<MainWindow*>(selfPtr);
                         if (!mw || mw->sersifSyncingSpotlightBtn) {
                             return;
                         }
                         if (mw->control) {
                             mw->control->setSpotlightMode(gtk_toggle_button_get_active(b) != FALSE);
                         }
                     }),
                     this);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), this->sersifSpotlightBtn);

    this->sersifDocLabel = nullptr;

    // Wrap #tbTop2 in a horizontal row to house the Fullscreen dock (visible only in F11 mode)
    if (GtkWidget* tbTop2 = get("tbTop2")) {
        if (GtkWidget* tbParent = gtk_widget_get_parent(tbTop2)) {
            gint tbPos = 1;
            gtk_container_child_get(GTK_CONTAINER(tbParent), tbTop2, "position", &tbPos, nullptr);

            GtkWidget* top2Row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            gtk_widget_set_name(top2Row, "sersifTop2Row");
            gtk_widget_set_hexpand(top2Row, TRUE);

            g_object_ref(tbTop2);
            gtk_container_remove(GTK_CONTAINER(tbParent), tbTop2);
            gtk_toolbar_set_icon_size(GTK_TOOLBAR(tbTop2), GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_toolbar_set_show_arrow(GTK_TOOLBAR(tbTop2), TRUE);
            gtk_widget_set_hexpand(tbTop2, TRUE);
            gtk_box_pack_start(GTK_BOX(top2Row), tbTop2, TRUE, TRUE, 0);
            g_object_unref(tbTop2);

            GtkWidget* fsDock = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
            gtk_widget_set_name(fsDock, "sersifFsDock");
            gtk_widget_set_valign(fsDock, GTK_ALIGN_CENTER);
            gtk_widget_set_no_show_all(fsDock, TRUE);
            this->sersifFsDock = fsDock;

            auto addFsActionBtn = [fsDock](const char* iconName, const char* tooltip, Action act) {
                GtkWidget* b = gtk_button_new();
                GtkWidget* img = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_LARGE_TOOLBAR);
                gtk_widget_show(img);
                gtk_button_set_image(GTK_BUTTON(b), img);
                gtk_button_set_always_show_image(GTK_BUTTON(b), TRUE);
                gtk_widget_set_can_focus(b, FALSE);
                gtk_widget_set_tooltip_text(b, tooltip);
                gtk_actionable_set_action_name(GTK_ACTIONABLE(b), (std::string("win.") + Action_toString(act)).c_str());
                gtk_widget_add_css_class(b, "sersif-fs-btn");
                gtk_widget_show(b);
                gtk_box_pack_start(GTK_BOX(fsDock), b, FALSE, FALSE, 0);
            };
            auto addFsSep = [fsDock]() {
                GtkWidget* sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
                gtk_widget_add_css_class(sep, "sersif-fs-sep");
                gtk_widget_show(sep);
                gtk_box_pack_start(GTK_BOX(fsDock), sep, FALSE, FALSE, 2);
            };

            addFsActionBtn("srb-document-save", _("Save"), Action::SAVE);
            addFsActionBtn("srb-edit-undo", _("Undo"), Action::UNDO);
            addFsActionBtn("srb-edit-redo", _("Redo"), Action::REDO);
            addFsSep();
            addFsActionBtn("srb-document-export-pdf", _("Export as PDF"), Action::EXPORT_AS_PDF);
            addFsSep();

            GtkWidget* fsSettingsBtn = gtk_button_new();
            GtkWidget* fsGearImg = gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_widget_show(fsGearImg);
            gtk_button_set_image(GTK_BUTTON(fsSettingsBtn), fsGearImg);
            gtk_button_set_always_show_image(GTK_BUTTON(fsSettingsBtn), TRUE);
            gtk_widget_set_can_focus(fsSettingsBtn, FALSE);
            gtk_widget_set_tooltip_text(fsSettingsBtn, _("Sersif Studio Settings & Themes"));
            gtk_widget_add_css_class(fsSettingsBtn, "sersif-fs-btn");
            g_signal_connect_swapped(fsSettingsBtn, "clicked",
                                     G_CALLBACK(+[](MainWindow* mw) { mw->showSersifSettingsModal(); }), this);
            gtk_widget_show(fsSettingsBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsSettingsBtn, FALSE, FALSE, 0);

            GtkWidget* fsPdfBtn = gtk_toggle_button_new_with_label("PDF");
            GtkWidget* fsPdfIcon = gtk_image_new_from_icon_name("sersif-pdf-doc", GTK_ICON_SIZE_MENU);
            gtk_image_set_pixel_size(GTK_IMAGE(fsPdfIcon), 16);
            gtk_widget_show(fsPdfIcon);
            gtk_button_set_image(GTK_BUTTON(fsPdfBtn), fsPdfIcon);
            gtk_button_set_always_show_image(GTK_BUTTON(fsPdfBtn), TRUE);
            gtk_widget_set_can_focus(fsPdfBtn, FALSE);
            gtk_widget_set_tooltip_text(fsPdfBtn, _("Open or annotate a PDF side-by-side"));
            gtk_widget_add_css_class(fsPdfBtn, "sersif-pdf-toggle-btn");
            gtk_widget_show(fsPdfBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsPdfBtn, FALSE, FALSE, 0);
            this->sersifFsPdfBtn = fsPdfBtn;

            g_signal_connect(fsPdfBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* btn, gpointer selfPtr) {
                                 if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                     mw->onPdfDockButtonToggled(btn);
                                 }
                             }),
                             this);

            GtkWidget* fsSpotBtn = gtk_toggle_button_new();
            gtk_container_add(GTK_CONTAINER(fsSpotBtn), makeSpotlightIcon());
            gtk_widget_set_can_focus(fsSpotBtn, FALSE);
            gtk_widget_set_tooltip_text(fsSpotBtn, _("Spotlight Mode (F8)"));
            gtk_widget_add_css_class(fsSpotBtn, "sersif-pdf-toggle-btn");
            gtk_widget_add_css_class(fsSpotBtn, "sersif-spotlight-btn");
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fsSpotBtn),
                                         (this->control && this->control->isSpotlightMode()) ? TRUE : FALSE);
            gtk_widget_show(fsSpotBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsSpotBtn, FALSE, FALSE, 0);
            this->sersifFsSpotlightBtn = fsSpotBtn;
            g_signal_connect(fsSpotBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* btn, gpointer selfPtr) {
                                 auto* mw = static_cast<MainWindow*>(selfPtr);
                                 if (!mw || mw->sersifSyncingSpotlightBtn) {
                                     return;
                                 }
                                 if (mw->control) {
                                     mw->control->setSpotlightMode(gtk_toggle_button_get_active(btn) != FALSE);
                                 }
                             }),
                             this);

            GtkWidget* fsExitBtn = gtk_button_new_with_label(_("Exit"));
            GtkWidget* fsExitImg = gtk_image_new_from_icon_name("srb-fullscreen", GTK_ICON_SIZE_MENU);
            gtk_widget_show(fsExitImg);
            gtk_button_set_image(GTK_BUTTON(fsExitBtn), fsExitImg);
            gtk_button_set_always_show_image(GTK_BUTTON(fsExitBtn), TRUE);
            gtk_widget_set_can_focus(fsExitBtn, FALSE);
            gtk_widget_set_tooltip_text(fsExitBtn, _("Toggle fullscreen"));
            gtk_actionable_set_action_name(GTK_ACTIONABLE(fsExitBtn),
                                           (std::string("win.") + Action_toString(Action::FULLSCREEN)).c_str());
            gtk_widget_add_css_class(fsExitBtn, "sersif-fs-exit-btn");
            gtk_widget_show(fsExitBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsExitBtn, FALSE, FALSE, 0);

            gtk_box_pack_end(GTK_BOX(top2Row), fsDock, FALSE, FALSE, 0);
            gtk_widget_show(top2Row);
            gtk_widget_hide(fsDock);

            gtk_box_pack_start(GTK_BOX(tbParent), top2Row, FALSE, TRUE, 0);
            gtk_box_reorder_child(GTK_BOX(tbParent), top2Row, tbPos);

            // VS Code-style Open Projects Tabs Bar (#sersifProjectTabsBar)
            GtkWidget* projBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            gtk_widget_set_name(projBar, "sersifProjectTabsBar");
            this->sersifProjectTabsBar = projBar;

            GtkWidget* homeBtn = gtk_button_new_with_label("⌂");
            gtk_widget_set_can_focus(homeBtn, FALSE);
            gtk_widget_add_css_class(homeBtn, "sersif-proj-tab-add");
            gtk_widget_set_tooltip_text(homeBtn, _("Welcome Screen / Home"));
            gtk_actionable_set_action_name(GTK_ACTIONABLE(homeBtn), "win.show-home");
            gtk_box_pack_start(GTK_BOX(projBar), homeBtn, FALSE, FALSE, 0);

            GtkWidget* tabSc = gtk_scrolled_window_new();
            gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(tabSc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
            gtk_widget_set_hexpand(tabSc, TRUE);
            gtk_widget_add_css_class(tabSc, "sersif-proj-tabs-scroll");

            GtkWidget* tabList = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            this->sersifProjectTabsList = tabList;
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(tabSc), tabList);
            gtk_box_pack_start(GTK_BOX(projBar), tabSc, TRUE, TRUE, 0);

            GtkWidget* newTabBtn = gtk_button_new_with_label("+");
            gtk_widget_set_can_focus(newTabBtn, FALSE);
            gtk_widget_add_css_class(newTabBtn, "sersif-proj-tab-add");
            gtk_widget_set_tooltip_text(newTabBtn, _("New tab / board (Ctrl+N)"));
            g_signal_connect_swapped(newTabBtn, "clicked", G_CALLBACK(+[](MainWindow* mw) {
                                         if (mw && mw->control) {
                                             mw->control->createNewProjectTab();
                                             mw->showNewBoardHub();
                                         }
                                     }),
                                     this);
            gtk_box_pack_start(GTK_BOX(projBar), newTabBtn, FALSE, FALSE, 0);

            GtkWidget* autoPill = gtk_label_new(_("✓ Auto-save"));
            gtk_widget_add_css_class(autoPill, "sersif-autosave-pill");
            gtk_widget_set_tooltip_text(autoPill, _("Autosave active (every 12 s & on close)"));
            this->sersifAutosaveStatusLbl = autoPill;
            gtk_box_pack_end(GTK_BOX(projBar), autoPill, FALSE, FALSE, 0);

            gtk_widget_show_all(projBar);
            gtk_box_pack_start(GTK_BOX(tbParent), projBar, FALSE, TRUE, 0);
            gtk_box_reorder_child(GTK_BOX(tbParent), projBar, tbPos + 1);

            if (this->control) {
                this->control->setProjectUiRefreshCallback([this]() { this->refreshSersifProjectTabsBar(); });
                this->refreshSersifProjectTabsBar();
            }
        }
    }

    g_signal_connect(this->window, "window-state-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventWindowState* ev, gpointer selfPtr) -> gboolean {
                         auto* mw = static_cast<MainWindow*>(selfPtr);
                         if (mw && mw->sersifFsDock) {
                             const bool isFs = (ev->new_window_state & GDK_WINDOW_STATE_FULLSCREEN) != 0;
                             gtk_widget_set_visible(mw->sersifFsDock, isFs ? TRUE : FALSE);
                         }
                         if (mw && mw->floating3DOverlay) {
                             mw->floating3DOverlay->onMainWindowStateChanged(ev->new_window_state);
                         }
                         return FALSE;
                     }),
                     this);

    g_signal_connect(this->sersifPdfToggleBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* btn, gpointer selfPtr) {
                         if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                             mw->onPdfDockButtonToggled(btn);
                         }
                     }),
                     this);

    gtk_widget_show_all(headerBar);
#ifdef __APPLE__
    if (GtkWidget* mainBox = get("mainBox")) {
        gtk_box_pack_start(GTK_BOX(mainBox), headerBar, FALSE, FALSE, 0);
        gtk_box_reorder_child(GTK_BOX(mainBox), headerBar, 0);
    }
#else
    gtk_window_set_titlebar(GTK_WINDOW(this->window), headerBar);
    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(this->window), FALSE);
#endif

    // VS Code Left Activity Bar docked cleanly outside #sersifSidebarRevealer so it stays always accessible
    if (this->control && this->control->getSidebar() && this->boxContainerWidget) {
        if (GtkWidget* actBar = this->control->getSidebar()->getActivityBar()) {
            if (GtkWidget* containerParent = gtk_widget_get_parent(this->boxContainerWidget.get())) {
                if (!gtk_widget_get_parent(actBar)) {
                    gtk_box_pack_start(GTK_BOX(containerParent), actBar, FALSE, FALSE, 0);
                    gtk_box_reorder_child(GTK_BOX(containerParent), actBar, 0);
                }
                this->control->getSidebar()->onSidebarVisibilityChanged(this->sidebarVisible);
            }
        }
    }

    // Smooth sidebar revealer (#sersifSidebarRevealer)
    if (!this->sersifSidebarRevealer && this->sidebarWidget && this->panedContainerWidget) {
        GtkPaned* paned = GTK_PANED(this->panedContainerWidget.get());
        GtkWidget* sidebar = this->sidebarWidget.get();
        if (gtk_widget_get_parent(sidebar) == GTK_WIDGET(paned)) {
            const bool sidebarRight = this->control->getSettings()->isSidebarOnRight();
            GtkWidget* rev = gtk_revealer_new();
            gtk_widget_set_name(rev, "sersifSidebarRevealer");
            gtk_revealer_set_transition_type(GTK_REVEALER(rev), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
            gtk_revealer_set_transition_duration(GTK_REVEALER(rev), 160);
            gtk_revealer_set_reveal_child(GTK_REVEALER(rev), this->sidebarVisible ? TRUE : FALSE);

            g_object_ref(sidebar);
            gtk_container_remove(GTK_CONTAINER(paned), sidebar);
            gtk_container_add(GTK_CONTAINER(rev), sidebar);
            g_object_unref(sidebar);

            if (sidebarRight) {
                gtk_paned_pack2(paned, rev, FALSE, FALSE);
            } else {
                gtk_paned_pack1(paned, rev, FALSE, FALSE);
            }
            gtk_widget_show(rev);
            this->sersifSidebarRevealer = rev;

            if (this->sidebarVisible) {
                updatePanedPosition(gtk_widget_get_width(this->boxContainerWidget.get()));
            }

            g_signal_connect(rev, "notify::child-revealed",
                             G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer selfPtr) {
                                 auto* mw = static_cast<MainWindow*>(selfPtr);
                                 GtkRevealer* r = GTK_REVEALER(obj);
                                 if (mw && !mw->sidebarVisible && !gtk_revealer_get_reveal_child(r) &&
                                     !gtk_revealer_get_child_revealed(r)) {
                                     mw->finalizeSidebarHide();
                                 }
                             }),
                             this);
        }
    }

    // Wrap main canvas in GtkOverlay (#sersifCanvasOverlay) inside horizontal workspace row
    // [ ExtensionShapesDrawer | sersifCanvasOverlay | Floating3DInspectorPanel ]
    if (this->winBoard && this->mainContentWidget) {
        if (GtkWidget* boxParent = gtk_widget_get_parent(this->winBoard); boxParent && !GTK_IS_OVERLAY(boxParent)) {
            GtkWidget* workspaceRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
            gtk_widget_set_name(workspaceRow, "sersifBoardWorkspaceRow");
            gtk_widget_set_hexpand(workspaceRow, TRUE);
            gtk_widget_set_vexpand(workspaceRow, TRUE);

            GtkWidget* overlay = gtk_overlay_new();
            gtk_widget_set_name(overlay, "sersifCanvasOverlay");
            gtk_widget_set_hexpand(overlay, TRUE);
            gtk_widget_set_vexpand(overlay, TRUE);

            g_object_ref(this->winBoard);
            gtk_container_remove(GTK_CONTAINER(boxParent), this->winBoard);
            gtk_container_add(GTK_CONTAINER(overlay), this->winBoard);
            g_object_unref(this->winBoard);

            gtk_box_pack_start(GTK_BOX(workspaceRow), overlay, TRUE, TRUE, 0);
            gtk_widget_show_all(workspaceRow);
            gtk_box_pack_start(GTK_BOX(boxParent), workspaceRow, TRUE, TRUE, 0);
            this->sersifCanvasOverlay = overlay;
            this->sersifBoardWorkspaceRow = workspaceRow;
        } else if (boxParent && GTK_IS_OVERLAY(boxParent)) {
            this->sersifCanvasOverlay = boxParent;
            this->sersifBoardWorkspaceRow = gtk_widget_get_parent(boxParent);
        }
    }

    if (this->sersifCanvasOverlay && this->boardView && !this->floatingSelectionBar) {
        this->floatingSelectionBar = std::make_unique<FloatingSelectionBar>(
                this, GTK_OVERLAY(this->sersifCanvasOverlay), this->boardView.get());
    }
    if (this->sersifCanvasOverlay && !this->extensionDetailsPage) {
        this->extensionDetailsPage =
                std::make_unique<ExtensionDetailsDialog>(GTK_OVERLAY(this->sersifCanvasOverlay), this->control);
    }
    if (this->sersifCanvasOverlay && !this->newBoardHub) {
        this->newBoardHub = std::make_unique<NewBoardHub>(this, GTK_OVERLAY(this->sersifCanvasOverlay), this->control);
    }
    if (this->sersifCanvasOverlay && !this->welcomeScreen) {
        this->welcomeScreen =
                std::make_unique<WelcomeScreen>(this, GTK_OVERLAY(this->sersifCanvasOverlay), this->control);
    }
    if (this->sersifCanvasOverlay && !this->floating3DOverlay) {
        this->floating3DOverlay =
                std::make_unique<Floating3DOverlayController>(this, this->control, this->sersifCanvasOverlay);
        if (this->newBoardHub) {
            this->floating3DOverlay->attachNewBoardHub(this->newBoardHub->getWidget());
        }
        if (this->welcomeScreen) {
            this->floating3DOverlay->attachWelcomeScreen(this->welcomeScreen->getWidget());
        }
        if (this->sersifBoardWorkspaceRow && GTK_IS_BOX(this->sersifBoardWorkspaceRow)) {
            if (!this->floating3DInspector) {
                this->floating3DInspector =
                        std::make_unique<Floating3DInspectorPanel>(this, this->control, this->floating3DOverlay.get());
            }
            if (!this->extensionShapesDrawer) {
                this->extensionShapesDrawer =
                        std::make_unique<ExtensionShapesDrawer>(this, this->control, this->floating3DOverlay.get());
                gtk_box_pack_start(GTK_BOX(this->sersifBoardWorkspaceRow), this->extensionShapesDrawer->getWidget(),
                                   FALSE, FALSE, 0);
                gtk_box_reorder_child(GTK_BOX(this->sersifBoardWorkspaceRow), this->extensionShapesDrawer->getWidget(),
                                      0);
            }
            if (this->extensionShapesDrawer && this->floating3DInspector) {
                this->extensionShapesDrawer->attachInspectorPanel(this->floating3DInspector.get());
            }
        }
        if (this->control && this->control->getExtensionService()) {
            auto* extSvc = this->control->getExtensionService();
            this->lastRenderedExtensionToolIds.clear();
            for (const auto& t: extSvc->getToolbarToolContributions()) {
                this->lastRenderedExtensionToolIds.push_back(t.canonicalToolId);
            }
            auto aliveToken = this->mainAlive;
            extSvc->setOverlayLaunchCallback([this, aliveToken, ctrl = this->floating3DOverlay.get()](
                                                     const srb::ext::WebviewLaunchRequest& req, std::string* err) {
                if (aliveToken->load()) {
                    this->closeExtensionDetails();
                }
                return ctrl ? ctrl->open(req, err) : false;
            });
            extSvc->setShapesDrawerToggleCallback([this, aliveToken](std::string_view extId) {
                if (!aliveToken->load() || !this->extensionShapesDrawer) {
                    return;
                }
                this->closeExtensionDetails();
                this->extensionShapesDrawer->toggleForExtension(extId);
            });
            extSvc->addChangeListener([this, aliveToken]() {
                struct IdleSync {
                    MainWindow* mw;
                    std::shared_ptr<std::atomic_bool> alive;
                };
                g_idle_add(
                        +[](gpointer d) -> gboolean {
                            std::unique_ptr<IdleSync> s(static_cast<IdleSync*>(d));
                            if (!s->alive || !s->alive->load() || !s->mw) {
                                return G_SOURCE_REMOVE;
                            }
                            auto* svc = s->mw->control ? s->mw->control->getExtensionService() : nullptr;
                            if (s->mw->floating3DOverlay && s->mw->floating3DOverlay->isOpen()) {
                                const auto& activeId = s->mw->floating3DOverlay->getActiveExtensionId();
                                const auto rec =
                                        (svc && !activeId.empty()) ? svc->findExtension(activeId) : std::nullopt;
                                if (!rec || !rec->enabled) {
                                    s->mw->floating3DOverlay->close();
                                } else {
                                    s->mw->floating3DOverlay->syncGeometry();
                                }
                            }
                            if (s->mw->extensionShapesDrawer && s->mw->extensionShapesDrawer->isOpen()) {
                                const auto& drawerExtId = s->mw->extensionShapesDrawer->getActiveExtensionId();
                                const auto rec =
                                        (svc && !drawerExtId.empty()) ? svc->findExtension(drawerExtId) : std::nullopt;
                                if (!rec || !rec->enabled) {
                                    s->mw->extensionShapesDrawer->closeDrawer();
                                } else {
                                    s->mw->extensionShapesDrawer->refreshShapes();
                                }
                            }
                            if (s->mw->extensionDetailsPage && s->mw->extensionDetailsPage->isOpen()) {
                                const std::string detailsExtId = s->mw->extensionDetailsPage->getActiveExtensionId();
                                const auto rec = (svc && !detailsExtId.empty()) ? svc->findExtension(detailsExtId) :
                                                                                  std::nullopt;
                                s->mw->extensionDetailsPage->refreshFromExternalInstalled(rec);
                            }
                            if (svc) {
                                std::vector<std::string> nextToolIds;
                                for (const auto& t: svc->getToolbarToolContributions()) {
                                    nextToolIds.push_back(t.canonicalToolId);
                                }
                                if (nextToolIds != s->mw->lastRenderedExtensionToolIds) {
                                    s->mw->lastRenderedExtensionToolIds = std::move(nextToolIds);
                                    s->mw->reloadToolbars();
                                }
                            }
                            return G_SOURCE_REMOVE;
                        },
                        new IdleSync{this, aliveToken});
            });
        }
    }

    applySersifTheme(this->control->getSettings()->getSersifTheme(), false);
}

void MainWindow::showNewBoardHub() {
    this->hideWelcomeScreen();
    this->closeExtensionDetails();
    if (this->newBoardHub) {
        this->newBoardHub->show();
    }
}

void MainWindow::hideNewBoardHub() {
    if (this->newBoardHub) {
        this->newBoardHub->hide();
    }
}

void MainWindow::showWelcomeScreen() {
    this->hideNewBoardHub();
    this->closeExtensionDetails();
    if (this->welcomeScreen) {
        this->welcomeScreen->show();
    }
}

void MainWindow::hideWelcomeScreen() {
    if (this->welcomeScreen) {
        this->welcomeScreen->hide();
    }
}

void MainWindow::refreshWelcomeScreen() {
    if (this->welcomeScreen && this->welcomeScreen->isVisible()) {
        this->welcomeScreen->refresh();
    }
}

void MainWindow::showWelcomeStatusNotice(const std::string& message) {
    if (this->welcomeScreen) {
        this->welcomeScreen->showStatusNotice(message);
    }
}

bool MainWindow::isWelcomeScreenVisible() const {
    return this->welcomeScreen && this->welcomeScreen->isVisible();
}

void MainWindow::openExtensionDetails(ExtensionDetailsContext ctx) {
    if (this->extensionShapesDrawer && this->extensionShapesDrawer->isOpen()) {
        this->extensionShapesDrawer->closeDrawer();
    }
    this->hideWelcomeScreen();
    this->hideNewBoardHub();
    if (!this->extensionDetailsPage && this->sersifCanvasOverlay) {
        this->extensionDetailsPage =
                std::make_unique<ExtensionDetailsDialog>(GTK_OVERLAY(this->sersifCanvasOverlay), this->control);
    }
    if (this->extensionDetailsPage) {
        this->extensionDetailsPage->open(std::move(ctx));
    }
}

void MainWindow::closeExtensionDetails() {
    if (this->extensionDetailsPage && this->extensionDetailsPage->isOpen()) {
        this->extensionDetailsPage->close();
    }
}

bool MainWindow::isExtensionDetailsOpen() const {
    return this->extensionDetailsPage && this->extensionDetailsPage->isOpen();
}

void MainWindow::syncExtensionDetailsIfOpen(std::string_view extId,
                                            std::optional<srb::ext::InstalledExtensionRecord> installed,
                                            std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry) {
    if (this->extensionDetailsPage && this->extensionDetailsPage->isOpen() &&
        this->extensionDetailsPage->getActiveExtensionId() == extId) {
        this->extensionDetailsPage->refreshFromExternalState(std::move(installed), std::move(catalogEntry));
    }
}

void MainWindow::syncSpotlightButtonState(bool active) {
    if (this->sersifSyncingSpotlightBtn) {
        return;
    }
    this->sersifSyncingSpotlightBtn = true;
    if (this->sersifSpotlightBtn && GTK_IS_TOGGLE_BUTTON(this->sersifSpotlightBtn)) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifSpotlightBtn), active ? TRUE : FALSE);
    }
    if (this->sersifFsSpotlightBtn && GTK_IS_TOGGLE_BUTTON(this->sersifFsSpotlightBtn)) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifFsSpotlightBtn), active ? TRUE : FALSE);
    }
    this->sersifSyncingSpotlightBtn = false;
}

namespace {
struct SersifThemePalette {
    const char* id;
    const char* bg;
    const char* headerBg;
    const char* surface;
    const char* surfaceAlt;
    const char* pillWell;
    const char* border;
    const char* text;
    const char* mutedText;
    const char* accent;
    const char* accentHover;
    const char* accentText;
    const char* activeToolBg;
    const char* activeToolBorder;
    const char* activeRingOuter;
    const char* activeRingInner;
    const char* badgeBg;
    const char* hoverBg;
    const char* inputBg;
    const char* menuHoverBg;
    const char* menuHoverText;
    const char* switchOff;
    const char* canvasSurroundBgCss;
    uint32_t canvasSurroundBgHex;
    uint32_t selectionBorderHex;
    bool isLight;
};

const SersifThemePalette& getSersifThemePalette(const std::string& rawThemeId) {
    static constexpr SersifThemePalette PALETTE_ECLIPSE{
            "eclipse", "#141C29", "#151F2B", "#182231", "#111824", "#0F1622", "#2A374B", "#F1F5F9", "#94A3B8",
            "#0189F9", "#249CFF", "#FFFFFF", "#0082FE", "#38BDF8", "#FFFFFF", "#0189F9", "#0E8BF4", "#243144",
            "#101722", "#0B4B82", "#FFFFFF", "#334155", "#141C29", 0x141C29U, 0x0189F9U, false};
    static constexpr SersifThemePalette PALETTE_LIGHT{
            "light",   "#F5F8FD", "#FAFBFD", "#FFFFFF", "#EEF4FB", "#E8F0FA", "#D3DFEC", "#1E293B", "#64748B",
            "#038AFF", "#0073DC", "#FFFFFF", "#D7EEFE", "#038AFF", "#038AFF", "#FFFFFF", "#038AFF", "#E3EDF8",
            "#FFFFFF", "#DCECFB", "#005EA8", "#CBD5E1", "#EEF4FB", 0xEEF4FBU, 0x038AFFU, true};
    static constexpr SersifThemePalette PALETTE_OCEAN{
            "ocean",   "#023F6B", "#024570", "#044C7A", "#01355A", "#013152", "#1B6799", "#F8FAFC", "#BAE6FD",
            "#0098F8", "#22ADFF", "#FFFFFF", "#008EFE", "#56C2FF", "#FFFFFF", "#0098F8", "#0F8BD3", "#0B5B8F",
            "#013254", "#0078C8", "#FFFFFF", "#1D6799", "#02375E", 0x02375EU, 0x0098F8U, false};
    static constexpr SersifThemePalette PALETTE_FOREST{
            "forest",  "#003A21", "#034D2A", "#064E2D", "#02321C", "#012B18", "#186B45", "#F0FDF4", "#A7F3D0",
            "#04AF49", "#16C95E", "#FFFFFF", "#08BC58", "#34D399", "#FFFFFF", "#04AF49", "#10B954", "#0D613B",
            "#012F1A", "#058A3D", "#FFFFFF", "#1E6B47", "#02321C", 0x02321CU, 0x04AF49U, false};
    static constexpr SersifThemePalette PALETTE_SAND{
            "sand",    "#FAF0E4", "#FDF3E9", "#FFF7EE", "#F4E7D7", "#EFE0CE", "#DCC5AC", "#3B2412", "#7C5E44",
            "#A1642D", "#B87639", "#FFFFFF", "#F5D6AC", "#A1642D", "#78350F", "#FFFFFF", "#A1642D", "#EFE0CE",
            "#FFFFFF", "#F3DEC5", "#3B2412", "#D5BD9F", "#F4E7D7", 0xF4E7D7U, 0xA1642DU, true};
    static constexpr SersifThemePalette PALETTE_LAVENDER{
            "lavender", "#EDE5FD", "#EEE4FC", "#F5EEFF", "#E4D7FB", "#DFCFF9", "#C7B1EE", "#2E1A47", "#6D5494",
            "#7856E0",  "#8A6AE8", "#FFFFFF", "#D8B4FE", "#7856E0", "#5B21B6", "#FFFFFF", "#7856E0", "#E1D1FA",
            "#FFFFFF",  "#DDD0FA", "#4C1D95", "#C7B1EE", "#E5D9FB", 0xE5D9FBU, 0x7856E0U, true};

    const std::string id = normalizeSersifTheme(rawThemeId);
    if (id == "light") {
        return PALETTE_LIGHT;
    }
    if (id == "ocean") {
        return PALETTE_OCEAN;
    }
    if (id == "forest") {
        return PALETTE_FOREST;
    }
    if (id == "sand") {
        return PALETTE_SAND;
    }
    if (id == "lavender") {
        return PALETTE_LAVENDER;
    }
    return PALETTE_ECLIPSE;
}
}  // namespace

void MainWindow::applySersifTheme(const std::string& rawThemeId, bool updateCanvasBg) {
    if (!this->window || !this->control) {
        return;
    }
    const std::string themeId = normalizeSersifTheme(rawThemeId);
    const auto& pal = getSersifThemePalette(themeId);

    Settings* settings = this->control->getSettings();
    settings->setSersifTheme(themeId);

    GtkStyleContext* ctx = gtk_widget_get_style_context(GTK_WIDGET(this->window));
    for (const char* cls:
         {"sersif-theme-eclipse", "sersif-theme-light", "sersif-theme-ocean", "sersif-theme-forest",
          "sersif-theme-sand", "sersif-theme-lavender", "sersif-theme-dark", "sersif-is-dark", "sersif-is-light"}) {
        gtk_style_context_remove_class(ctx, cls);
    }
    gtk_style_context_add_class(ctx, ("sersif-theme-" + themeId).c_str());
    gtk_style_context_add_class(ctx, pal.isLight ? "sersif-is-light" : "sersif-is-dark");

    const Color bgCol{pal.canvasSurroundBgHex};
    const Color selCol{pal.selectionBorderHex};

    auto isThemeDefaultBg = [](uint32_t c) {
        const uint32_t rgb = c & 0x00FFFFFFU;
        return rgb == 0x22050eU || rgb == 0x031820U || rgb == 0x140529U || rgb == 0x180d03U || rgb == 0xeef1f5U ||
               rgb == 0x0d1117U || rgb == 0x1e1e1eU || rgb == 0xf3f3f3U || rgb == 0x141C29U || rgb == 0xEEF4FBU ||
               rgb == 0x02375EU || rgb == 0x02321CU || rgb == 0xF4E7D7U || rgb == 0xE5D9FBU;
    };
    auto isThemeDefaultBorder = [](uint32_t c) {
        const uint32_t rgb = c & 0x00FFFFFFU;
        return rgb == 0xbe123cU || rgb == 0x0891b2U || rgb == 0x7c3aedU || rgb == 0xd97706U || rgb == 0x2563ebU ||
               rgb == 0x38bdf8U || rgb == 0x007accU || rgb == 0xFF0000U || rgb == 0x0189F9U || rgb == 0x038AFFU ||
               rgb == 0x0098F8U || rgb == 0x04AF49U || rgb == 0xA1642DU || rgb == 0x7856E0U;
    };

    if (updateCanvasBg) {
        settings->setBackgroundColor(bgCol);
        settings->setBorderColor(selCol);
        updateColorscheme();
        reloadToolbars();
        if (this->control->getSidebar()) {
            this->control->getSidebar()->layout();
        }
        if (this->winBoard) {
            gtk_widget_queue_draw(this->winBoard);
        }
        if (this->winPdfBoard) {
            gtk_widget_queue_draw(this->winPdfBoard);
        }
        gtk_widget_queue_draw(this->window);
    } else {
        if (isThemeDefaultBg(uint32_t(settings->getBackgroundColor()))) {
            settings->setBackgroundColor(bgCol);
        }
        if (isThemeDefaultBorder(uint32_t(settings->getBorderColor()))) {
            settings->setBorderColor(selCol);
        }
        updateColorscheme();
    }

    applySersifGlobalThemeCss(themeId);
    if (this->floatingSelectionBar) {
        this->floatingSelectionBar->updateTheme(pal.isLight);
    }
    if (this->extensionShapesDrawer) {
        this->extensionShapesDrawer->updateTheme(pal.isLight);
    }
    if (this->floating3DInspector) {
        this->floating3DInspector->updateTheme(pal.isLight);
    }
    if (this->extensionDetailsPage) {
        this->extensionDetailsPage->updateTheme();
    }
    if (this->floating3DOverlay) {
        srb::webview::WebViewThemeVars tv;
        tv.bg = pal.bg;
        tv.surface = pal.surface;
        tv.text = pal.text;
        tv.accent = pal.accent;
        tv.border = pal.border;
        tv.isLight = pal.isLight;
        this->floating3DOverlay->updateTheme(tv);
    }
}

void MainWindow::applySersifIconPack(const std::string& rawPackId) {
    if (!this->control || !this->control->getSettings()) {
        return;
    }
    this->control->getSettings()->setSersifIconPack(normalizeSersifIconPack(rawPackId));
    updateColorscheme();
    reloadToolbars();
    if (this->window) {
        gtk_widget_queue_draw(this->window);
    }
}

void MainWindow::applySersifGlobalThemeCss(const std::string& rawThemeId) {
    const std::string normalizedId = normalizeSersifTheme(rawThemeId);
    if (this->sersifGlobalThemeProvider != nullptr && this->lastAppliedThemeCssId == normalizedId) {
        return;
    }
    const auto& p = getSersifThemePalette(normalizedId);
    const char* wellBorder = p.isLight ? "rgba(15, 23, 42, 0.12)" : "rgba(255, 255, 255, 0.13)";
    const char* colorHoverBg = p.isLight ? "rgba(15, 23, 42, 0.06)" : "rgba(255, 255, 255, 0.08)";
    const std::string ringShadow =
            p.isLight ? "0 0 0 2px #FFFFFF, 0 2px 5px rgba(15, 23, 42, 0.18)" : (std::string("0 0 0 2px ") + p.accent);

    std::string css;
    css.reserve(16384);

    // 1. Base & Statusbar
    css += std::string(
                   "window#mainWindow, #mainBox, #mainContainerBox, #mainContentContainer, #statusbar, #statusbar1 { "
                   "background-color: ") +
           p.bg + "; background-image: none; color: " + p.text + "; }\n";
    css += std::string("#lbState { color: ") + p.mutedText + "; }\n";
    css += "button, toolbutton, togglebutton, menubutton, button:focus, toolbutton:focus, togglebutton:focus, "
           "menubutton:focus { outline-style: none; outline-width: 0px; }\n";

    // 2. HeaderBar & Brand Emblem
    css += std::string("headerbar#sersifHeaderBar { background-color: ") + p.headerBg +
           "; background-image: none; border-bottom: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += "headerbar#sersifHeaderBar button, headerbar#sersifHeaderBar togglebutton, headerbar#sersifHeaderBar "
           "toolbar, "
           "headerbar#sersifHeaderBar toolbutton, headerbar#sersifHeaderBar menuitem, "
           "headerbar#sersifHeaderBar .sersif-pdf-toggle-btn, headerbar#sersifHeaderBar .sersif-brand-cta, "
           "headerbar#sersifHeaderBar .sersif-hdr-gear-btn { -GtkWidget-window-dragging: false; }\n";
    css += "headerbar#sersifHeaderBar #sersifTopMenubar, #sersifTopMenubar { background-color: transparent; "
           "background-image: none; border: none; box-shadow: none; }\n";
    css += std::string("#sersifTopMenubar > menuitem { color: ") + p.text + "; }\n";
    css += "#sersifTopMenubar > menuitem label { color: inherit; }\n";
    css += std::string("#sersifTopMenubar > menuitem:hover, #sersifTopMenubar > menuitem:active { background-color: ") +
           p.hoverBg + "; color: " + p.text + "; }\n";
    css += std::string("#sersifBrandEmblem { background-color: ") + p.badgeBg +
           "; background-image: none; color: #ffffff; border-radius: 8px; min-width: 26px; min-height: 26px; "
           "font-weight: 800; font-size: 16px; padding: 0px; "
           "box-shadow: 0 1px 3px rgba(0, 0, 0, 0.22), inset 0 1px 0 rgba(255, 255, 255, 0.25); }\n";
    css += std::string(".sersif-brand-title { color: ") + p.text + "; }\n";
    css += std::string(".sersif-hdr-sep { background-color: ") + p.border + "; min-width: 1px; margin: 6px 6px; }\n";
    css += std::string(".sersif-brand-cta { background-color: ") + p.accent +
           "; background-image: none; border: 1px solid " + p.accent +
           "; border-radius: 8px; padding: 4px 14px; color: " + p.accentText +
           "; box-shadow: 0 1px 3px rgba(0, 0, 0, 0.18), inset 0 1px 0 rgba(255, 255, 255, 0.22); }\n";
    css += std::string(".sersif-brand-cta:hover { background-color: ") + p.accentHover +
           "; border-color: " + p.accentHover + "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-pdf-toggle-btn, headerbar#sersifHeaderBar button.sersif-capture-tool-btn { "
                       "background-color: ") +
           p.surface + "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 8px; color: " + p.text + "; }\n";
    css += std::string(".sersif-pdf-toggle-btn:hover, headerbar#sersifHeaderBar button.sersif-capture-tool-btn:hover { "
                       "background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-pdf-toggle-btn:checked, headerbar#sersifHeaderBar "
                       "button.sersif-capture-tool-btn:checked { background-color: ") +
           p.accent + "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-hdr-gear-btn { background-color: transparent; background-image: none; border-color: "
                       "transparent; color: ") +
           p.mutedText + "; }\n";
    css += std::string(".sersif-hdr-gear-btn:hover { background-color: ") + p.hoverBg + "; border-color: " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string("headerbar#sersifHeaderBar button.titlebutton { color: ") + p.text +
           "; background-color: transparent; }\n";
    css += std::string("headerbar#sersifHeaderBar button.titlebutton:hover { background-color: ") + p.hoverBg +
           "; color: " + p.text + "; }\n";
    css += "headerbar#sersifHeaderBar button.titlebutton.close:hover { background-color: #c72e2e; color: #ffffff; }\n";
    css += std::string(
                   "headerbar#sersifHeaderBar #tbTop1.sersif-header-toolbar, #tbTop1.sersif-header-toolbar { "
                   "background-color: transparent; background-image: none; border: none; box-shadow: none; color: ") +
           p.text + "; }\n";
    css += "headerbar#sersifHeaderBar #tbTop1.sersif-header-toolbar button { border-radius: 7px; }\n";
    css += "headerbar#sersifHeaderBar #tbTop1.sersif-header-toolbar button:disabled { opacity: 0.55; }\n";
    css += std::string("headerbar#sersifHeaderBar #tbTop1.sersif-header-toolbar separator { background-color: ") +
           p.border + "; }\n";

    // 3. Top, Side, Bottom & Fullscreen Toolbars
    css += std::string("#tbTop1 { background-color: ") + p.surface +
           "; background-image: none; border-top: 1px solid " + p.border + "; border-bottom: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string("#tbTop2 { background-color: ") + p.surface +
           "; background-image: none; border-top: 1px solid " + p.border + "; border-bottom: 1px solid " + p.border +
           "; padding: 5px 12px; min-height: 40px; color: " + p.text + "; }\n";
    css += std::string("#tbTop2 separator { background-color: ") + p.border + "; min-width: 1px; margin: 7px 6px; }\n";
    css += std::string("#tbBottom1, #tbBottom2 { background-color: ") + p.surfaceAlt +
           "; background-image: none; border-top: 1px solid " + p.border +
           "; border-bottom: none; padding: 4px 10px; "
           "min-height: 34px; color: " +
           p.text + "; }\n";
    css += std::string("#tbLeft1, #tbLeft2, #tbRight1, #tbRight2 { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("toolbar label, #tbTop1 label, #tbTop2 label, #tbBottom1 label, #tbBottom2 label, #tbTop1 "
                       "fontbutton label { color: ") +
           p.text + "; }\n";
    css += std::string("#tbTop1 fontbutton { background-color: ") + p.inputBg +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("toolbar button, #tbBottom1 button, #tbBottom2 button { color: ") + p.text + "; }\n";
    css += "#tbBottom1 button, #tbBottom2 button { border-radius: 8px; }\n";
    css += std::string("toolbar button:hover, #tbBottom1 button:hover, #tbBottom2 button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("toolbar button:checked, togglebutton:checked, #tbBottom1 button:checked, #tbBottom2 "
                       "button:checked { "
                       "background-color: ") +
           p.activeToolBg + "; background-image: none; border: 1px solid " + p.activeToolBorder + "; color: " + p.text +
           "; }\n";
    css += std::string("toolbar separator { background-color: ") + p.border + "; }\n";
    css += std::string("#sersifFsDock { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-fs-btn { background-color: transparent; color: ") + p.text +
           "; border-color: transparent; }\n";
    css += std::string(".sersif-fs-btn:hover { background-color: ") + p.hoverBg + "; border-color: " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string(".sersif-fs-sep { background-color: ") + p.border + "; }\n";
    css += std::string(".sersif-fs-exit-btn { background-color: ") + p.accent +
           "; background-image: none; border: 1px solid " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-fs-exit-btn:hover { background-color: ") + p.accentHover +
           "; border-color: " + p.accentHover + "; }\n";
    css += std::string("#tbBottom1 spinbutton { background-color: ") + p.inputBg +
           "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 8px; min-height: 26px; color: " + p.text + "; }\n";
    css += std::string("#tbBottom1 spinbutton entry { background-color: transparent; color: ") + p.text + "; }\n";
    css += std::string("#tbBottom1 spinbutton button { color: ") + p.text + "; border-radius: 6px; }\n";
    css += std::string("#tbBottom1 combobox button, #tbBottom1 combobox cellview, "
                       "#tbBottom1 button.toggle, #tbBottom1 menubutton, #tbBottom1 menubutton > button { "
                       "background-color: ") +
           p.inputBg + "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 8px; color: " + p.text + "; }\n";
    css += std::string("#tbBottom1 combobox button:hover, #tbBottom1 button.toggle:hover, "
                       "#tbBottom1 menubutton:hover, #tbBottom1 menubutton > button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string(
                   "#tbBottom1 button.toggle:checked, #tbBottom1 menubutton:checked > button { background-color: ") +
           p.activeToolBg + "; border-color: " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += "#tbBottom1 scale { min-width: 96px; }\n";
    css += std::string("#tbBottom1 scale trough { background-color: ") + p.switchOff + "; }\n";
    css += std::string("#tbBottom1 scale highlight { background-color: ") + p.accent + "; background-image: none; }\n";
    css += std::string("#tbBottom1 scale slider { background-color: #ffffff; border: 2px solid ") + p.accent +
           "; min-width: 14px; min-height: 14px; border-radius: 999px; }\n";

    // 4. Creative Toolbar Pill Wells (M1 + M4 Contract — toolbutton & toolitem)
    css += std::string("#tbTop2 .sersif-tool-well-item { background-color: ") + p.pillWell +
           "; background-image: none; border-top: 1px solid " + wellBorder + "; border-bottom: 1px solid " +
           wellBorder + "; margin: 2px 0px; padding: 3px 2px; box-shadow: none; }\n";
    css += std::string("#tbTop2 .sersif-tool-well-first { border-left: 1px solid ") + wellBorder +
           "; border-top-left-radius: 12px; border-bottom-left-radius: 12px; padding-left: 6px; margin-left: 3px; }\n";
    css += "#tbTop2 .sersif-tool-well-mid { border-left: none; border-right: none; }\n";
    css += std::string("#tbTop2 .sersif-tool-well-last { border-right: 1px solid ") + wellBorder +
           "; border-top-right-radius: 12px; border-bottom-right-radius: 12px; padding-right: 6px; margin-right: 3px; "
           "}\n";
    css += "#tbTop2 .sersif-tool-well-item button, #tbTop2 button { border-radius: 9px; }\n";
    css += "#tbTop2 menubutton, #tbTop2 button.sersif-modal-trigger-arrow { border-radius: 9px; min-width: 14px; "
           "padding: 2px 3px; }\n";
    css += std::string("#tbTop2 button:checked { background-color: ") + p.activeToolBg +
           "; background-image: none; border: 1px solid " + p.activeToolBorder +
           "; border-radius: 9px; color: " + p.text + "; box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.22); }\n";

    // 5. Color Palette Capsule & Active Selection Ring (M1 + M3 Contract)
    css += std::string("#tbTop2 .sersif-color-toolitem { background-color: ") + p.pillWell +
           "; background-image: none; border-top: 1px solid " + wellBorder + "; border-bottom: 1px solid " +
           wellBorder + "; margin: 2px 0px; padding: 4px 2px; box-shadow: none; }\n";
    css += std::string("#tbTop2 .sersif-color-pill-first { border-left: 1px solid ") + wellBorder +
           "; border-top-left-radius: 14px; border-bottom-left-radius: 14px; padding-left: 10px; margin-left: 4px; }\n";
    css += "#tbTop2 .sersif-color-pill-mid { border-left: none; border-right: none; }\n";
    css += std::string("#tbTop2 .sersif-color-pill-last { border-right: 1px solid ") + wellBorder +
           "; border-top-right-radius: 14px; border-bottom-right-radius: 14px; padding-right: 10px; margin-right: 4px; "
           "}\n";
    css += "#tbTop2 button.sersif-color-btn, toolbar button.sersif-color-btn { border-radius: 999px; padding: 2px; "
           "margin: 1px 3px; min-width: 26px; min-height: 26px; border: 2px solid transparent; background-color: "
           "transparent; background-image: none; box-shadow: none; outline-style: none; outline-width: 0px; }\n";
    css += std::string("#tbTop2 button.sersif-color-btn:hover, toolbar button.sersif-color-btn:hover { "
                       "background-color: ") +
           colorHoverBg + "; border: 2px solid " + p.mutedText + "; border-radius: 999px; }\n";
    css += std::string("#tbTop2 button.sersif-color-btn:checked, toolbar button.sersif-color-btn:checked { "
                       "background-color: ") +
           p.pillWell + "; border: 2.5px solid " + p.activeRingOuter + "; box-shadow: " + ringShadow +
           "; border-radius: 999px; }\n";
    css += "#tbTop2 button.sersif-color-picker-btn, toolbar button.sersif-color-picker-btn { border-radius: 999px; "
           "padding: 2px; margin: 1px 1px 1px 4px; min-width: 26px; min-height: 26px; border: 1px solid transparent; "
           "background-color: transparent; background-image: none; box-shadow: none; outline-style: none; "
           "outline-width: 0px; }\n";
    css += std::string("#tbTop2 button.sersif-color-picker-btn:hover, toolbar button.sersif-color-picker-btn:hover { "
                       "background-color: ") +
           colorHoverBg + "; border-color: " + p.accent + "; border-radius: 999px; }\n";

    // 6. Project Tabs
    css += std::string("#sersifProjectTabsBar { background-color: ") + p.surfaceAlt + "; border-top: 1px solid " +
           p.border + "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string(".sersif-proj-tab { border-right: 1px solid ") + p.border + "; }\n";
    css += std::string(".sersif-proj-tab:hover { background-color: ") + p.hoverBg + "; }\n";
    css += std::string(".sersif-proj-tab-active { background-color: ") + p.surface + "; border-top: 2px solid " +
           p.accent + "; }\n";
    css += std::string(".sersif-proj-tab-btn, .sersif-proj-tab-close, .sersif-proj-tab-add { color: ") + p.mutedText +
           "; }\n";
    css += std::string(".sersif-proj-tab-active .sersif-proj-tab-btn { color: ") + p.text + "; }\n";
    css += std::string(".sersif-proj-tab-close:hover, .sersif-proj-tab-add:hover { background-color: ") + p.hoverBg +
           "; color: " + p.text + "; }\n";
    css += std::string(".sersif-autosave-pill { background-color: ") +
           (p.isLight ? "#ecfdf5" : "rgba(16, 185, 129, 0.16)") + "; color: " + (p.isLight ? "#047857" : "#6ee7b7") +
           "; }\n";
    css += std::string(".sersif-autosave-pending { background-color: ") +
           (p.isLight ? "#fffbeb" : "rgba(245, 158, 11, 0.18)") + "; color: " + (p.isLight ? "#b45309" : "#fcd34d") +
           "; }\n";

    // 7. ActivityBar & Sidebar
    css += std::string("#sersifActivityBar { background-color: ") + p.surfaceAlt + "; border-right: 1px solid " +
           p.border + "; }\n";
    css += std::string(".sersif-act-btn:hover { background-color: ") + p.hoverBg + "; }\n";
    css += std::string(".sersif-act-btn:checked { border-left: 3px solid ") + p.accent +
           "; background-color: " + p.hoverBg + "; }\n";
    css += std::string("window#mainWindow #sidebar, #sidebar { background-color: ") + p.surfaceAlt +
           "; background-image: none; border-right: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sidebar label { color: ") + p.text + "; }\n";
    css += std::string("#sidebar .sersif-sidebar-top-row { border-bottom-color: ") + p.border + "; }\n";
    css += "#sersifVsSidebarRoot { background-color: transparent; }\n";
    css += std::string("#sidebar .sersif-vs-view-title, #sidebar .sersif-vs-chevron, #sidebar .sersif-vs-acc-title { "
                       "color: ") +
           p.text + "; }\n";
    css += ".sersif-vs-acc-hdr { background-color: transparent; }\n";
    css += std::string(".sersif-vs-acc-toggle:hover { background-color: ") + p.hoverBg + "; }\n";
    css += std::string(".sersif-vs-ico-btn { color: ") + p.mutedText + "; }\n";
    css += std::string(".sersif-vs-ico-btn:hover { background-color: ") + p.hoverBg + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-vs-tree { background-color: transparent; color: ") + p.text + "; }\n";
    css += std::string(".sersif-vs-tree:hover { background-color: ") + p.hoverBg + "; }\n";
    css += std::string(".sersif-vs-tree:selected { background-color: ") + p.menuHoverBg +
           "; color: " + p.menuHoverText + "; }\n";
    css += std::string(".sersif-vs-inline-row { background-color: ") + p.surface + "; }\n";
    css += std::string(".sersif-vs-inline-prefix { color: ") + p.mutedText + "; }\n";
    css += std::string("entry.sersif-vs-inline-entry { background-color: ") + p.inputBg + "; color: " + p.text +
           "; caret-color: " + p.text + "; border: 1px solid " + p.accent + "; }\n";
    css += std::string("#sidebarContents button { color: ") + p.text + "; }\n";
    css += std::string("#sidebarContents button:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; }\n";
    css += std::string("#sidebar #bxSidebarTopActions button, #sidebar #bxSidebarTopActions "
                       "button.sersif-sidebar-tab-btn, #sidebar #buttonCloseSidebar { "
                       "background-color: ") +
           p.surface + "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sidebar #bxSidebarTopActions button:hover, #sidebar #bxSidebarTopActions "
                       "button.sersif-sidebar-tab-btn:hover, #sidebar #buttonCloseSidebar:hover { "
                       "background-color: ") +
           p.hoverBg + "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sidebar #bxSidebarTopActions button:checked, #sidebar #bxSidebarTopActions "
                       "button.sersif-sidebar-tab-btn:checked { "
                       "background-color: ") +
           p.activeToolBg + "; border-color: " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string("#sidebar .sersif-sidebar-bottom-bar { border-top-color: ") + p.border + "; }\n";
    css += std::string(".sersif-sidebar-bottom-bar button { background-color: ") + p.surface +
           "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-sidebar-bottom-bar button:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; }\n";
    css += std::string("#sidebar .sersif-sidebar-bottom-bar button.sersif-sidebar-add-btn { background-color: ") +
           p.accent + "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("#sidebar .sersif-sidebar-bottom-bar button.sersif-sidebar-add-btn:hover { background-color: ") +
           p.accentHover + "; }\n";

    // 8. Popovers, Floating Toolboxes & PDF Dock
    css += std::string("popover, popover.background, popover.toolbar, #sersifPenPopover, #sersifNewPagePopover { "
                       "background-color: ") +
           p.surface + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("popover .sersif-pop-root { background-color: transparent; border: none; color: ") + p.text +
           "; }\n";
    css += std::string("popover label, popover.background label, #sersifPdfDock popover label { color: ") + p.text +
           "; }\n";
    css += std::string("popover separator, #sersifPenPopover separator { background-color: ") + p.border + "; }\n";
    css += std::string(
                   "popover .sersif-pop-title, popover .sersif-pop-section, popover .sersif-pop-inline-lbl { color: ") +
           p.text + "; }\n";
    css += std::string("popover .sersif-pen-sub, popover .sersif-pop-none-lbl { color: ") + p.mutedText + "; }\n";
    css += std::string("popover .sersif-pop-badge, window#sersifSettingsModal .sersif-pop-badge, "
                       "window#sersifPageConfigModal .sersif-pop-badge, "
                       "window#sersifSettingsModal .sersif-modal-page label.sersif-pop-badge { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("popover.toolbar button { background-color: transparent; border-color: transparent; color: ") +
           p.text + "; }\n";
    css += std::string("popover.toolbar button:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("popover.toolbar button:checked { background-color: ") + p.activeToolBg +
           "; border: 1px solid " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPenPopover .sersif-pen-line-pill, popover .sersif-pop-special-pill, "
                       "popover .sersif-pop-tile, popover .sersif-pop-thumb-btn, popover .sersif-pop-orient-btn, "
                       "popover .sersif-pop-btn-outline, popover .sersif-combo button { background-color: ") +
           p.surfaceAlt + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPenPopover .sersif-pen-line-pill:hover, popover .sersif-pop-special-pill:hover, "
                       "popover .sersif-pop-tile:hover, popover .sersif-pop-thumb-btn:hover, popover "
                       ".sersif-pop-orient-btn:hover, "
                       "popover .sersif-pop-btn-outline:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPenPopover .sersif-pen-line-pill:checked, popover .sersif-pop-special-pill:checked, "
                       "popover .sersif-pop-tile:checked, popover .sersif-pop-thumb-btn:checked, popover "
                       ".sersif-pop-orient-btn:checked { "
                       "background-color: ") +
           p.activeToolBg + "; border: 1px solid " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string("popover .sersif-pop-swatch:hover { border-color: ") + p.mutedText + "; }\n";
    css += std::string("popover .sersif-pop-swatch:checked { border-color: ") + p.accent +
           "; background-color: " + p.activeToolBg + "; }\n";
    css += std::string("popover .sersif-pop-swatch-custom { background-color: ") + p.surfaceAlt +
           "; border-color: " + p.mutedText + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPenPopover switch { background-color: ") + p.switchOff + "; }\n";
    css += std::string("#sersifPenPopover switch:checked { background-color: ") + p.accent + "; }\n";
    css += std::string("#sersifPenPopover scale trough { background-color: ") + p.switchOff + "; }\n";
    css += std::string("#sersifPenPopover scale highlight { background-color: ") + p.accent + "; }\n";
    css += std::string("#sersifPenPopover scale slider { background-color: #ffffff; border: 2px solid ") + p.accent +
           "; }\n";

    css += std::string("#floatingToolbox > box, #pdfFloatingToolGrid { background-color: ") + p.surface +
           "; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#floatingToolbox button, #pdfFloatingToolGrid button { color: ") + p.text + "; }\n";
    css += std::string("#floatingToolbox button:hover, #pdfFloatingToolGrid button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#floatingToolbox button:checked { background-color: ") + p.activeToolBg +
           "; border-color: " + p.activeToolBorder + "; color: " + p.text + "; }\n";

    css += std::string("#sersifPdfDock { background-color: ") + p.surface + "; border-left: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-hdr { background-color: ") + p.surfaceAlt +
           "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-title { color: ") + p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-dim { color: ") + p.mutedText + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-badge { background-color: ") + p.surfaceAlt +
           "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn { background-image: none; box-shadow: none; "
                       "background-color: ") +
           p.surfaceAlt + "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-header { background-color: ") + p.surface +
           "; border-bottom: 1px solid " + p.border + "; padding: 4px 8px; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge { background-image: none; box-shadow: none; "
                       "background-color: ") +
           p.surfaceAlt + "; border: 1px solid " + p.border +
           "; border-radius: 4px; padding: 3px 10px; color: " + p.text + "; font-size: 13px; font-weight: 600; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge label { color: ") + p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn { background-image: none; box-shadow: none; "
                       "background-color: ") +
           p.surfaceAlt + "; border: 1px solid " + p.border +
           "; border-radius: 4px; padding: 4px 11px; color: " + p.text + "; font-size: 13px; font-weight: 600; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn label, #sersifPdfDock .sersif-pdf-action-btn image { "
                       "color: ") +
           p.text + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += "#sersifPdfDock .sersif-pdf-action-btn:checked label, #sersifPdfDock .sersif-pdf-action-btn:checked image { "
           "color: #ffffff; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-canvas-bg { background-color: ") + p.canvasSurroundBgCss + "; }\n";
    css += std::string("#sersifPdfPaned > separator { background-color: ") + p.border + "; min-width: 6px; }\n";
    css += std::string("#sersifPdfPaned > separator:hover { background-color: ") + p.accent + "; }\n";
    css += std::string(".sersif-crop-pill-bar { background-color: ") + p.surface + "; border: 1px solid " + p.accent +
           "; border-radius: 6px; padding: 6px 10px; box-shadow: 0 4px 14px rgba(0, 0, 0, 0.28); }\n";
    css += std::string(".sersif-crop-pill-bar label { color: ") + p.text + "; font-size: 13px; font-weight: 600; }\n";
    css += std::string(".sersif-crop-pill-btn { background-image: none; box-shadow: none; background-color: ") +
           p.surfaceAlt + "; border: 1px solid " + p.border +
           "; border-radius: 4px; padding: 5px 11px; color: " + p.text + "; font-size: 13px; font-weight: 600; }\n";
    css += std::string(".sersif-crop-pill-btn:hover { background-color: ") + p.hoverBg + "; border-color: " + p.accent +
           "; }\n";
    css += std::string(".sersif-crop-pill-primary { background-image: none; box-shadow: none; background-color: ") +
           p.accent + "; border: 1px solid " + p.accent +
           "; border-radius: 4px; padding: 5px 12px; color: " + p.accentText +
           "; font-size: 13px; font-weight: 700; }\n";
    css += ".sersif-crop-pill-primary label { color: #ffffff; }\n";
    css += std::string(".sersif-crop-arrow-btn { background-image: none; background-color: ") + p.surface +
           "; border: 1px solid " + p.accent +
           "; border-radius: 999px; min-width: 44px; min-height: 30px; padding: 3px 12px; color: " + p.text +
           "; box-shadow: 0 2px 8px rgba(0, 0, 0, 0.30); }\n";
    css += std::string(".sersif-crop-arrow-btn image { color: ") + p.accent + "; }\n";
    css += std::string(".sersif-crop-arrow-btn:hover { background-color: ") + p.accentHover +
           "; border-color: " + p.accent + "; }\n";
    css += ".sersif-crop-arrow-btn:hover image { color: #ffffff; }\n";

    // 9. Menus, Tooltips & Native Dialogs
    css += std::string("menu, contextmenu, window.popup, window.popup > menu { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 0px; box-shadow: none; padding: 4px; }\n";
    css += std::string("popover.menu { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 6px; box-shadow: none; padding: 4px; }\n";
    css += std::string("menu menuitem, popover.menu modelbutton { color: ") + p.text +
           "; background-color: transparent; background-image: none; border-radius: 4px; padding: 5px 10px; }\n";
    css += std::string("menu menuitem label, menu menuitem arrow, menu menuitem image, popover.menu modelbutton label "
                       "{ color: ") +
           p.text + "; }\n";
    css += std::string("menu menuitem accelerator { color: ") + p.mutedText + "; font-size: 12px; }\n";
    css += std::string("menu menuitem:hover, popover.menu modelbutton:hover { background-color: ") + p.menuHoverBg +
           "; background-image: none; color: " + p.menuHoverText + "; }\n";
    css += std::string("menu menuitem:hover label, menu menuitem:hover arrow, menu menuitem:hover image, "
                       "menu menuitem:hover accelerator, popover.menu modelbutton:hover label { color: ") +
           p.menuHoverText + "; }\n";
    css += std::string("menu menuitem:disabled label, menu menuitem:disabled accelerator, popover.menu "
                       "modelbutton:disabled label { color: ") +
           p.mutedText + "; }\n";
    css += std::string("menu separator, popover.menu separator { background-color: ") + p.border +
           "; margin: 4px 6px; min-height: 1px; }\n";
    css += std::string("menu menuitem check:checked, menu menuitem radio:checked { color: ") + p.accent + "; }\n";

    css += std::string("tooltip, tooltip.background { background-color: ") + p.surface +
           "; background-image: none; color: " + p.text + "; border: 1px solid " + p.border +
           "; border-radius: 4px; padding: 5px 10px; }\n";
    css += std::string("tooltip label { color: ") + p.text + "; font-size: 12px; }\n";

    css += std::string("dialog, messagedialog, filechooserdialog, colorchooserdialog, fontchooserdialog, "
                       "window#aboutDialog { "
                       "background-color: ") +
           p.surface + "; background-image: none; color: " + p.text + "; }\n";
    css += std::string("dialog .dialog-vbox, dialog > box, messagedialog .dialog-vbox, window#aboutDialog > box { "
                       "background-color: ") +
           p.surface + "; color: " + p.text + "; }\n";
    css += std::string("dialog viewport, dialog scrolledwindow, dialog list { background-color: transparent; color: ") +
           p.text + "; }\n";
    css += std::string("dialog headerbar, messagedialog headerbar, filechooserdialog headerbar { background-color: ") +
           p.headerBg + "; background-image: none; border-bottom: 1px solid " + p.border + "; color: " + p.text +
           "; }\n";
    css += std::string("dialog headerbar title, messagedialog headerbar title { color: ") + p.text +
           "; font-weight: 700; }\n";
    css += std::string(
                   "dialog label, messagedialog label, filechooserdialog label, window#aboutDialog label { color: ") +
           p.text + "; }\n";
    css += std::string("dialog label:disabled, dialog .dim-label { color: ") + p.mutedText + "; }\n";
    css += std::string("dialog linkbutton label, window#aboutDialog linkbutton label { color: ") + p.accent + "; }\n";
    css += std::string("dialog .dialog-action-area, messagedialog .dialog-action-area, filechooserdialog "
                       ".dialog-action-area { background-color: ") +
           p.surfaceAlt + "; border-top: 1px solid " + p.border + "; padding: 10px 14px; }\n";
    css += std::string("dialog button, messagedialog button, filechooserdialog button, window#aboutDialog button { "
                       "background-color: ") +
           p.surfaceAlt + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; border-radius: 4px; }\n";
    css += std::string("dialog button label, messagedialog button label, filechooserdialog button label, "
                       "window#aboutDialog button label { color: ") +
           p.text + "; }\n";
    css += std::string("dialog button:hover, messagedialog button:hover, filechooserdialog button:hover, "
                       "window#aboutDialog button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string("dialog button.suggested-action, messagedialog button.suggested-action, window#aboutDialog "
                       "button.suggested-action { background-color: ") +
           p.accent + "; background-image: none; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("dialog button.suggested-action:hover, window#aboutDialog button.suggested-action:hover { "
                       "background-color: ") +
           p.accentHover + "; border-color: " + p.accentHover + "; }\n";
    css += "dialog button.suggested-action label, messagedialog button.suggested-action label, window#aboutDialog "
           "button.suggested-action label { color: #ffffff; font-weight: 700; }\n";
    css += std::string("window#aboutDialog .sersif-about-card { background-color: ") + p.surfaceAlt +
           "; border: 1px solid " + p.border + "; border-radius: 10px; }\n";
    css += std::string("window#aboutDialog label.sersif-about-muted, window#aboutDialog label.sersif-about-kicker, "
                       "window#aboutDialog label.sersif-about-meta-key { color: ") +
           p.mutedText + "; }\n";
    css += std::string("window#aboutDialog label.sersif-about-badge { background-color: ") + p.pillWell +
           "; border: 1px solid " + p.border + "; color: " + p.accent + "; border-radius: 999px; }\n";
    css += std::string("window#aboutDialog button.sersif-about-link-btn { background-color: ") + p.pillWell +
           "; background-image: none; border: 1px solid " + p.accent + "; border-radius: 8px; box-shadow: none; }\n";
    css += std::string("window#aboutDialog button.sersif-about-link-btn label { color: ") + p.accent +
           "; font-weight: 700; }\n";
    css += std::string("window#aboutDialog button.sersif-about-link-btn:hover { background-color: ") + p.accent +
           "; border-color: " + p.accentHover + "; }\n";
    css += std::string("window#aboutDialog button.sersif-about-link-btn:hover label { color: ") + p.accentText +
           "; }\n";
    css += "window#aboutDialog button.sersif-about-close-btn { border-radius: 8px; }\n";
    css += "dialog button.destructive-action, dialog button.destructive-action label { background-color: #c72e2e; "
           "border-color: #a1260d; color: #ffffff; }\n";
    css += std::string("dialog notebook, dialog notebook stack { background-color: ") + p.surface +
           "; color: " + p.text + "; }\n";
    css += std::string("dialog notebook header { background-color: ") + p.surfaceAlt + "; border-bottom: 1px solid " +
           p.border + "; }\n";
    css += std::string("dialog notebook header tab, dialog notebook header tab label { color: ") + p.mutedText +
           "; background-color: transparent; }\n";
    css += std::string("dialog notebook header tab:checked { background-color: ") + p.surface +
           "; box-shadow: inset 0 -2px 0 " + p.accent + "; }\n";
    css += std::string("dialog notebook header tab:checked label { color: ") + p.text + "; }\n";
    css += std::string("dialog notebook frame > border { border-color: ") + p.border + "; }\n";
    css += std::string("dialog notebook frame > label { color: ") + p.text + "; }\n";

    // 10. Settings & Page Config Modals
    css += "window#sersifSettingsModal, window#sersifPageConfigModal { background-color: transparent; border: none; "
           "box-shadow: none; }\n";
    css += std::string(".sersif-modal-root { background-color: ") + p.surface + "; border: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += "window#sersifSettingsModal.sersif-modal-maximized .sersif-modal-root { margin: 0px; border-radius: 0px; "
           "border-width: 0px; }\n";
    css += "window#sersifSettingsModal.sersif-modal-maximized #sersifModalHeader { border-top-left-radius: 0px; "
           "border-top-right-radius: 0px; }\n";
    css += "window#sersifSettingsModal.sersif-modal-maximized #sersifModalFooter { border-bottom-left-radius: 0px; "
           "border-bottom-right-radius: 0px; }\n";
    css += std::string("#sersifModalHeader { background-color: ") + p.headerBg +
           "; background-image: none; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string(".sersif-modal-hdr-ico { background-color: ") + p.pillWell + "; border: 1px solid " + p.border +
           "; color: " + p.accent + "; }\n";
    css += std::string(".sersif-modal-title { color: ") + p.text + "; }\n";
    css += std::string(".sersif-modal-subtitle { color: ") + p.mutedText + "; }\n";
    css += std::string("#sersifModalCloseBtn, #sersifModalMaxBtn { background-color: transparent; background-image: "
                       "none; border: 1px solid transparent; color: ") +
           p.mutedText + "; }\n";
    css += std::string("#sersifModalCloseBtn:hover, #sersifModalMaxBtn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifModalSearchBar { background-color: ") + p.surfaceAlt + "; border-bottom: 1px solid " +
           p.border + "; }\n";
    css += std::string("window#sersifSettingsModal entry#sersifSettingsSearchEntry { background-color: ") + p.inputBg +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; caret-color: " + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal entry#sersifSettingsSearchEntry:focus { border-color: ") + p.accent +
           "; }\n";
    css += std::string("window#sersifSettingsModal label.sersif-search-badge { background-color: ") + p.pillWell +
           "; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifModalNav { background-color: ") + p.surfaceAlt + "; border-right: 1px solid " +
           p.border + "; }\n";
    css += std::string("#sersifModalNav:dir(rtl) { border-right: none; border-left: 1px solid ") + p.border + "; }\n";
    css += std::string("#sersifModalFooter { background-color: ") + p.surfaceAlt + "; border-top: 1px solid " +
           p.border + "; }\n";
    css += std::string(".sersif-modal-page, #sersifModalPagesHost { background-color: ") + p.surface +
           "; color: " + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label, "
                       "window#sersifPageConfigModal .sersif-modal-page label, "
                       "window#sersifSettingsModal .sersif-pop-inline-lbl, "
                       "window#sersifPageConfigModal .sersif-pop-inline-lbl { color: ") +
           p.text + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pen-sub, "
                       "window#sersifPageConfigModal .sersif-pen-sub, "
                       "window#sersifSettingsModal .sersif-modal-page label.sersif-pen-sub, "
                       "window#sersifPageConfigModal .sersif-modal-page label.sersif-pen-sub { color: ") +
           p.mutedText + "; }\n";
    css += std::string(
                   "window#sersifSettingsModal .sersif-modal-page label.sersif-search-cat-hdr { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.accent + "; }\n";
    css += std::string(".sersif-search-empty { background-color: ") + p.surfaceAlt + "; border: 1px solid " + p.border +
           "; color: " + p.mutedText + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-search-empty label { color: ") + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-search-empty label.sersif-pen-sub { color: ") + p.mutedText +
           "; }\n";
    css += std::string(".sersif-modal-card { background-color: ") + p.surfaceAlt + "; border: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string(".sersif-theme-card { background-color: ") + p.surfaceAlt +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-theme-card:hover { background-color: ") + p.hoverBg + "; border-color: " + p.accent +
           "; }\n";
    css += std::string(".sersif-theme-card:checked { background-color: ") + p.activeToolBg + "; border: 2px solid " +
           p.activeToolBorder + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-theme-title { color: ") + p.text +
           "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-theme-badge { background-color: ") +
           p.pillWell + "; color: " + p.mutedText + "; }\n";
    css += "window#sersifSettingsModal .sersif-modal-page .sersif-theme-card:checked label.sersif-theme-badge";
    css += std::string(" { background-color: ") + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-iconpack-card { background-color: ") + p.surfaceAlt +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-iconpack-card:hover { background-color: ") + p.hoverBg + "; border-color: " + p.accent +
           "; }\n";
    css += std::string(".sersif-iconpack-card:checked { background-color: ") + p.activeToolBg + "; border: 2px solid " +
           p.activeToolBorder + "; }\n";
    css += std::string(".sersif-iconpack-strip { background-color: ") + p.pillWell + "; border: 1px solid " + p.border +
           "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-iconpack-title { color: ") + p.text +
           "; }\n";
    css += std::string(
                   "window#sersifSettingsModal .sersif-modal-page label.sersif-iconpack-badge { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.mutedText + "; }\n";
    css += "window#sersifSettingsModal .sersif-modal-page .sersif-iconpack-card:checked label.sersif-iconpack-badge";
    css += std::string(" { background-color: ") + p.accent + "; border-color: " + p.accent +
           "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-tool-row { background-color: ") + p.surfaceAlt + "; border: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string(".sersif-tool-row:hover { border-color: ") + p.accent + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-tool-badge { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.mutedText + "; }\n";
    css += std::string(
                   "window#sersifSettingsModal .sersif-modal-page label.sersif-tool-status-on { background-color: ") +
           (p.isLight ? "#ecfdf5" : "rgba(16, 185, 129, 0.18)") + "; border: 1px solid " +
           (p.isLight ? "#a7f3d0" : "rgba(110, 231, 183, 0.35)") + "; color: " + (p.isLight ? "#047857" : "#6ee7b7") +
           "; }\n";
    css += std::string(
                   "window#sersifSettingsModal .sersif-modal-page label.sersif-tool-status-off { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.mutedText + "; }\n";
    css += std::string("window#sersifSettingsModal button.sersif-lang-btn { background-color: ") + p.inputBg +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal button.sersif-lang-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-lang-code, "
                       "popover.sersif-lang-popover label.sersif-lang-code { background-color: ") +
           p.pillWell + "; border: 1px solid " + p.border + "; color: " + p.mutedText + "; }\n";
    css += std::string("popover.sersif-lang-popover { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover entry.sersif-lang-search { background-color: ") + p.inputBg +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; caret-color: " + p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover entry.sersif-lang-search:focus { border-color: ") + p.accent +
           "; }\n";
    css += std::string("popover.sersif-lang-popover list.sersif-lang-list { background-color: transparent; color: ") +
           p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row { background-color: transparent; color: ") +
           p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row label { color: ") + p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row:hover { background-color: ") + p.hoverBg +
           "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row:selected { background-color: ") +
           p.activeToolBg + "; color: " + p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row:selected label { color: ") + p.text + "; }\n";
    css += std::string("popover.sersif-lang-popover row.sersif-lang-row:selected label.sersif-lang-code { "
                       "background-color: ") +
           p.accent + "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("popover.sersif-lang-popover label.sersif-lang-check { color: ") + p.accent + "; }\n";
    css += std::string("popover.sersif-lang-popover label.sersif-pen-sub { color: ") + p.mutedText + "; }\n";
    css += std::string(".sersif-modal-nav-btn { color: ") + p.text + "; }\n";
    css += std::string(".sersif-modal-nav-btn:hover { background-color: ") + p.hoverBg + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-modal-nav-btn:checked { background-color: ") + p.activeToolBg +
           "; border-color: " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-modal-check-badge, "
                       ".sersif-modal-check-badge { background-color: ") +
           p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-modal-page label.sersif-modal-sec-lbl, "
                       ".sersif-modal-sec-lbl { color: ") +
           p.text + "; }\n";
    css += std::string(".sersif-modal-sec-ico { color: ") + p.accent + "; }\n";
    css += std::string(".sersif-modal-cfg-btn, .sersif-modal-btn-cancel { background-color: ") + p.surfaceAlt +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-modal-cfg-btn label, .sersif-modal-btn-cancel label { color: ") + p.text + "; }\n";
    css += std::string(".sersif-modal-cfg-btn:hover, .sersif-modal-btn-cancel:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-modal-cfg-btn:checked { background-color: ") + p.activeToolBg + "; border: 2px solid " +
           p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-pop-btn-primary { background-color: ") + p.accent +
           "; background-image: none; border: 1px solid " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string(".sersif-pop-btn-primary:hover { background-color: ") + p.accentHover +
           "; border-color: " + p.accentHover + "; }\n";
    css += ".sersif-pop-btn-primary label { color: #ffffff; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pill-btn { background-color: ") + p.surfaceAlt +
           "; background-image: none; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pill-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pill-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += "window#sersifSettingsModal .sersif-pill-btn:checked label { color: #ffffff; }\n";
    css += std::string("window#sersifSettingsModal .sersif-shortcut-key { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-modal-orient-pill, .sersif-modal-board-card, .sersif-modal-paper-card, "
                       ".sersif-modal-brand-card, .sersif-modal-special-row { background-color: ") +
           p.surfaceAlt + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(
                   ".sersif-modal-orient-pill:hover, .sersif-modal-board-card:hover, .sersif-modal-paper-card:hover, "
                   ".sersif-modal-brand-card:hover, .sersif-modal-special-row:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string(".sersif-modal-orient-pill:checked, .sersif-modal-board-card:checked, "
                       ".sersif-modal-paper-card:checked, "
                       ".sersif-modal-brand-card:checked, .sersif-modal-special-row:checked { background-color: ") +
           p.activeToolBg + "; border: 2px solid " + p.activeToolBorder + "; color: " + p.text + "; }\n";
    css += std::string(".sersif-modal-paper-lbl { color: ") + p.text + "; }\n";
    css += std::string(".sersif-modal-none-box { background-color: ") + p.pillWell + "; border-color: " + p.border +
           "; }\n";
    css += std::string("#sersifModalPreviewPane { background-color: ") + p.surfaceAlt + "; border-left: 1px solid " +
           p.border + "; }\n";
    css += std::string(".sersif-modal-preview-stage { background-color: ") + p.pillWell + "; border: 1px solid " +
           p.border + "; }\n";
    css += std::string(".sersif-modal-preview-meta { background-color: ") + p.surface + "; border: 1px solid " +
           p.border + "; }\n";
    css += std::string(".sersif-modal-preview-meta-lbl { color: ") + p.text + "; }\n";
    css += std::string(".sersif-modal-preview-badge { background-color: ") + p.pillWell + "; color: " + p.text +
           "; }\n";

    // Form controls across dialogs, modals & popovers
    css += std::string(
                   "dialog entry, dialog spinbutton, dialog textview, dialog textview text, dialog combobox button, "
                   "window#sersifSettingsModal entry, window#sersifSettingsModal spinbutton, "
                   "window#sersifSettingsModal textview, window#sersifSettingsModal textview text, "
                   "window#sersifSettingsModal combobox button, "
                   "window#sersifPageConfigModal entry, window#sersifPageConfigModal spinbutton, "
                   "window#sersifPageConfigModal textview, window#sersifPageConfigModal textview text, "
                   "window#sersifPageConfigModal combobox button, "
                   "popover entry, popover spinbutton { background-color: ") +
           p.inputBg + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("dialog entry:focus, dialog spinbutton:focus, "
                       "window#sersifSettingsModal entry:focus, window#sersifSettingsModal spinbutton:focus, "
                       "window#sersifPageConfigModal entry:focus, window#sersifPageConfigModal spinbutton:focus { "
                       "border-color: ") +
           p.accent + "; }\n";
    css += std::string("dialog treeview, dialog treeview.view, filechooserdialog treeview, "
                       "window#sersifSettingsModal treeview, window#sersifSettingsModal treeview.view, "
                       "window#sersifSettingsModal list, window#sersifPageConfigModal list, "
                       "window#sersifPageConfigModal treeview, window#sersifPageConfigModal treeview.view { "
                       "background-color: ") +
           p.inputBg + "; color: " + p.text + "; }\n";
    css += std::string("dialog treeview:selected, dialog list row:selected, dialog list row:selected label, "
                       "window#sersifSettingsModal treeview:selected, window#sersifSettingsModal list row:selected, "
                       "window#sersifSettingsModal list row:selected label, "
                       "window#sersifPageConfigModal treeview:selected, window#sersifPageConfigModal list "
                       "row:selected, window#sersifPageConfigModal list row:selected label { background-color: ") +
           p.menuHoverBg + "; color: " + p.menuHoverText + "; }\n";
    css += std::string("dialog frame > border, window#sersifSettingsModal frame > border, window#sersifPageConfigModal "
                       "frame > border { border-color: ") +
           p.border + "; border-radius: 6px; }\n";
    css += std::string("window#sersifSettingsModal notebook frame > label, window#sersifPageConfigModal notebook frame "
                       "> label { color: ") +
           p.text + "; }\n";
    css += std::string("dialog separator, window#sersifSettingsModal separator, window#sersifPageConfigModal separator "
                       "{ background-color: ") +
           p.border + "; }\n";
    css += std::string("dialog checkbutton, dialog radiobutton, window#sersifSettingsModal checkbutton, "
                       "window#sersifSettingsModal radiobutton, "
                       "window#sersifPageConfigModal checkbutton, window#sersifPageConfigModal radiobutton { color: ") +
           p.text + "; }\n";
    css += std::string("dialog checkbutton check, dialog radiobutton radio, "
                       "window#sersifSettingsModal checkbutton check, window#sersifSettingsModal radiobutton radio, "
                       "window#sersifPageConfigModal checkbutton check, window#sersifPageConfigModal radiobutton radio "
                       "{ background-color: ") +
           p.inputBg + "; background-image: none; border-color: " + p.border + "; }\n";
    css += std::string("dialog checkbutton check:checked, dialog radiobutton radio:checked, "
                       "window#sersifSettingsModal checkbutton check:checked, window#sersifSettingsModal radiobutton "
                       "radio:checked, "
                       "window#sersifPageConfigModal checkbutton check:checked, window#sersifPageConfigModal "
                       "radiobutton radio:checked { background-color: ") +
           p.accent + "; background-image: none; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += std::string("dialog switch, window#sersifSettingsModal switch, window#sersifPageConfigModal switch { "
                       "background-color: ") +
           p.switchOff + "; background-image: none; }\n";
    css += std::string("dialog switch:checked, window#sersifSettingsModal switch:checked, window#sersifPageConfigModal "
                       "switch:checked { background-color: ") +
           p.accent + "; background-image: none; }\n";
    css += "dialog switch slider, window#sersifSettingsModal switch slider, window#sersifPageConfigModal switch slider "
           "{ background-color: #ffffff; background-image: none; border-radius: 999px; }\n";
    css += std::string("dialog scale trough, window#sersifSettingsModal scale trough, window#sersifPageConfigModal "
                       "scale trough { background-color: ") +
           p.switchOff + "; border-radius: 999px; }\n";
    css += std::string("dialog scale highlight, dialog progressbar progress, "
                       "window#sersifSettingsModal scale highlight, window#sersifSettingsModal progressbar progress, "
                       "window#sersifPageConfigModal scale highlight, window#sersifPageConfigModal progressbar "
                       "progress { background-color: ") +
           p.accent + "; border-radius: 999px; }\n";
    css += std::string("dialog scale slider, window#sersifSettingsModal scale slider, window#sersifPageConfigModal "
                       "scale slider { background-color: #ffffff; border: 2px solid ") +
           p.accent + "; border-radius: 999px; }\n";
    css += std::string("window#sersifSettingsModal scale value, window#sersifPageConfigModal scale value { color: ") +
           p.text + "; }\n";
    css += std::string("dialog scrollbar slider, window#sersifSettingsModal scrollbar slider, "
                       "window#sersifPageConfigModal scrollbar slider { background-color: ") +
           p.border + "; border-radius: 999px; }\n";

    // 11. Update Notification Banner & Extensions Marketplace / Command Palette
    const char* rowActiveBg = p.isLight ? p.activeToolBg : p.hoverBg;
    const char* starGold = p.isLight ? "#D97706" : "#FBBF24";
    const char* okFg = p.isLight ? "#047857" : "#34D399";
    const char* okBg = p.isLight ? "#D1FAE5" : "rgba(16, 185, 129, 0.18)";
    css += std::string(
                   "#sersifExtensionsSidebar .sersif-ext-sidebar-title { font-weight: 700; font-size: 13px; color: ") +
           p.text + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-group-hdr { background: transparent; background-image: "
                       "none; border: none; border-bottom: 1px solid ") +
           p.border + "; border-radius: 0; padding: 4px 4px; color: " + p.mutedText +
           "; font-size: 10.5px; font-weight: 700; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-group-hdr:hover { color: ") + p.text + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-card { background-color: ") + p.surfaceAlt +
           "; border: 1px solid " + p.border + "; border-radius: 8px; padding: 10px; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row { background-color: transparent; border-radius: 6px; "
                       "border-left: 3px solid transparent; border-right: 3px solid transparent; padding: 6px 8px; "
                       "min-height: 64px; }\n");
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row:hover { background-color: ") + p.hoverBg + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-active { background-color: ") + rowActiveBg +
           "; border-left: 3px solid " + p.accent + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-active:dir(rtl) { border-left: 3px solid transparent; "
                       "border-right: 3px solid ") +
           p.accent + "; }\n";
    css += std::string(
                   "#sersifExtensionsSidebar .sersif-ext-row-title { font-weight: 600; font-size: 12.5px; color: ") +
           p.text + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-summary { font-size: 11.5px; color: ") + p.mutedText +
           "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-metric { font-size: 10.5px; color: ") + p.mutedText +
           "; font-weight: 600; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-star { font-size: 10.5px; color: ") + starGold +
           "; font-weight: 700; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-verified { font-size: 11px; color: ") + okFg +
           "; font-weight: 700; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-pub { font-size: 11px; color: ") + p.mutedText +
           "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-status { background-color: ") + okBg +
           "; color: " + okFg + "; border-radius: 999px; padding: 0px 6px; font-size: 10px; font-weight: 600; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-status-off { background-color: ") + p.pillWell +
           "; color: " + p.mutedText + "; border: 1px solid " + p.border +
           "; border-radius: 999px; padding: 0px 6px; font-size: 10px; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-btn { background-color: ") + p.surface +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; border-radius: 5px; padding: 1px 7px; min-height: 20px; font-size: 10.5px; font-weight: 600; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-btn-primary { background-color: ") + p.accent +
           "; background-image: none; border: 1px solid " + p.accent + "; color: " + p.accentText +
           "; border-radius: 5px; padding: 1px 8px; min-height: 20px; font-size: 10.5px; font-weight: 700; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-btn-primary:hover { background-color: ") +
           p.accentHover + "; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-row-btn-danger { background: transparent; "
                       "background-image: none; border: 1px solid transparent; color: ") +
           p.mutedText + "; border-radius: 5px; padding: 1px 4px; min-height: 20px; }\n";
    css += "#sersifExtensionsSidebar .sersif-ext-row-btn-danger:hover { background-color: rgba(239, 68, 68, 0.16); "
           "color: #ef4444; }\n";
    css += std::string(
                   "#sersifExtensionsSidebar .sersif-ext-card-title { font-weight: 600; font-size: 12.5px; color: ") +
           p.text + "; }\n";
    css += std::string(".sersif-ext-badge { background-color: ") + p.pillWell + "; color: " + p.mutedText +
           "; border: 1px solid " + p.border + "; border-radius: 999px; padding: 1px 7px; font-size: 10.5px; }\n";
    css += std::string(".sersif-ext-badge-ok { background-color: ") + p.activeToolBg + "; color: " + p.accent +
           "; border: 1px solid " + p.activeToolBorder +
           "; border-radius: 999px; padding: 1px 7px; font-size: 10.5px; font-weight: 600; }\n";
    css += std::string(
                   "#sersifExtensionsSidebar .sersif-ext-hdr-btn, #sersifExtensionsSidebar .sersif-ext-filter-pill { "
                   "background-color: ") +
           p.surfaceAlt + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; border-radius: 6px; padding: 3px 8px; font-size: 11px; }\n";
    css += std::string("#sersifExtensionsSidebar .sersif-ext-filter-pill:checked { background-color: ") +
           p.activeToolBg + "; border-color: " + p.activeToolBorder + "; color: " + p.text + "; font-weight: 600; }\n";
    css += std::string("#sersifExtensionDetailsPage { background-color: ") + p.bg + "; color: " + p.text + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabbar { background-color: ") + p.surfaceAlt +
           "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabbar-pill { background-color: ") + p.headerBg +
           "; border-top: 2px solid " + p.accent + "; border-left: 1px solid " + p.border +
           "; border-right: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabbar-title { color: ") + p.text + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-header { background-color: ") + p.headerBg +
           "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-title, #sersifExtensionDetailsPage "
                       ".sersif-ext-dlg-publisher, #sersifExtensionDetailsPage .sersif-ext-dlg-kv-val, "
                       "#sersifExtensionDetailsPage .sersif-ext-dlg-markdown { color: ") +
           p.text + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-summary, #sersifExtensionDetailsPage "
                       ".sersif-ext-dlg-muted, #sersifExtensionDetailsPage .sersif-ext-dlg-downloads, "
                       "#sersifExtensionDetailsPage .sersif-ext-dlg-section-title, #sersifExtensionDetailsPage "
                       ".sersif-ext-dlg-kv-key { color: ") +
           p.mutedText + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabs { background-color: ") + p.headerBg +
           "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabs button { color: ") + p.mutedText + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-tabs button:checked { color: ") + p.text +
           "; border-bottom: 2px solid " + p.accent + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-sidebar { background-color: ") + p.surfaceAlt +
           "; border-left: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-sidebar:dir(rtl) { border-left: none; "
                       "border-right: 1px solid ") +
           p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-feature-card { background-color: ") + p.surface +
           "; border: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-btn { background-color: ") + p.surface +
           "; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifExtensionDetailsPage .sersif-ext-dlg-btn-primary { background-color: ") + p.accent +
           "; border: 1px solid " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("window#sersifCommandPalette { background-color: ") + p.surface + "; border: 1px solid " +
           p.accent + "; border-radius: 10px; color: " + p.text + "; }\n";
    css += std::string("window#sersifCommandPalette list { background-color: ") + p.surfaceAlt + "; color: " + p.text +
           "; border-radius: 6px; }\n";
    css += std::string("window#sersifCommandPalette list row:selected { background-color: ") + p.menuHoverBg +
           "; color: " + p.menuHoverText + "; }\n";
    css += std::string("#sersifUpdateBanner, infobar.sersif-update-banner, infobar.sersif-update-banner > box { "
                       "background-color: ") +
           p.surfaceAlt + "; background-image: none; border-bottom: 1px solid " + p.border + "; color: " + p.text +
           "; }\n";
    css += std::string("#sersifUpdateBanner label, infobar.sersif-update-banner label { color: ") + p.text +
           "; font-weight: 600; }\n";
    css += std::string("#sersifUpdateBanner button, infobar.sersif-update-banner button { background-color: ") +
           p.surface + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text +
           "; border-radius: 6px; padding: 4px 10px; }\n";
    css += std::string(
                   "#sersifUpdateBanner button:hover, infobar.sersif-update-banner button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifUpdateBanner button.suggested-action, infobar.sersif-update-banner "
                       "button.suggested-action { "
                       "background-color: ") +
           p.accent + "; background-image: none; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("#sersifUpdateBanner button.suggested-action:hover, infobar.sersif-update-banner "
                       "button.suggested-action:hover { "
                       "background-color: ") +
           p.accentHover + "; border-color: " + p.accentHover + "; }\n";
    css += "#sersifUpdateBanner button.suggested-action label, infobar.sersif-update-banner button.suggested-action "
           "label { "
           "color: #ffffff; font-weight: 700; }\n";

    // 12. New Board & Templates Hub + Spotlight Button
    css += std::string("#sersifNewBoardHub { background-color: ") + p.surface + "; border: 1px solid " + p.border +
           "; color: " + p.text + "; }\n";
    css += std::string(
                   "#sersifNewBoardHub .sersif-hub-title, #sersifNewBoardHub .sersif-hub-section-lbl, "
                   "#sersifNewBoardHub .sersif-hub-card-title, #sersifNewBoardHub .sersif-hub-recent-name { color: ") +
           p.text + "; }\n";
    css += std::string(
                   "#sersifNewBoardHub .sersif-hub-subtitle, #sersifNewBoardHub .sersif-hub-card-sub, "
                   "#sersifNewBoardHub .sersif-hub-recent-path, #sersifNewBoardHub .sersif-hub-empty-lbl { color: ") +
           p.mutedText + "; }\n";
    css += std::string("#sersifNewBoardHub .sersif-hub-close-btn { color: ") + p.mutedText + "; }\n";
    css += std::string("#sersifNewBoardHub .sersif-hub-close-btn:hover { background-color: ") + p.hoverBg +
           "; color: " + p.text + "; }\n";
    css += std::string("#sersifNewBoardHub .sersif-hub-card { background-color: ") + p.surfaceAlt +
           "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifNewBoardHub .sersif-hub-card:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifNewBoardHub .sersif-hub-recent-row, #sersifNewBoardHub .sersif-hub-open-btn { "
                       "background-color: ") +
           p.surfaceAlt + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string(
                   "#sersifNewBoardHub .sersif-hub-recent-row:hover, #sersifNewBoardHub .sersif-hub-open-btn:hover { "
                   "background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifSpotlightBtn, headerbar#sersifHeaderBar togglebutton#sersifSpotlightBtn { "
                       "background-color: ") +
           p.surface + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifSpotlightBtn:hover, headerbar#sersifHeaderBar togglebutton#sersifSpotlightBtn:hover { "
                       "background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string(
                   "#sersifSpotlightBtn:checked, headerbar#sersifHeaderBar togglebutton#sersifSpotlightBtn:checked { "
                   "background-color: ") +
           p.accent + "; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";

    // 13. Welcome & Workspace Start Screen (#sersifWelcomeScreen)
    css += std::string("#sersifWelcomeScreen { background-color: ") + p.bg + "; background-image: none; color: " +
           p.text + "; }\n";
    css += "#sersifWelcomeScreen scrolledwindow, #sersifWelcomeScreen scrolledwindow.frame, "
           "#sersifWelcomeScreen viewport { background-color: transparent; background-image: none; border: none; "
           "box-shadow: none; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-title, #sersifWelcomeScreen .sersif-welcome-section-lbl, "
                       "#sersifWelcomeScreen .sersif-welcome-ws-name, #sersifWelcomeScreen .sersif-welcome-check, "
                       "#sersifWelcomeScreen .sersif-welcome-check label { color: ") +
           p.text + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-subtitle, #sersifWelcomeScreen .sersif-welcome-ws-path, "
                       "#sersifWelcomeScreen .sersif-welcome-empty { color: ") +
           p.mutedText + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-btn-primary { background-color: ") + p.accent +
           "; background-image: none; border: 1px solid " + p.accent + "; color: " + p.accentText + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-btn-primary label { color: ") + p.accentText + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-btn-primary:hover { background-color: ") +
           p.accentHover + "; border-color: " + p.accentHover + "; }\n";
    css += std::string(
                   "#sersifWelcomeScreen .sersif-welcome-btn-secondary, #sersifWelcomeScreen .sersif-welcome-ws-card, "
                   "#sersifWelcomeScreen .sersif-welcome-back-btn { background-color: ") +
           p.surface + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.text + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-btn-secondary label, "
                       "#sersifWelcomeScreen .sersif-welcome-back-btn label { color: ") +
           p.text + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-btn-secondary:hover, "
                       "#sersifWelcomeScreen .sersif-welcome-ws-card:hover, "
                       "#sersifWelcomeScreen .sersif-welcome-back-btn:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; color: " + p.text + "; }\n";
    css += "#sersifWelcomeScreen .sersif-welcome-ws-open, #sersifWelcomeScreen .sersif-welcome-ws-open:hover, "
           "#sersifWelcomeScreen .sersif-welcome-ws-open:active { background-color: transparent; "
           "background-image: none; border: none; box-shadow: none; color: inherit; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-ws-remove, #sersifWelcomeScreen .sersif-welcome-more-btn, "
                       "#sersifWelcomeScreen .sersif-welcome-notice-close { background-color: transparent; "
                       "background-image: none; border: none; box-shadow: none; color: ") +
           p.mutedText + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-ws-remove:hover, "
                       "#sersifWelcomeScreen .sersif-welcome-more-btn:hover, "
                       "#sersifWelcomeScreen .sersif-welcome-notice-close:hover { background-color: ") +
           p.hoverBg + "; color: " + p.text + "; }\n";
    css += std::string("#sersifWelcomeScreen .sersif-welcome-notice { background-color: ") + p.surfaceAlt +
           "; border: 1px solid " + p.accent + "; color: " + p.text + "; }\n";
    css += std::string("#sersifWelcomeScreen checkbutton check { background-color: ") + p.inputBg +
           "; background-image: none; border-color: " + p.border + "; }\n";
    css += std::string("#sersifWelcomeScreen checkbutton check:checked { background-color: ") + p.accent +
           "; background-image: none; border-color: " + p.accent + "; color: " + p.accentText + "; }\n";

    if (!this->sersifGlobalThemeProvider) {
        this->sersifGlobalThemeProvider = gtk_css_provider_new();
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->sersifGlobalThemeProvider),
                                                      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 10);
        }
    }
    GError* err = nullptr;
    if (!gtk_css_provider_load_from_data(this->sersifGlobalThemeProvider, css.c_str(), static_cast<gssize>(css.size()),
                                         &err)) {
        if (err) {
            g_warning("Sersif global theme CSS load error: %s", err->message);
            g_error_free(err);
        }
    } else {
        this->lastAppliedThemeCssId = normalizedId;
    }
}

void MainWindow::showSersifSettingsModal() {
    SersifSettingsModal::show(
            GTK_WINDOW(this->window), this->control,
            [this](const std::string& themeId) { this->applySersifTheme(themeId, true); }, nullptr,
            [this]() {
                if (this->control) {
                    this->control->showAbout();
                }
            },
            [this]() { this->updateScrollbarSidebarPosition(); },
            [this](const std::string& packId) { this->applySersifIconPack(packId); },
            [this]() { this->reloadToolbars(); });
}

void MainWindow::showUpdateAvailableBanner(const srb::update::UpdateCheckResult& result) {
    if (!this->boxContainerWidget || !GTK_IS_BOX(this->boxContainerWidget.get())) {
        return;
    }
    if (this->updateBanner) {
        GtkWidget* prev = this->updateBanner;
        g_object_remove_weak_pointer(G_OBJECT(prev), reinterpret_cast<gpointer*>(&this->updateBanner));
        this->updateBanner = nullptr;
        gtk_widget_destroy(prev);
    }

    GtkWidget* infoBar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(infoBar), GTK_MESSAGE_INFO);
    gtk_widget_set_name(infoBar, "sersifUpdateBanner");
    gtk_widget_add_css_class(infoBar, "sersif-update-banner");

    this->updateBanner = infoBar;
    g_object_add_weak_pointer(G_OBJECT(infoBar), reinterpret_cast<gpointer*>(&this->updateBanner));

    GtkWidget* contentArea = gtk_info_bar_get_content_area(GTK_INFO_BAR(infoBar));
    const std::string msg = FS(_F("A new version of Sersif Board ({1}) is available! (Current: {2})") %
                               result.latestVersion % result.currentVersion);
    GtkWidget* label = gtk_label_new(msg.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_container_add(GTK_CONTAINER(contentArea), label);

    GtkWidget* openBtn = gtk_info_bar_add_button(GTK_INFO_BAR(infoBar), _("Open Releases Page"), GTK_RESPONSE_ACCEPT);
    gtk_widget_add_css_class(openBtn, "suggested-action");
    gtk_info_bar_add_button(GTK_INFO_BAR(infoBar), _("Dismiss"), GTK_RESPONSE_CLOSE);

    using BannerCtx = std::pair<MainWindow*, std::string>;
    const std::string safeUrl = srb::update::sanitizeReleaseUrl(result.releaseUrl);
    g_signal_connect_data(
            infoBar, "response", G_CALLBACK(+[](GtkInfoBar* bar, gint responseId, gpointer data) {
                auto* ctx = static_cast<BannerCtx*>(data);
                if (responseId == GTK_RESPONSE_ACCEPT && ctx && ctx->first && ctx->first->window) {
                    SrbMsgBox::openURL(GTK_WINDOW(ctx->first->window), ctx->second.c_str());
                } else if (responseId == GTK_RESPONSE_CLOSE) {
                    gtk_widget_destroy(GTK_WIDGET(bar));
                }
            }),
            new BannerCtx(this, safeUrl), +[](gpointer data, GClosure*) { delete static_cast<BannerCtx*>(data); },
            GConnectFlags(0));

    gtk_box_prepend(GTK_BOX(this->boxContainerWidget.get()), infoBar);
    gtk_widget_show_all(infoBar);
}

GtkWidget* MainWindow::getMainOverlay() const { return const_cast<MainWindow*>(this)->get("mainOverlay"); }

void MainWindow::syncCaptureButtonState(bool active) {
    if (!this->sersifCaptureBtn || !GTK_IS_TOGGLE_BUTTON(this->sersifCaptureBtn)) {
        return;
    }
    this->sersifSyncingCaptureBtn = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifCaptureBtn), active ? TRUE : FALSE);
    this->sersifSyncingCaptureBtn = false;
}

void MainWindow::onPdfDockButtonToggled(GtkToggleButton* sourceBtn) {
    if (this->sersifSyncingPdfBtns || !sourceBtn) {
        return;
    }
    this->sersifSyncingPdfBtns = true;
    gboolean active = gtk_toggle_button_get_active(sourceBtn);
    if (active == TRUE) {
        this->initPdfWorkspace();
    }
    if (active == TRUE && this->sersifPdfPanel && !this->sersifPdfPanel->hasDocument()) {
        if (!this->sersifPdfPanel->tryRestoreLastPdf() && !this->sersifPdfPanel->showOpenFileDialog()) {
            active = FALSE;
        }
    }
    if (this->sersifPdfToggleBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifPdfToggleBtn), active);
    }
    if (this->sersifFsPdfBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifFsPdfBtn), active);
    }
    this->setPdfPanelVisible(active == TRUE);
    this->sersifSyncingPdfBtns = false;
}

void MainWindow::setPdfPanelVisible(bool visible) {
    if (visible) {
        this->initPdfWorkspace();
    }
    if (!this->sersifPdfPanel || !this->sersifPdfPanedWidget || visible == this->pdfPanelVisible) {
        return;
    }
    GtkWidget* mainContainer = get("mainContainerBox");
    GtkWidget* contentBox = this->boxContainerWidget.get();
    GtkWidget* pdfPaned = this->sersifPdfPanedWidget.get();
    GtkWidget* pdfWidget = this->sersifPdfPanel->getWidget();
    if (!mainContainer || !contentBox || !pdfWidget) {
        return;
    }

    const bool wasMaximized = this->maximized || (this->window && gtk_window_is_maximized(GTK_WINDOW(this->window)));

    if (!visible) {
        if (this->pdfPanedResizeTimerId != 0) {
            g_source_remove(this->pdfPanedResizeTimerId);
            this->pdfPanedResizeTimerId = 0;
        }
        this->sersifPdfPanel->onPdfDockHidden();
    }

    if (visible) {
        int totalW = gtk_widget_get_allocated_width(contentBox);
        if (totalW < 400) {
            totalW = gtk_widget_get_allocated_width(mainContainer);
        }
        if (totalW < 400) {
            totalW = 1200;
        }

        g_object_ref(contentBox);
        if (gtk_widget_get_parent(contentBox) == mainContainer) {
            gtk_container_remove(GTK_CONTAINER(mainContainer), contentBox);
        }
        if (gtk_widget_get_parent(contentBox) != pdfPaned) {
            gtk_paned_pack1(GTK_PANED(pdfPaned), contentBox, TRUE, TRUE);
        }
        if (gtk_widget_get_parent(pdfWidget) != pdfPaned) {
            gtk_paned_pack2(GTK_PANED(pdfPaned), pdfWidget, TRUE, TRUE);
        }
        g_object_unref(contentBox);

        if (gtk_widget_get_parent(pdfPaned) != mainContainer) {
            gtk_box_pack_start(GTK_BOX(mainContainer), pdfPaned, TRUE, TRUE, 0);
            gtk_box_reorder_child(GTK_BOX(mainContainer), pdfPaned, 2);
        }
        gtk_widget_show(contentBox);
        gtk_widget_show(pdfWidget);
        gtk_widget_show(pdfPaned);

        // Open PDF side-by-side at ~38% width by default; freely resizable by dragging divider
        const int targetDivPos = static_cast<int>(totalW * 0.62);
        gtk_paned_set_position(GTK_PANED(pdfPaned), targetDivPos);
        this->pdfPanelVisible = true;
        this->sersifPdfPanel->onPdfDockShown();
        Util::execInUiThread([this, panedPtr = pdfPaned, targetDivPos]() {
            if (GTK_IS_PANED(panedPtr)) {
                int curW = gtk_widget_get_allocated_width(panedPtr);
                gtk_paned_set_position(GTK_PANED(panedPtr), curW > 400 ? static_cast<int>(curW * 0.62) : targetDivPos);
            }
            fitControlToPaneWidth(this->control);
            fitControlToPaneWidth(this->pdfControl.get());
        });
    } else {
        g_object_ref(contentBox);
        g_object_ref(pdfWidget);
        if (gtk_widget_get_parent(contentBox) == pdfPaned) {
            gtk_container_remove(GTK_CONTAINER(pdfPaned), contentBox);
        }
        if (gtk_widget_get_parent(pdfWidget) == pdfPaned) {
            gtk_container_remove(GTK_CONTAINER(pdfPaned), pdfWidget);
        }
        if (gtk_widget_get_parent(pdfPaned) == mainContainer) {
            gtk_container_remove(GTK_CONTAINER(mainContainer), pdfPaned);
        }

        if (gtk_widget_get_parent(contentBox) != mainContainer) {
            gtk_box_pack_start(GTK_BOX(mainContainer), contentBox, TRUE, TRUE, 0);
            gtk_box_reorder_child(GTK_BOX(mainContainer), contentBox, 2);
        }
        gtk_widget_show(contentBox);
        g_object_unref(contentBox);
        g_object_unref(pdfWidget);
        this->pdfPanelVisible = false;
        this->setFocusedCanvas(false);
        Util::execInUiThread([this]() { fitControlToPaneWidth(this->control); });
    }

    if (wasMaximized && this->window) {
        GtkWindow* winPtr = GTK_WINDOW(this->window);
        Util::execInUiThread([winPtr]() {
            if (GTK_IS_WINDOW(winPtr) && !gtk_window_is_maximized(winPtr)) {
                gtk_window_maximize(winPtr);
            }
        });
    }
}

auto MainWindow::getMenubar() const -> Menubar* { return menubar.get(); }

void MainWindow::show(GtkWindow* parent) { gtk_widget_show(this->window); }

void MainWindow::setUndoDescription(const string& description) { menubar->setUndoDescription(description); }

void MainWindow::setRedoDescription(const string& description) { menubar->setRedoDescription(description); }

auto MainWindow::getToolbarModel() const -> ToolbarModel* { return this->toolbar->getModel(); }

auto MainWindow::getToolMenuHandler() const -> ToolMenuHandler* { return this->toolbar.get(); }

void MainWindow::loadMainCSS(GladeSearchpath* gladeSearchPath, const gchar* cssFilename) {
    auto filepath = gladeSearchPath->findFile("", cssFilename);
    srb::util::GObjectSPtr<GtkCssProvider> provider(gtk_css_provider_new(), srb::util::adopt);
    gtk_css_provider_load_from_path(provider.get(), char_cast(filepath.u8string().c_str()), nullptr);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider.get()),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

PdfFloatingToolbox* MainWindow::getPdfToolbox() const { return this->pdfFloatingToolBox.get(); }

FloatingToolbox* MainWindow::getFloatingToolbox() const { return this->floatingToolbox.get(); }

void MainWindow::setDPI() const {
    double dpiScale = 1.0;
    if (auto dpi = this->getControl()->getSettings()->getDisplayDpi(); dpi == -1) {
        auto res = srb::util::gtk::getWidgetDPI(this->window);
        dpiScale = res.value_or(Util::DPI_NORMALIZATION_FACTOR) / Util::DPI_NORMALIZATION_FACTOR;
    } else {
        dpiScale = dpi / Util::DPI_NORMALIZATION_FACTOR;
    }
    this->getControl()->getZoomControl()->setZoom100Value(dpiScale);
    if (this->pdfControl) {
        this->pdfControl->getZoomControl()->setZoom100Value(dpiScale);
    }
}

void MainWindow::refreshSersifProjectTabsBar() {
    if (!this->sersifProjectTabsList || !GTK_IS_CONTAINER(this->sersifProjectTabsList) || !this->control ||
        !this->control->getSettings()) {
        return;
    }

    auto* settings = this->control->getSettings();
    const bool isDirty = this->control->getUndoRedoHandler() && this->control->getUndoRedoHandler()->isChanged();

    const fs::path activeEff = this->control->getEffectiveProjectPath();
    auto tabs = settings->getSersifOpenProjects();
    if (tabs.empty() && !activeEff.empty()) {
        auto u8 = activeEff.u8string();
        tabs.emplace_back(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    auto activeU8 = activeEff.u8string();
    std::string activeEffStr(reinterpret_cast<const char*>(activeU8.data()), activeU8.size());

    if (this->sersifTabsBarInitialized && this->sersifLastRenderedTabs == tabs &&
        this->sersifLastRenderedActiveTab == activeEffStr) {
        this->syncSersifDirtyUiState(isDirty);
        return;
    }
    this->sersifTabsBarInitialized = true;
    this->sersifLastRenderedTabs = tabs;
    this->sersifLastRenderedActiveTab = activeEffStr;

    this->sersifLastDirtyUiState = -1;

    if (this->sersifActiveTabLabel) {
        g_object_remove_weak_pointer(G_OBJECT(this->sersifActiveTabLabel),
                                     reinterpret_cast<gpointer*>(&this->sersifActiveTabLabel));
        this->sersifActiveTabLabel = nullptr;
    }
    this->sersifActiveTabBaseName.clear();

    GList* oldChildren = gtk_container_get_children(GTK_CONTAINER(this->sersifProjectTabsList));
    for (GList* it = oldChildren; it != nullptr; it = it->next) {
        gtk_widget_destroy(GTK_WIDGET(it->data));
    }
    g_list_free(oldChildren);

    std::error_code ec;
    for (const auto& tStr: tabs) {
        fs::path tp(std::u8string_view(reinterpret_cast<const char8_t*>(tStr.data()), tStr.size()));
        const bool isActive = !activeEff.empty() && (tp == activeEff || fs::equivalent(tp, activeEff, ec));

        GtkWidget* tabWrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
        gtk_widget_add_css_class(tabWrap, "sersif-proj-tab");
        if (isActive) {
            gtk_widget_add_css_class(tabWrap, "sersif-proj-tab-active");
        }

        GtkWidget* mainBtn = gtk_button_new();
        gtk_widget_set_can_focus(mainBtn, FALSE);
        gtk_widget_add_css_class(mainBtn, "sersif-proj-tab-btn");
        auto u8Full = tp.u8string();
        std::string fullStr(reinterpret_cast<const char*>(u8Full.data()), u8Full.size());
        gtk_widget_set_tooltip_text(mainBtn, fullStr.c_str());

        GtkWidget* h = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
        GtkWidget* ico = gtk_image_new_from_icon_name("sersif-tab-doc", GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 17);
        gtk_box_append(GTK_BOX(h), ico);

        auto u8Stem = tp.stem().u8string();
        std::string stemStr(reinterpret_cast<const char*>(u8Stem.data()), u8Stem.size());
        if (stemStr.empty()) {
            stemStr = _("Draft");
        }
        std::string baseStem = stemStr;
        if (isActive && isDirty) {
            stemStr += " •";
        }
        GtkWidget* lbl = gtk_label_new(stemStr.c_str());
        if (isActive && !this->sersifActiveTabLabel) {
            this->sersifActiveTabBaseName = baseStem;
            this->sersifActiveTabLabel = lbl;
            g_object_add_weak_pointer(G_OBJECT(lbl), reinterpret_cast<gpointer*>(&this->sersifActiveTabLabel));
        }
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 22);
        gtk_widget_add_css_class(lbl, "sersif-proj-tab-lbl");
        gtk_box_append(GTK_BOX(h), lbl);
        gtk_button_set_child(GTK_BUTTON(mainBtn), h);

        using TabAction = std::pair<Control*, fs::path>;
        g_signal_connect_data(
                mainBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* p = static_cast<TabAction*>(d);
                    if (p->first) {
                        if (auto* mw = p->first->getWindow()) {
                            mw->hideNewBoardHub();
                        }
                        p->first->openProjectTab(p->second);
                    }
                }),
                new TabAction(this->control, tp), +[](gpointer d, GClosure*) { delete static_cast<TabAction*>(d); },
                GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(tabWrap), mainBtn, FALSE, FALSE, 0);

        GtkWidget* closeBtn = gtk_button_new_with_label("×");
        gtk_widget_set_can_focus(closeBtn, FALSE);
        gtk_widget_add_css_class(closeBtn, "sersif-proj-tab-close");
        gtk_widget_set_tooltip_text(closeBtn, _("Close tab (auto-saved)"));
        g_signal_connect_data(
                closeBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* p = static_cast<TabAction*>(d);
                    if (p->first) {
                        if (auto* mw = p->first->getWindow()) {
                            mw->hideNewBoardHub();
                        }
                        p->first->closeProjectTab(p->second);
                    }
                }),
                new TabAction(this->control, tp), +[](gpointer d, GClosure*) { delete static_cast<TabAction*>(d); },
                GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(tabWrap), closeBtn, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(this->sersifProjectTabsList), tabWrap, FALSE, FALSE, 0);
    }

    this->syncSersifDirtyUiState(isDirty);
    gtk_widget_show_all(this->sersifProjectTabsList);
}

#include "MainWindow.h"

#include <regex>
#include <tuple>

#include <cairo.h>                  // for cairo_surface_destroy
#include <gdk-pixbuf/gdk-pixbuf.h>  // for gdk_pixbuf_new_fr...
#include <gdk/gdk.h>                // for gdk_screen_get_de...
#include <gio/gio.h>                // for g_cancellable_is_...
#include <gtk/gtkcssprovider.h>     // for gtk_css_provider_...

#include "control/AudioController.h"                    // for AudioController
#include "control/Control.h"                            // for Control
#include "control/DeviceListHelper.h"                   // for getSourceMapping
#include "control/ScrollHandler.h"                      // for ScrollHandler
#include "control/actions/ActionDatabase.h"             // for ActionDatabase
#include "control/jobs/XournalScheduler.h"              // for XournalScheduler
#include "control/layer/LayerController.h"              // for LayerController
#include "control/settings/Settings.h"                  // for Settings
#include "control/settings/SettingsEnums.h"             // for SCROLLBAR_HIDE_HO...
#include "control/zoom/ZoomControl.h"                   // for ZoomControl
#include "gui/FloatingToolbox.h"                        // for FloatingToolbox
#include "gui/GladeGui.h"                               // for GladeGui
#include "gui/PdfFloatingToolbox.h"                     // for PdfFloatingToolbox
#include "gui/SearchBar.h"                              // for SearchBar
#include "gui/Sersif3DOverlayManager.h"                 // for Sersif3DOverlayManager
#include "gui/SersifPdfDockPanel.h"                     // for SersifPdfDockPanel
#include "gui/SersifSmartInkDialog.h"                   // for SersifSelectionBarManager
#include "gui/SersifSettingsModal.h"                    // for SersifSettingsModal
#include "gui/inputdevices/InputEvents.h"               // for INPUT_DEVICE_TOUC...
#include "gui/menus/menubar/Menubar.h"                  // for Menubar
#include "gui/menus/menubar/ToolbarSelectionSubmenu.h"  // for ToolbarSelectionSubmenu
#include "gui/scroll/ScrollHandling.h"                  // for ScrollHandling
#include "gui/sidebar/Sidebar.h"                        // for Sidebar
#include "gui/toolbarMenubar/ToolMenuHandler.h"         // for ToolMenuHandler
#include "gui/toolbarMenubar/model/ToolbarData.h"       // for ToolbarData
#include "gui/toolbarMenubar/model/ToolbarModel.h"      // for ToolbarModel
#include "gui/widgets/SpinPageAdapter.h"                // for SpinPageAdapter
#include "gui/widgets/XournalWidget.h"                  // for gtk_xournal_get_l...
#include "util/GListView.h"                             // for GListView, GListV...
#include "util/GtkUtil.h"                               // for getWidgetDPI
#include "util/PathUtil.h"                              // for getConfigFile
#include "util/StringUtils.h"                           // for char_cast
#include "util/Util.h"                                  // for execInUiThread, npos
#include "util/XojMsgBox.h"                             // for XojMsgBox
#include "util/glib_casts.h"                            // for wrap_for_once_v
#include "util/gtk4_helper.h"                           // for gtk_widget_get_width
#include "util/i18n.h"                                  // for FS, _F
#include "util/raii/CStringWrapper.h"                   // for OwnedCString

#include "GladeSearchpath.h"     // for GladeSearchpath
#include "ToolbarDefinitions.h"  // for TOOLBAR_DEFINITIO...
#include "XournalView.h"         // for XournalView
#include "XournalppCursor.h"     // for XournalppCursor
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

    panedContainerWidget.reset(get("panelMainContents"), xoj::util::ref);
    boxContainerWidget.reset(get("mainContentContainer"), xoj::util::ref);
    mainContentWidget.reset(get("boxContents"), xoj::util::ref);
    sidebarWidget.reset(get("sidebar"), xoj::util::ref);

    loadMainCSS(gladeSearchPath, "sersifboard.css");

    GtkOverlay* overlay = GTK_OVERLAY(get("mainOverlay"));
    this->pdfFloatingToolBox = std::make_unique<PdfFloatingToolbox>(this, overlay);
    this->floatingToolbox = std::make_unique<FloatingToolbox>(this, overlay);

    for (size_t i = 0; i < TOOLBAR_DEFINITIONS_LEN; i++) {
        this->toolbarWidgets[i].reset(get(TOOLBAR_DEFINITIONS[i].guiName), xoj::util::ref);
    }

    initXournalWidget();

    setSidebarVisible(control->getSettings()->isSidebarVisible());

    // Window handler
    g_signal_connect(this->window, "delete-event", xoj::util::wrap_for_g_callback_v<deleteEventCallback>,
                     this->control);
#if GTK_MAJOR_VERSION == 3
    g_signal_connect(this->window, "notify::is-maximized", xoj::util::wrap_for_g_callback_v<windowMaximizedCallback>,
                     this);
#else
    g_signal_connect(this->window, "notify::maximized", xoj::util::wrap_for_g_callback_v<windowMaximizedCallback>,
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
                return false;
            }),
            this);

    // "watch over" all key events (+ Ctrl+Shift+G for VS Code-style Source Control toggle)
    g_signal_connect(this->window, "key-press-event",
                     G_CALLBACK(+[](GtkWidget* w, GdkEvent* e, gpointer selfPtr) -> gboolean {
                         if (e && e->type == GDK_KEY_PRESS) {
                             auto* ke = reinterpret_cast<GdkEventKey*>(e);
                             const guint mods = ke->state & gtk_accelerator_get_default_mod_mask();
                             if ((mods & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) == (GDK_CONTROL_MASK | GDK_SHIFT_MASK) &&
                                 (ke->keyval == GDK_KEY_G || ke->keyval == GDK_KEY_g)) {
                                 if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                     if (mw->control && mw->control->getSidebar()) {
                                         mw->control->getSidebar()->toggleGitSidebar();
                                         return TRUE;
                                     }
                                 }
                             } else if ((mods & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) ==
                                                (GDK_CONTROL_MASK | GDK_SHIFT_MASK) &&
                                        (ke->keyval == GDK_KEY_X || ke->keyval == GDK_KEY_x)) {
                                 if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                     if (mw->control && mw->control->getSidebar()) {
                                         mw->control->getSidebar()->toggleExtensionsSidebar();
                                         return TRUE;
                                     }
                                 }
                             }
                         }
                         return gtk_window_propagate_key_event(GTK_WINDOW(w), reinterpret_cast<GdkEventKey*>(e));
                     }),
                     this);
    g_signal_connect(this->window, "key-release-event",
                     G_CALLBACK(+[](GtkWidget* w, GdkEvent* e, gpointer) -> gboolean {
                         return gtk_window_propagate_key_event(GTK_WINDOW(w), reinterpret_cast<GdkEventKey*>(e));
                     }),
                     nullptr);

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

    initPdfWorkspace();
    initSersifStudioChrome();

    // need to create tool buttons registered in plugins, so they can be added to toolbars
    control->registerPluginToolButtons(this->toolbar.get());

    createToolbar();

    control->syncAdaptivePaletteToCurrentPage();

    setToolbarVisible(control->getSettings()->isToolbarVisible());
}

GMenuModel* MainWindow::getMenuModel() const { return menubar->getModel(); }

MainWindow::~MainWindow() {
    if (this->sersifActiveTabLabel) {
        g_object_remove_weak_pointer(G_OBJECT(this->sersifActiveTabLabel),
                                     reinterpret_cast<gpointer*>(&this->sersifActiveTabLabel));
        this->sersifActiveTabLabel = nullptr;
    }
    this->sersifSelectionBarManager.reset();
    this->sersif3DOverlayManager.reset();
    this->sersifExtDetailPanel.reset();
    this->sersifPdfPanel.reset();
    this->pdfXournal.reset();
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

struct ThemeProperties {
    bool dark;
    bool darkSuffix;
    std::string rootname;  ///< Name without any putative -dark suffix
};
static ThemeProperties getThemeProperties(GtkWidget* w) {
    xoj::util::OwnedCString name;
    [[maybe_unused]] bool useEnv = false;
    // Gtk prioritizes GTK_THEME over GtkSettings content
    // cf https://gitlab.gnome.org/GNOME/gtk/blob/90d84a2af8b367bd5a5312b3fa3b67563462c0ef/gtk/gtksettings.c#L1567-L1622
    if (auto* p = g_getenv("GTK_THEME")) {
        *(name.contentReplacer()) = g_strdup(p);
        useEnv = true;
    } else {
        g_object_get(gtk_widget_get_settings(w), "gtk-theme-name", name.contentReplacer(), nullptr);
    }

    // Try to figure out if the theme is dark or light
    // Some themes handle their dark variant via "gtk-application-prefer-dark-theme" while other just append "-dark"
    const std::regex nameparser("([a-zA-Z0-9_\\.-]+?)([:-][dD]ark)?");
    std::cmatch sm;
    std::regex_match(name.get(), sm, nameparser);

    ThemeProperties props;
    if (sm.size() < 3) {
        g_warning("Fails to extract theme root name from: \"%s\"", name.get());
        props.rootname = name.get();
        props.darkSuffix = false;
    } else {
        props.rootname = sm[1];
        props.darkSuffix = sm[2].length() > 0;
    }
    gboolean dark = false;

#ifdef __APPLE__
    if (!useEnv) {
        CFStringRef interfaceStyle =
                (CFStringRef)CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesCurrentApplication);
        if (interfaceStyle) {
            char buffer[128];
            if (CFStringGetCString(interfaceStyle, buffer, sizeof(buffer), kCFStringEncodingUTF8)) {
                std::string style = buffer;
                if (auto pos = style.find("Dark"); pos != std::string::npos) {
                    dark = true;
                }
            }
        }
    }
#else
    g_object_get(gtk_widget_get_settings(w), "gtk-application-prefer-dark-theme", &dark, nullptr);
#endif

    g_debug("Extracted theme info: Name = %s, rootname = %s, dark = %s", name.get(), props.rootname.c_str(),
            dark ? "true" : "false");

    props.dark = props.darkSuffix || dark;  // Some themes handle their dark variant via this setting

    return props;
}

void MainWindow::updateColorscheme() {
    g_signal_handlers_block_by_func(gtk_widget_get_settings(this->window),
                                    reinterpret_cast<gpointer>(G_CALLBACK(themeCallback)), this);
    auto variant = control->getSettings()->getThemeVariant();
    if (variant == THEME_VARIANT_USE_SYSTEM) {
        gtk_settings_reset_property(gtk_widget_get_settings(this->window), "gtk-application-prefer-dark-theme");
        if (modifiedGtkSettingsTheme) {
            // Some bug in Gtk makes an infinite loop despite us blocking the signals
            gtk_settings_reset_property(gtk_widget_get_settings(this->window), "gtk-theme-name");
            modifiedGtkSettingsTheme = false;
        }
    }
    auto props = getThemeProperties(this->window);

    this->darkMode = (props.dark && variant != THEME_VARIANT_FORCE_LIGHT) || variant == THEME_VARIANT_FORCE_DARK;

    // Set up icons
    {
        const auto uiPath = this->getGladeSearchPath()->getFirstSearchPath();
        const auto lightColorIcons = (uiPath / "iconsColor-light");
        const auto darkColorIcons = (uiPath / "iconsColor-dark");
        const auto lightLucideIcons = (uiPath / "iconsLucide-light");
        const auto darkLucideIcons = (uiPath / "iconsLucide-dark");

        // icon load order from lowest priority to highest priority
        std::vector<fs::path> iconLoadOrder = {};
        const auto chosenTheme = control->getSettings()->getIconTheme();
        switch (chosenTheme) {
            case ICON_THEME_COLOR:
                iconLoadOrder = {darkLucideIcons, lightLucideIcons, darkColorIcons, lightColorIcons};
                break;
            case ICON_THEME_LUCIDE:
                iconLoadOrder = {darkColorIcons, lightColorIcons, darkLucideIcons, lightLucideIcons};
                break;
            default:
                g_message("Unknown icon theme!");
        }

        const std::string& sersifTheme = control->getSettings()->getSersifTheme();
        const bool preferLightStrokeIcons = (sersifTheme != "light");
        if (preferLightStrokeIcons) {
            for (size_t i = 0; 2 * i + 1 < iconLoadOrder.size(); ++i) {
                std::swap(iconLoadOrder[2 * i], iconLoadOrder[2 * i + 1]);
            }
        }

        GtkIconTheme* iconTheme = gtk_icon_theme_get_default();
        gchar** existingPaths = nullptr;
        gint existingCount = 0;
        gtk_icon_theme_get_search_path(iconTheme, &existingPaths, &existingCount);
        std::vector<std::string> rebuiltPaths;
        // Highest priority first when calling gtk_icon_theme_set_search_path
        for (auto it = iconLoadOrder.rbegin(); it != iconLoadOrder.rend(); ++it) {
            rebuiltPaths.emplace_back(char_cast(it->u8string().c_str()));
        }
        if (existingPaths) {
            for (gint i = 0; i < existingCount; ++i) {
                std::string p(existingPaths[i]);
                if (p.find("iconsColor-") == std::string::npos && p.find("iconsLucide-") == std::string::npos) {
                    rebuiltPaths.emplace_back(std::move(p));
                }
            }
            g_strfreev(existingPaths);
        }
        std::vector<const gchar*> cPaths;
        cPaths.reserve(rebuiltPaths.size());
        for (const auto& s: rebuiltPaths) {
            cPaths.push_back(s.c_str());
        }
        gtk_icon_theme_set_search_path(iconTheme, cPaths.data(), static_cast<gint>(cPaths.size()));
    }

    GtkStyleContext* context = gtk_widget_get_style_context(GTK_WIDGET(this->window));

    if (this->darkMode) {
        gtk_style_context_add_class(context, "darkMode");
        g_object_set(gtk_widget_get_settings(this->window), "gtk-application-prefer-dark-theme", true, nullptr);
    } else {
        gtk_style_context_remove_class(context, "darkMode");
        g_object_set(gtk_widget_get_settings(this->window), "gtk-application-prefer-dark-theme", false, nullptr);
        if (props.darkSuffix) {  // The active theme is all dark. Remove the trailing "-dark"
            g_object_set(gtk_widget_get_settings(this->window), "gtk-theme-name", props.rootname.c_str(), nullptr);
            modifiedGtkSettingsTheme = true;
        }
    }

    {
        gchar* name = nullptr;
        g_object_get(gtk_widget_get_settings(this->window), "gtk-theme-name", &name, nullptr);
        g_debug("Theme name: %s", name);
        g_debug("Modified in GtkSettings: %s", modifiedGtkSettingsTheme ? "true" : "false");
        g_free(name);
        gboolean gtkdark = true;
        g_object_get(gtk_widget_get_settings(this->window), "gtk-application-prefer-dark-theme", &gtkdark, nullptr);
        g_debug("Theme variant: %s", gtkdark ? "dark" : "light");
        g_debug("Icon theme: %s", iconThemeToString(control->getSettings()->getIconTheme()));
    }
    g_signal_handlers_unblock_by_func(gtk_widget_get_settings(this->window), reinterpret_cast<gpointer>(themeCallback),
                                      this);
}

void MainWindow::initXournalWidget() {
    winXournal = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(winXournal), GTK_POLICY_EXTERNAL, GTK_POLICY_EXTERNAL);
    gtk_widget_set_visible(gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(winXournal)), FALSE);
    gtk_widget_set_visible(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(winXournal)), FALSE);

    setGtkTouchscreenScrollingForDeviceMapping();

    gtk_box_append(GTK_BOX(get("boxContents")), winXournal);

    scrollHandling = std::make_unique<ScrollHandling>(GTK_SCROLLED_WINDOW(winXournal));

    this->xournal = std::make_unique<XournalView>(winXournal, control, scrollHandling.get());

    control->getZoomControl()->initZoomHandler(this->window, winXournal, xournal.get(), control);
    gtk_widget_show_all(winXournal);

    if (GtkWidget* w = this->xournal->getWidget()) {
        gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_FOCUS_CHANGE_MASK);
        g_signal_connect(w, "enter-notify-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(false);
                             }
                             return FALSE;
                         }),
                         this);
        g_signal_connect(w, "focus-in-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventFocus*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(false);
                             }
                             return FALSE;
                         }),
                         this);
    }
}

void MainWindow::initPdfWorkspace() {
    if (this->pdfControl) {
        return;
    }
    this->pdfControl = std::make_unique<Control>(this->control, this);
    this->winPdfXournal = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->winPdfXournal), GTK_POLICY_EXTERNAL, GTK_POLICY_EXTERNAL);
    gtk_widget_set_visible(gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(this->winPdfXournal)), FALSE);
    gtk_widget_set_visible(gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(this->winPdfXournal)), FALSE);

    InputDeviceClass touchscreenClass =
            DeviceListHelper::getSourceMapping(GDK_SOURCE_TOUCHSCREEN, this->control->getSettings());
    bool touchScroll =
            touchscreenClass == INPUT_DEVICE_TOUCHSCREEN && !this->control->getSettings()->getTouchDrawingEnabled();
    if (!this->control->getSettings()->getGtkTouchInertialScrollingEnabled()) {
        touchScroll = false;
    }
    gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(this->winPdfXournal), touchScroll);

    this->pdfScrollHandling = std::make_unique<ScrollHandling>(GTK_SCROLLED_WINDOW(this->winPdfXournal));
    this->pdfXournal =
            std::make_unique<XournalView>(this->winPdfXournal, this->pdfControl.get(), this->pdfScrollHandling.get());
    this->pdfControl->getZoomControl()->initZoomHandler(this->window, this->winPdfXournal, this->pdfXournal.get(),
                                                        this->pdfControl.get());
    this->pdfControl->initSecondaryWindow(this);

    if (GtkWidget* w = this->pdfXournal->getWidget()) {
        gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_FOCUS_CHANGE_MASK);
        g_signal_connect(w, "enter-notify-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(true);
                             }
                             return FALSE;
                         }),
                         this);
        g_signal_connect(w, "focus-in-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEventFocus*, gpointer selfPtr) -> gboolean {
                             if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                 mw->setFocusedCanvas(true);
                             }
                             return FALSE;
                         }),
                         this);
    }

    gtk_widget_show_all(this->winPdfXournal);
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
    gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(winXournal), enabled);
    if (winPdfXournal) {
        gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(winPdfXournal), enabled);
    }
}

auto MainWindow::getLayout() const -> Layout* { return this->getXournal()->getLayout(); }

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
        win->getActiveControl()->clipboardPasteText(reinterpret_cast<const char*>(text));

        g_free(text);
        gtk_drag_finish(dragContext, true, false, time);
        return;
    }

    xoj::util::GObjectSPtr<GdkPixbuf> image(gtk_selection_data_get_pixbuf(data), xoj::util::adopt);
    if (image) {
        win->getActiveControl()->clipboardPasteImage(image.get());

        gtk_drag_finish(dragContext, true, false, time);
        return;
    }

    gchar** uris = gtk_selection_data_get_uris(data);
    if (uris) {
        for (int i = 0; uris[i] != nullptr && i < 3; i++) {
            const char* uri = uris[i];

            GCancellable* cancel = g_cancellable_new();
            auto cancelTimeout = g_timeout_add(3000, xoj::util::wrap_for_once_v<cancellable_cancel>, cancel);

            xoj::util::GObjectSPtr<GFile> file(g_file_new_for_uri(uri), xoj::util::adopt);
            GError* err = nullptr;
            GFileInputStream* in = g_file_read(file.get(), cancel, &err);
            if (g_cancellable_is_cancelled(cancel)) {
                continue;
            }

            if (err == nullptr) {
                xoj::util::GObjectSPtr<GdkPixbuf> pixbuf(
                        gdk_pixbuf_new_from_stream(G_INPUT_STREAM(in), cancel, nullptr), xoj::util::adopt);
                if (g_cancellable_is_cancelled(cancel)) {
                    continue;
                }
                g_input_stream_close(G_INPUT_STREAM(in), cancel, nullptr);
                if (g_cancellable_is_cancelled(cancel)) {
                    continue;
                }

                if (pixbuf) {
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
    hideCanvasScrollbars(this->winXournal);
    hideCanvasScrollbars(this->winPdfXournal);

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
                    xoj::util::wrap_for_g_callback_v<invertPanedPosition>, signal_id,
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

auto MainWindow::getXournal() const -> XournalView* {
    if (this->activeCanvasIsPdf && this->pdfPanelVisible && this->pdfXournal) {
        return this->pdfXournal.get();
    }
    return this->xournal.get();
}

auto MainWindow::getBoardXournal() const -> XournalView* { return this->xournal.get(); }

auto MainWindow::getPdfXournal() const -> XournalView* { return this->pdfXournal.get(); }

auto MainWindow::getXournalFor(const Control* ctrl) const -> XournalView* {
    if (ctrl && this->pdfControl && ctrl == this->pdfControl.get()) {
        return this->pdfXournal.get();
    }
    return this->xournal.get();
}

auto MainWindow::getActiveControl() const -> Control* {
    if (this->activeCanvasIsPdf && this->pdfPanelVisible && this->pdfControl) {
        return this->pdfControl.get();
    }
    return this->control;
}

void MainWindow::setFocusedCanvas(bool isPdf) {
    bool wantPdf = isPdf && this->pdfPanelVisible && this->pdfControl && this->pdfXournal;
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
        it = std::find_if(toolbars.begin(), toolbars.end(),
                          [](const auto& d) { return d->getId() == "Sersif Studio Blackboard"; });
    }
    if (it == toolbars.end()) {
        it = std::find_if(toolbars.begin(), toolbars.end(), [](const auto& d) { return d->getId() == "Portrait"; });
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
            gtk_label_set_text(GTK_LABEL(this->sersifAutosaveStatusLbl), "● Modification…");
            gtk_widget_remove_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-saved");
            gtk_widget_add_css_class(this->sersifAutosaveStatusLbl, "sersif-autosave-pending");
        } else {
            gtk_label_set_text(GTK_LABEL(this->sersifAutosaveStatusLbl), "✓ Auto-save");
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
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(headerBar), TRUE);
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(headerBar), ":minimize,maximize,close");
    this->sersifHeaderBar = headerBar;

    // Gauche : Logo officiel Sersif Académie + Titre "Sersif Board" + Menu (File, Edit, View, ...)
    GtkWidget* brandLeft = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(brandLeft, GTK_ALIGN_CENTER);

    GtkWidget* logoWidget = nullptr;
    if (auto* sp = this->getGladeSearchPath()) {
        fs::path logoPath = sp->findFile("pixmaps", "ma.sersifacademie.sersifboard.png");
        if (!logoPath.empty() && fs::exists(logoPath)) {
            GError* err = nullptr;
            const int iconPx = 28;
            const int scaleFactor = std::max(2, gtk_widget_get_scale_factor(headerBar));
            xoj::util::GObjectSPtr<GdkPixbuf> pb(
                    gdk_pixbuf_new_from_file_at_scale(
                            logoPath.string().c_str(), iconPx * scaleFactor, iconPx * scaleFactor, TRUE, &err),
                    xoj::util::adopt);
            if (err) {
                g_error_free(err);
            }
            if (pb) {
                if (cairo_surface_t* surface = gdk_cairo_surface_create_from_pixbuf(pb.get(), scaleFactor, nullptr)) {
                    logoWidget = gtk_image_new_from_surface(surface);
                    cairo_surface_destroy(surface);
                } else {
                    logoWidget = gtk_image_new_from_pixbuf(pb.get());
                }
            }
        }
    }
    if (!logoWidget) {
        logoWidget = gtk_image_new_from_icon_name("xopp-tool-pencil", GTK_ICON_SIZE_MENU);
    }
    gtk_widget_set_name(logoWidget, "sersifBrandEmblem");
    gtk_widget_set_valign(logoWidget, GTK_ALIGN_CENTER);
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
    }

    // Fusionner la barre supérieure (#tbTop1) directement dans le HeaderBar (réduit l'en-tête à 2 lignes)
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

    // Droite : Paramètres Studio + Exporter PDF + Bouton Sersif AI (sans titre document encombrant)
    GtkWidget* btnSettings = gtk_button_new();
    gtk_button_set_image(GTK_BUTTON(btnSettings),
                         gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR));
    gtk_button_set_always_show_image(GTK_BUTTON(btnSettings), TRUE);
    gtk_widget_set_can_focus(btnSettings, false);
    gtk_widget_set_tooltip_text(btnSettings, "Paramètres & Thèmes Sersif Studio");
    gtk_widget_add_css_class(btnSettings, "sersif-hdr-gear-btn");
    g_signal_connect_swapped(btnSettings, "clicked",
                             G_CALLBACK(+[](MainWindow* mw) { mw->showSersifSettingsModal(); }), this);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), btnSettings);

    GtkWidget* btnExport = gtk_button_new_with_label("Exporter PDF");
    gtk_widget_set_can_focus(btnExport, false);
    gtk_widget_set_tooltip_text(btnExport, "Exporter le document actif (Tableau ou PDF) en PDF");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(btnExport), "win.export-as-pdf");
    gtk_widget_add_css_class(btnExport, "sersif-brand-cta");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), btnExport);

    this->sersifPdfToggleBtn = gtk_toggle_button_new_with_label("📄 PDF");
    gtk_widget_set_can_focus(this->sersifPdfToggleBtn, false);
    gtk_widget_set_tooltip_text(this->sersifPdfToggleBtn,
                                "Ouvrir / annoter un document PDF côte-à-côte (redimensionnable)");
    gtk_widget_add_css_class(this->sersifPdfToggleBtn, "sersif-pdf-toggle-btn");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), this->sersifPdfToggleBtn);

    // Unified region capture button placed neatly in HeaderBar beside PDF (away from Pen tool)
    this->sersifCaptureBtn = gtk_toggle_button_new();
    GtkWidget* capIcon = gtk_image_new_from_icon_name("edit-cut-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(capIcon), 16);
    gtk_button_set_image(GTK_BUTTON(this->sersifCaptureBtn), capIcon);
    gtk_button_set_always_show_image(GTK_BUTTON(this->sersifCaptureBtn), TRUE);
    gtk_widget_set_can_focus(this->sersifCaptureBtn, FALSE);
    gtk_widget_add_css_class(this->sersifCaptureBtn, "sersif-pdf-toggle-btn");
    gtk_widget_add_css_class(this->sersifCaptureBtn, "sersif-capture-tool-btn");
    gtk_widget_set_tooltip_text(this->sersifCaptureBtn, "Découper et déplacer une zone (Tableau ↔ PDF)");
    g_signal_connect(this->sersifCaptureBtn, "toggled",
                     G_CALLBACK(+[](GtkToggleButton* b, gpointer selfPtr) {
                         auto* mw = static_cast<MainWindow*>(selfPtr);
                         if (!mw || mw->sersifSyncingCaptureBtn || !mw->sersifPdfPanel) {
                             return;
                         }
                         if (gtk_toggle_button_get_active(b)) {
                             mw->sersifPdfPanel->startUnifiedCapture();
                         } else {
                             mw->sersifPdfPanel->cancelActiveCrop();
                         }
                     }),
                     this);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(headerBar), this->sersifCaptureBtn);

    this->sersifDocLabel = nullptr;

    // Envelopper #tbTop2 dans une rangée horizontale pour loger le dock Plein Écran (visible uniquement en mode F11)
    if (GtkWidget* tbTop2 = get("tbTop2")) {
        if (GtkWidget* tbParent = gtk_widget_get_parent(tbTop2)) {
            gint tbPos = 1;
            gtk_container_child_get(GTK_CONTAINER(tbParent), tbTop2, "position", &tbPos, nullptr);

            GtkWidget* top2Row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            gtk_widget_set_name(top2Row, "sersifTop2Row");
            gtk_widget_set_hexpand(top2Row, TRUE);

            g_object_ref(tbTop2);
            gtk_container_remove(GTK_CONTAINER(tbParent), tbTop2);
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

            addFsActionBtn("xopp-document-save", _("Save"), Action::SAVE);
            addFsActionBtn("xopp-edit-undo", _("Undo"), Action::UNDO);
            addFsActionBtn("xopp-edit-redo", _("Redo"), Action::REDO);
            addFsSep();
            addFsActionBtn("xopp-page-add", _("Insert Page After"), Action::NEW_PAGE_AFTER);
            addFsActionBtn("xopp-page-delete", _("Delete Page"), Action::DELETE_PAGE);
            addFsActionBtn("xopp-document-export-pdf", _("Export as PDF"), Action::EXPORT_AS_PDF);
            addFsSep();

            GtkWidget* fsSettingsBtn = gtk_button_new();
            GtkWidget* fsGearImg = gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_widget_show(fsGearImg);
            gtk_button_set_image(GTK_BUTTON(fsSettingsBtn), fsGearImg);
            gtk_button_set_always_show_image(GTK_BUTTON(fsSettingsBtn), TRUE);
            gtk_widget_set_can_focus(fsSettingsBtn, FALSE);
            gtk_widget_set_tooltip_text(fsSettingsBtn, "Paramètres & Thèmes Sersif Studio");
            gtk_widget_add_css_class(fsSettingsBtn, "sersif-fs-btn");
            g_signal_connect_swapped(fsSettingsBtn, "clicked",
                                     G_CALLBACK(+[](MainWindow* mw) { mw->showSersifSettingsModal(); }), this);
            gtk_widget_show(fsSettingsBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsSettingsBtn, FALSE, FALSE, 0);

            GtkWidget* fsPdfBtn = gtk_toggle_button_new_with_label("📄 PDF");
            gtk_widget_set_can_focus(fsPdfBtn, FALSE);
            gtk_widget_set_tooltip_text(fsPdfBtn, "Ouvrir / annoter un document PDF côte-à-côte");
            gtk_widget_add_css_class(fsPdfBtn, "sersif-pdf-toggle-btn");
            gtk_widget_show(fsPdfBtn);
            gtk_box_pack_start(GTK_BOX(fsDock), fsPdfBtn, FALSE, FALSE, 0);
            this->sersifFsPdfBtn = fsPdfBtn;

            g_signal_connect(fsPdfBtn, "toggled",
                             G_CALLBACK(+[](GtkToggleButton* btn, gpointer selfPtr) {
                                 if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                                     mw->onPdfDockButtonToggled(btn);
                                 }
                             }),
                             this);

            GtkWidget* fsExitBtn = gtk_button_new_with_label("Quitter");
            GtkWidget* fsExitImg = gtk_image_new_from_icon_name("xopp-fullscreen", GTK_ICON_SIZE_MENU);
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
            gtk_widget_set_tooltip_text(newTabBtn, "Nouvel onglet / projet (Ctrl+N)");
            g_signal_connect_swapped(newTabBtn, "clicked",
                                     G_CALLBACK(+[](MainWindow* mw) {
                                         if (mw && mw->control) {
                                             mw->control->createNewProjectTab();
                                         }
                                     }),
                                     this);
            gtk_box_pack_start(GTK_BOX(projBar), newTabBtn, FALSE, FALSE, 0);

            GtkWidget* autoPill = gtk_label_new("✓ Auto-save");
            gtk_widget_add_css_class(autoPill, "sersif-autosave-pill");
            gtk_widget_set_tooltip_text(autoPill, "Sauvegarde automatique active (toutes les 12 s & à la fermeture)");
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
                         return FALSE;
                     }),
                     this);

    this->sersifPdfPanedWidget.reset(gtk_paned_new(GTK_ORIENTATION_HORIZONTAL), xoj::util::adopt);
    gtk_widget_set_name(this->sersifPdfPanedWidget.get(), "sersifPdfPaned");
    gtk_paned_set_wide_handle(GTK_PANED(this->sersifPdfPanedWidget.get()), TRUE);
    g_signal_connect(this->sersifPdfPanedWidget.get(), "notify::position",
                     G_CALLBACK(+[](GObject*, GParamSpec*, gpointer selfPtr) {
                         auto* mw = static_cast<MainWindow*>(selfPtr);
                         if (!mw || !mw->pdfPanelVisible) {
                             return;
                         }
                         fitControlToPaneWidth(mw->control);
                         fitControlToPaneWidth(mw->pdfControl.get());
                     }),
                     this);

    this->sersifPdfPanel = std::make_unique<SersifPdfDockPanel>(
            this, this->control, this->pdfControl.get(), this->winPdfXournal, this->pdfXournal.get(), [this]() {
                if (this->sersifPdfToggleBtn) {
                    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->sersifPdfToggleBtn), FALSE);
                } else {
                    this->setPdfPanelVisible(false);
                }
            });

    g_signal_connect(this->sersifPdfToggleBtn, "toggled",
                     G_CALLBACK(+[](GtkToggleButton* btn, gpointer selfPtr) {
                         if (auto* mw = static_cast<MainWindow*>(selfPtr)) {
                             mw->onPdfDockButtonToggled(btn);
                         }
                     }),
                     this);

    gtk_widget_show_all(headerBar);
    gtk_window_set_titlebar(GTK_WINDOW(this->window), headerBar);
    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(this->window), FALSE);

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

    // Tiroir latéral fluide (#sersifSidebarRevealer)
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

            g_signal_connect(
                    rev, "notify::child-revealed", G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer selfPtr) {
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

    // Wrap main canvas in GtkOverlay (#sersifCanvasOverlay) for region capture tool (without drawer arrow button)
    if (this->winXournal && this->mainContentWidget) {
        if (GtkWidget* boxParent = gtk_widget_get_parent(this->winXournal);
            boxParent && !GTK_IS_OVERLAY(boxParent)) {
            GtkWidget* overlay = gtk_overlay_new();
            gtk_widget_set_name(overlay, "sersifCanvasOverlay");
            gtk_widget_set_hexpand(overlay, TRUE);
            gtk_widget_set_vexpand(overlay, TRUE);

            g_object_ref(this->winXournal);
            gtk_container_remove(GTK_CONTAINER(boxParent), this->winXournal);
            gtk_container_add(GTK_CONTAINER(overlay), this->winXournal);
            g_object_unref(this->winXournal);

            gtk_box_pack_start(GTK_BOX(boxParent), overlay, TRUE, TRUE, 0);
            gtk_widget_show_all(overlay);
            this->sersifCanvasOverlay = overlay;
        } else if (boxParent && GTK_IS_OVERLAY(boxParent)) {
            this->sersifCanvasOverlay = boxParent;
        }
    }

    if (this->sersifCanvasOverlay) {
        this->sersif3DOverlayManager = std::make_unique<Sersif3DOverlayManager>(this, this->control);
        this->sersifSelectionBarManager = std::make_unique<SersifSelectionBarManager>(this, this->control);
    }

    applySersifTheme(this->control->getSettings()->getSersifTheme(), false);
}

void MainWindow::applySersifTheme(const std::string& rawThemeId, bool updateCanvasBg) {
    if (!this->window || !this->control) {
        return;
    }
    const std::string themeId =
            (rawThemeId == "cyan" || rawThemeId == "violet" || rawThemeId == "gold" || rawThemeId == "light" ||
             rawThemeId == "dark" || rawThemeId == "crimson") ?
                    rawThemeId :
                    std::string("crimson");

    Settings* settings = this->control->getSettings();
    settings->setSersifTheme(themeId);

    GtkStyleContext* ctx = gtk_widget_get_style_context(GTK_WIDGET(this->window));
    for (const char* cls: {"sersif-theme-crimson", "sersif-theme-cyan", "sersif-theme-violet", "sersif-theme-gold",
                           "sersif-theme-light", "sersif-theme-dark"}) {
        gtk_style_context_remove_class(ctx, cls);
    }
    gtk_style_context_add_class(ctx, ("sersif-theme-" + themeId).c_str());

    Color bgCol{0x22050eU};
    Color selCol{0xbe123cU};
    if (themeId == "cyan") {
        bgCol = Color{0x031820U};
        selCol = Color{0x0891b2U};
    } else if (themeId == "violet") {
        bgCol = Color{0x140529U};
        selCol = Color{0x7c3aedU};
    } else if (themeId == "gold") {
        bgCol = Color{0x180d03U};
        selCol = Color{0xd97706U};
    } else if (themeId == "light") {
        bgCol = Color{0xeef1f5U};
        selCol = Color{0x2563ebU};
    } else if (themeId == "dark") {
        bgCol = Color{0x0d1117U};
        selCol = Color{0x38bdf8U};
    }

    auto isThemeDefaultBg = [](uint32_t c) {
        const uint32_t rgb = c & 0x00FFFFFFU;
        return rgb == 0x22050eU || rgb == 0x031820U || rgb == 0x140529U || rgb == 0x180d03U || rgb == 0xeef1f5U ||
               rgb == 0x0d1117U;
    };
    auto isThemeDefaultBorder = [](uint32_t c) {
        const uint32_t rgb = c & 0x00FFFFFFU;
        return rgb == 0xbe123cU || rgb == 0x0891b2U || rgb == 0x7c3aedU || rgb == 0xd97706U || rgb == 0x2563ebU ||
               rgb == 0x38bdf8U || rgb == 0xFF0000U;
    };

    if (updateCanvasBg) {
        settings->setBackgroundColor(bgCol);
        settings->setBorderColor(selCol);
        updateColorscheme();
        reloadToolbars();
        if (this->winXournal) {
            gtk_widget_queue_draw(this->winXournal);
        }
        if (this->winPdfXournal) {
            gtk_widget_queue_draw(this->winPdfXournal);
        }
        gtk_widget_queue_draw(this->window);
    } else {
        if (isThemeDefaultBg(uint32_t(settings->getBackgroundColor()))) {
            settings->setBackgroundColor(bgCol);
        }
        if (isThemeDefaultBorder(uint32_t(settings->getBorderColor()))) {
            settings->setBorderColor(selCol);
        }
    }

    applySersifGlobalThemeCss(themeId);
}

void MainWindow::applySersifGlobalThemeCss(const std::string& themeId) {
    struct Palette {
        const char* surface;
        const char* surfaceAlt;
        const char* headerBg;
        const char* border;
        const char* textPrimary;
        const char* textMuted;
        const char* accent;
        const char* accentHover;
        const char* linkCol;
        const char* btnBg;
        const char* hoverBg;
        const char* inputBg;
        const char* menuBg;
        const char* menuText;
        const char* menuAccel;
        const char* menuHoverBg;
        const char* menuHoverText;
        const char* menuDisabled;
        const char* tooltipBg;
        const char* tooltipText;
        const char* checkUnchecked;
        const char* switchOff;
    };

    Palette p{};
    if (themeId == "cyan") {
        p = {"#051d27", "#03141b", "#072836", "rgba(34, 211, 238, 0.24)", "#ecfeff", "#67e8f9",
             "#0891b2", "#06b6d4", "#22d3ee", "#093040", "rgba(6, 182, 212, 0.22)", "#031218",
             "#062430", "#ecfeff", "#67e8f9", "rgba(8, 145, 178, 0.36)", "#ffffff", "#4b7b8a",
             "#041821", "#ecfeff", "#093040", "rgba(255, 255, 255, 0.16)"};
    } else if (themeId == "violet") {
        p = {"#17092b", "#100520", "#220d3f", "rgba(192, 132, 252, 0.24)", "#faf5ff", "#d8b4fe",
             "#7c3aed", "#8b5cf6", "#c084fc", "#28104a", "rgba(139, 92, 246, 0.24)", "#0d0419",
             "#1d0b36", "#faf5ff", "#c4b5fd", "rgba(124, 58, 237, 0.36)", "#ffffff", "#6d5b8a",
             "#120624", "#faf5ff", "#28104a", "rgba(255, 255, 255, 0.16)"};
    } else if (themeId == "gold") {
        p = {"#1b1005", "#120a03", "#291807", "rgba(251, 191, 36, 0.24)", "#fffbeb", "#fcd34d",
             "#d97706", "#f59e0b", "#fbbf24", "#321e08", "rgba(217, 119, 6, 0.24)", "#100902",
             "#221406", "#fffbeb", "#fcd34d", "rgba(217, 119, 6, 0.34)", "#ffffff", "#856d47",
             "#160c04", "#fffbeb", "#321e08", "rgba(255, 255, 255, 0.16)"};
    } else if (themeId == "light") {
        p = {"#f8fafc", "#f1f5f9", "#ffffff", "#cbd5e1", "#0f172a", "#64748b",
             "#2563eb", "#1d4ed8", "#2563eb", "#ffffff", "#eff6ff", "#ffffff",
             "#ffffff", "#0f172a", "#64748b", "#eff6ff", "#1d4ed8", "#94a3b8",
             "#0f172a", "#f8fafc", "#ffffff", "#cbd5e1"};
    } else if (themeId == "dark") {
        p = {"#161b22", "#0d1117", "#0d1117", "rgba(148, 163, 184, 0.22)", "#f8fafc", "#94a3b8",
             "#0284c7", "#38bdf8", "#38bdf8", "#21262d", "rgba(56, 189, 248, 0.18)", "#0d1117",
             "#161b22", "#f8fafc", "#94a3b8", "rgba(56, 189, 248, 0.20)", "#ffffff", "#64748b",
             "#0d1117", "#f8fafc", "#0d1117", "rgba(255, 255, 255, 0.18)"};
    } else {
        // crimson ("Sang de Gazelle")
        p = {"#1d060e", "#14040a", "#2a0814", "rgba(251, 113, 133, 0.24)", "#fff1f2", "#fda4af",
             "#e11d48", "#f43f5e", "#fb7185", "#330a18", "rgba(225, 29, 72, 0.24)", "#120308",
             "#230711", "#fff1f2", "#fda4af", "rgba(225, 29, 72, 0.34)", "#ffffff", "#8f5b69",
             "#18040b", "#fff1f2", "#330a18", "rgba(255, 255, 255, 0.16)"};
    }

    std::string css;
    css.reserve(4096);
    css += std::string("menu, contextmenu, popover.menu { background-color: ") + p.menuBg +
           "; background-image: none; border: 1px solid " + p.border +
           "; border-radius: 12px; padding: 6px; }\n";
    css += std::string("menu menuitem, popover.menu modelbutton { color: ") + p.menuText +
           "; background-color: transparent; background-image: none; border-radius: 8px; padding: 6px 12px; }\n";
    css += std::string("menu menuitem label, menu menuitem arrow, menu menuitem image, popover.menu modelbutton label { color: ") +
           p.menuText + "; }\n";
    css += std::string("menu menuitem accelerator { color: ") + p.menuAccel + "; font-size: 11.5px; }\n";
    css += std::string("menu menuitem:hover, popover.menu modelbutton:hover { background-color: ") + p.menuHoverBg +
           "; background-image: none; color: " + p.menuHoverText + "; }\n";
    css += std::string("menu menuitem:hover label, menu menuitem:hover arrow, menu menuitem:hover image, menu menuitem:hover accelerator, popover.menu modelbutton:hover label { color: ") +
           p.menuHoverText + "; }\n";
    css += std::string("menu menuitem:disabled label, menu menuitem:disabled accelerator, popover.menu modelbutton:disabled label { color: ") +
           p.menuDisabled + "; }\n";
    css += std::string("menu separator, popover.menu separator { background-color: ") + p.border +
           "; margin: 5px 8px; min-height: 1px; }\n";
    css += std::string("menu menuitem check:checked, menu menuitem radio:checked { color: ") + p.accent + "; }\n";

    css += std::string("tooltip, tooltip.background { background-color: ") + p.tooltipBg +
           "; background-image: none; color: " + p.tooltipText + "; border: 1px solid " + p.border +
           "; border-radius: 9px; padding: 5px 10px; }\n";
    css += std::string("tooltip label { color: ") + p.tooltipText + "; font-size: 12px; }\n";

    css += std::string("dialog, messagedialog, filechooserdialog, colorchooserdialog, fontchooserdialog, window#aboutDialog { background-color: ") +
           p.surface + "; background-image: none; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog .dialog-vbox, dialog > box, messagedialog .dialog-vbox, window#aboutDialog > box { background-color: ") +
           p.surface + "; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog viewport, dialog scrolledwindow, dialog list { background-color: transparent; color: ") +
           p.textPrimary + "; }\n";
    css += std::string("dialog headerbar, messagedialog headerbar, filechooserdialog headerbar { background-color: ") +
           p.headerBg + "; background-image: none; border-bottom: 1px solid " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog headerbar title, messagedialog headerbar title { color: ") + p.textPrimary + "; font-weight: 700; }\n";
    css += std::string("dialog label, messagedialog label, filechooserdialog label, window#aboutDialog label { color: ") +
           p.textPrimary + "; }\n";
    css += std::string("dialog label:disabled, dialog .dim-label { color: ") + p.textMuted + "; }\n";
    css += std::string("dialog linkbutton label, window#aboutDialog linkbutton label { color: ") + p.linkCol + "; }\n";
    css += std::string("dialog .dialog-action-area, messagedialog .dialog-action-area, filechooserdialog .dialog-action-area { background-color: ") +
           p.surfaceAlt + "; border-top: 1px solid " + p.border + "; padding: 10px 14px; }\n";

    css += std::string("dialog button, messagedialog button, filechooserdialog button, window#aboutDialog button { background-color: ") +
           p.btnBg + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.textPrimary +
           "; border-radius: 10px; }\n";
    css += std::string("dialog button label, messagedialog button label, filechooserdialog button label, window#aboutDialog button label { color: ") +
           p.textPrimary + "; }\n";
    css += std::string("dialog button:hover, messagedialog button:hover, filechooserdialog button:hover, window#aboutDialog button:hover { background-color: ") +
           p.hoverBg + "; border-color: " + p.accent + "; }\n";
    css += std::string("dialog button.suggested-action, messagedialog button.suggested-action, window#aboutDialog button.suggested-action { background-color: ") +
           p.accent + "; background-image: none; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += std::string("dialog button.suggested-action:hover, window#aboutDialog button.suggested-action:hover { background-color: ") +
           p.accentHover + "; border-color: " + p.accentHover + "; }\n";
    css += "dialog button.suggested-action label, messagedialog button.suggested-action label, window#aboutDialog button.suggested-action label { color: #ffffff; font-weight: 700; }\n";
    css += "dialog button.destructive-action, dialog button.destructive-action label { background-color: #e11d48; border-color: #be123c; color: #ffffff; }\n";

    css += std::string("dialog notebook, dialog notebook stack { background-color: ") + p.surface + "; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog notebook header { background-color: ") + p.surfaceAlt + "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("dialog notebook header tab, dialog notebook header tab label { color: ") + p.textMuted + "; background-color: transparent; }\n";
    css += std::string("dialog notebook header tab:checked { background-color: ") + p.surface +
           "; box-shadow: inset 0 -2.5px 0 " + p.accent + "; }\n";
    css += std::string("dialog notebook header tab:checked label { color: ") + p.textPrimary + "; }\n";

    css += std::string("dialog entry, dialog spinbutton, dialog textview, dialog textview text, dialog combobox button, popover entry, popover spinbutton { background-color: ") +
           p.inputBg + "; background-image: none; border: 1px solid " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog entry:focus, dialog spinbutton:focus { border-color: ") + p.accent + "; }\n";
    css += std::string("dialog treeview, dialog treeview.view, filechooserdialog treeview { background-color: ") +
           p.inputBg + "; color: " + p.textPrimary + "; }\n";
    css += std::string("dialog treeview:selected, dialog list row:selected, dialog list row:selected label { background-color: ") +
           p.accent + "; color: #ffffff; }\n";
    css += std::string("dialog frame > border { border-color: ") + p.border + "; border-radius: 10px; }\n";
    css += std::string("dialog separator { background-color: ") + p.border + "; }\n";

    css += std::string("dialog checkbutton check, dialog radiobutton radio { background-color: ") + p.checkUnchecked +
           "; border-color: " + p.border + "; }\n";
    css += std::string("dialog checkbutton check:checked, dialog radiobutton radio:checked { background-color: ") +
           p.accent + "; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += std::string("dialog switch { background-color: ") + p.switchOff + "; }\n";
    css += std::string("dialog switch:checked { background-color: ") + p.accent + "; }\n";
    css += std::string("dialog scale highlight, dialog progressbar progress { background-color: ") + p.accent + "; }\n";
    css += std::string("dialog scrollbar slider { background-color: ") + p.border + "; border-radius: 999px; }\n";

    // Pill buttons & keycaps in SersifSettingsModal synchronized with active theme
    css += std::string("window#sersifSettingsModal .sersif-pill-btn { background-color: ") + p.btnBg +
           "; border-color: " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pill-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("window#sersifSettingsModal .sersif-pill-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += "window#sersifSettingsModal .sersif-pill-btn:checked label { color: #ffffff; }\n";
    css += std::string("window#sersifSettingsModal .sersif-shortcut-key { background-color: ") + p.hoverBg +
           "; border-color: " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock { background-color: ") + p.surface + "; border-left: 1px solid " + p.border +
           "; color: " + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock popover, popover.background { background-color: ") + p.menuBg +
           "; border: 1px solid " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock popover label, popover.background label { color: ") + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-hdr { background-color: ") + p.surfaceAlt +
           "; border-bottom: 1px solid " + p.border + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-title { color: ") + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-dim { color: ") + p.textMuted + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-badge { background-color: ") + p.btnBg + "; border-color: " +
           p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn { background-image: none; box-shadow: none; background-color: ") +
           p.btnBg + "; border-color: " + p.border + "; color: " + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-icon-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-header { background-color: ") + p.surface +
           "; border-bottom: 1px solid " + p.border + "; padding: 4px 8px; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge { background-image: none; box-shadow: none; background-color: ") +
           p.btnBg + "; border: 1px solid " + p.border + "; border-radius: 6px; padding: 3px 9px; color: " +
           p.textPrimary + "; font-size: 12px; font-weight: 600; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge label { color: ") + p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-page-badge:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn { background-image: none; box-shadow: none; background-color: ") +
           p.btnBg + "; border: 1px solid " + p.border + "; border-radius: 7px; padding: 4px 10px; color: " +
           p.textPrimary + "; font-size: 12px; font-weight: 600; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn label, #sersifPdfDock .sersif-pdf-action-btn image { color: ") +
           p.textPrimary + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn:hover { background-color: ") + p.hoverBg +
           "; border-color: " + p.accent + "; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-action-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: #ffffff; }\n";
    css += "#sersifPdfDock .sersif-pdf-action-btn:checked label, #sersifPdfDock .sersif-pdf-action-btn:checked image { color: #ffffff; }\n";
    css += std::string(".sersif-crop-pill-bar { background-color: ") + p.surface + "; border: 1.5px solid " +
           p.accent + "; border-radius: 12px; padding: 6px 10px; box-shadow: 0 6px 20px rgba(0, 0, 0, 0.35); }\n";
    css += std::string(".sersif-crop-pill-bar label { color: ") + p.textPrimary + "; font-size: 12px; font-weight: 600; }\n";
    css += std::string(".sersif-crop-pill-btn { background-image: none; box-shadow: none; background-color: ") +
           p.btnBg + "; border: 1px solid " + p.border + "; border-radius: 8px; padding: 5px 11px; color: " +
           p.textPrimary + "; font-size: 12px; font-weight: 600; }\n";
    css += std::string(".sersif-crop-pill-btn:hover { background-color: ") + p.hoverBg + "; border-color: " +
           p.accent + "; }\n";
    css += std::string(".sersif-crop-pill-primary { background-image: none; box-shadow: none; background-color: ") +
           p.accent + "; border: 1px solid " + p.accent + "; border-radius: 8px; padding: 5px 12px; color: #ffffff; font-size: 12px; font-weight: 700; }\n";
    css += ".sersif-crop-pill-primary label { color: #ffffff; }\n";
    css += std::string(".sersif-crop-arrow-btn { background-image: none; background-color: ") + p.surface +
           "; border: 1.5px solid #38bdf8; border-radius: 999px; min-width: 44px; min-height: 30px; padding: 3px 12px; color: " +
           p.textPrimary + "; box-shadow: 0 4px 16px rgba(0, 0, 0, 0.42); }\n";
    css += ".sersif-crop-arrow-btn image { color: #38bdf8; }\n";
    css += ".sersif-crop-arrow-btn:hover { background-color: #0284c7; border-color: #7dd3fc; }\n";
    css += ".sersif-crop-arrow-btn:hover image { color: #ffffff; }\n";
    css += "headerbar#sersifHeaderBar button, headerbar#sersifHeaderBar togglebutton, headerbar#sersifHeaderBar toolbar, headerbar#sersifHeaderBar toolbutton, headerbar#sersifHeaderBar .sersif-pdf-toggle-btn, headerbar#sersifHeaderBar .sersif-brand-cta, headerbar#sersifHeaderBar .sersif-hdr-gear-btn { -GtkWidget-window-dragging: false; }\n";
    css += std::string("#sersifPdfDock .sersif-pdf-canvas-bg { background-color: ") +
           (themeId == "light" ? "#e2e8f0" : "#111827") + "; }\n";
    css += std::string("#sersifPdfPaned > separator { background-color: ") + p.border + "; min-width: 6px; }\n";
    css += std::string("#sersifPdfPaned > separator:hover { background-color: ") + p.accent + "; }\n";
    css += std::string(".sersif-pdf-toggle-btn:checked { background-color: ") + p.accent + "; border-color: " +
           p.accent + "; color: #ffffff; }\n";
    css += std::string("headerbar#sersifHeaderBar button.sersif-capture-tool-btn { padding: 4px 10px; }\n");
    css += std::string("headerbar#sersifHeaderBar button.sersif-capture-tool-btn:checked { background-color: ") + p.accent +
           "; border-color: " + p.accent + "; color: #ffffff; }\n";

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
    }
}

void MainWindow::showSersifSettingsModal() {
    SersifSettingsModal::show(
            GTK_WINDOW(this->window), this->control,
            [this](const std::string& themeId) { this->applySersifTheme(themeId, true); },
            [this]() {
                if (this->control) {
                    this->control->showSettings();
                }
            },
            [this]() {
                if (this->control) {
                    this->control->showAbout();
                }
            },
            [this]() { this->updateScrollbarSidebarPosition(); });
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
    if (this->sersifSyncingPdfBtns || !sourceBtn || !this->sersifPdfPanel) {
        return;
    }
    this->sersifSyncingPdfBtns = true;
    gboolean active = gtk_toggle_button_get_active(sourceBtn);
    if (active == TRUE && !this->sersifPdfPanel->hasDocument()) {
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

    const bool wasMaximized =
            this->maximized || (this->window && gtk_window_is_maximized(GTK_WINDOW(this->window)));

    if (!visible) {
        this->sersifPdfPanel->cancelActiveCrop();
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
    xoj::util::GObjectSPtr<GtkCssProvider> provider(gtk_css_provider_new(), xoj::util::adopt);
    gtk_css_provider_load_from_path(provider.get(), char_cast(filepath.u8string().c_str()), nullptr);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider.get()),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

PdfFloatingToolbox* MainWindow::getPdfToolbox() const { return this->pdfFloatingToolBox.get(); }

FloatingToolbox* MainWindow::getFloatingToolbox() const { return this->floatingToolbox.get(); }

void MainWindow::setDPI() const {
    double dpiScale = 1.0;
    if (auto dpi = this->getControl()->getSettings()->getDisplayDpi(); dpi == -1) {
        auto res = xoj::util::gtk::getWidgetDPI(this->window);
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

    const fs::path activeEff = this->control->getEffectiveProjectPath();
    auto tabs = settings->getSersifOpenProjects();
    if (tabs.empty() && !activeEff.empty()) {
        auto u8 = activeEff.u8string();
        tabs.emplace_back(reinterpret_cast<const char*>(u8.data()), u8.size());
    }

    std::error_code ec;
    for (const auto& tStr: tabs) {
        fs::path tp(std::u8string_view(reinterpret_cast<const char8_t*>(tStr.data()), tStr.size()));
        const bool isActive = !this->extDetailOpen && !activeEff.empty() &&
                              (tp == activeEff || fs::equivalent(tp, activeEff, ec));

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
            stemStr = "Brouillon";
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

        using TabAction = std::tuple<MainWindow*, Control*, fs::path>;
        g_signal_connect_data(
                mainBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* p = static_cast<TabAction*>(d);
                    if (std::get<0>(*p)) {
                        std::get<0>(*p)->closeExtensionDetailView();
                    }
                    if (std::get<1>(*p)) {
                        std::get<1>(*p)->openProjectTab(std::get<2>(*p));
                    }
                }),
                new TabAction(this, this->control, tp),
                +[](gpointer d, GClosure*) { delete static_cast<TabAction*>(d); }, GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(tabWrap), mainBtn, FALSE, FALSE, 0);

        GtkWidget* closeBtn = gtk_button_new_with_label("×");
        gtk_widget_set_can_focus(closeBtn, FALSE);
        gtk_widget_add_css_class(closeBtn, "sersif-proj-tab-close");
        gtk_widget_set_tooltip_text(closeBtn, "Fermer l'onglet (sauvegardé automatiquement)");
        g_signal_connect_data(
                closeBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* p = static_cast<TabAction*>(d);
                    if (std::get<0>(*p)) {
                        std::get<0>(*p)->closeExtensionDetailView();
                    }
                    if (std::get<1>(*p)) {
                        std::get<1>(*p)->closeProjectTab(std::get<2>(*p));
                    }
                }),
                new TabAction(this, this->control, tp),
                +[](gpointer d, GClosure*) { delete static_cast<TabAction*>(d); }, GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(tabWrap), closeBtn, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(this->sersifProjectTabsList), tabWrap, FALSE, FALSE, 0);
    }

    if (this->extDetailOpen && this->sersifExtDetailPanel) {
        GtkWidget* tabWrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
        gtk_widget_add_css_class(tabWrap, "sersif-proj-tab");
        gtk_widget_add_css_class(tabWrap, "sersif-proj-tab-active");

        GtkWidget* mainBtn = gtk_button_new();
        gtk_widget_set_can_focus(mainBtn, FALSE);
        gtk_widget_add_css_class(mainBtn, "sersif-proj-tab-btn");

        GtkWidget* h = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
        GtkWidget* ico = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 16);
        gtk_box_append(GTK_BOX(h), ico);

        GtkWidget* lbl = gtk_label_new(this->sersifExtDetailPanel->getCurrentTitle().c_str());
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 24);
        gtk_widget_add_css_class(lbl, "sersif-proj-tab-lbl");
        gtk_box_append(GTK_BOX(h), lbl);
        gtk_button_set_child(GTK_BUTTON(mainBtn), h);
        gtk_box_pack_start(GTK_BOX(tabWrap), mainBtn, FALSE, FALSE, 0);

        GtkWidget* closeBtn = gtk_button_new_with_label("×");
        gtk_widget_set_can_focus(closeBtn, FALSE);
        gtk_widget_add_css_class(closeBtn, "sersif-proj-tab-close");
        gtk_widget_set_tooltip_text(closeBtn, "Revenir au tableau");
        g_signal_connect_swapped(closeBtn, "clicked",
                                 G_CALLBACK(+[](MainWindow* mw) { mw->closeExtensionDetailView(); }), this);
        gtk_box_pack_start(GTK_BOX(tabWrap), closeBtn, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(this->sersifProjectTabsList), tabWrap, FALSE, FALSE, 0);
    }

    this->syncSersifDirtyUiState(isDirty);
    gtk_widget_show_all(this->sersifProjectTabsList);
}

void MainWindow::openExtensionDetailView(const sersif::service::MarketplaceExtension* marketExt, Plugin* installedPlugin,
                                         bool isInstalling, bool userRemovable,
                                         SersifExtensionDetailPanel::Callbacks callbacks) {
    if (!this->mainContentWidget) {
        return;
    }
    this->sersifExtDetailPanel = std::make_unique<SersifExtensionDetailPanel>(this->control, std::move(callbacks));

    // Remove previous detail widget if any before packing the refreshed panel widget
    GList* mcChildren = gtk_container_get_children(GTK_CONTAINER(this->mainContentWidget.get()));
    for (GList* it = mcChildren; it != nullptr; it = it->next) {
        GtkWidget* w = GTK_WIDGET(it->data);
        if (g_strcmp0(gtk_widget_get_name(w), "sersifExtDetailPanel") == 0) {
            gtk_container_remove(GTK_CONTAINER(this->mainContentWidget.get()), w);
        }
    }
    g_list_free(mcChildren);

    GtkWidget* detailWidget = this->sersifExtDetailPanel->getWidget();
    gtk_box_pack_start(GTK_BOX(this->mainContentWidget.get()), detailWidget, TRUE, TRUE, 0);
    this->sersifExtDetailPanel->showExtension(marketExt, installedPlugin, isInstalling, userRemovable);

    if (this->sersifCanvasOverlay) {
        gtk_widget_hide(this->sersifCanvasOverlay);
    } else if (this->winXournal) {
        gtk_widget_hide(this->winXournal);
    }
    gtk_widget_show(detailWidget);
    this->extDetailOpen = true;
    refreshSersifProjectTabsBar();
}

void MainWindow::refreshExtensionDetailViewIfOpen(const std::string& extId,
                                                  const sersif::service::MarketplaceExtension* marketExt,
                                                  Plugin* installedPlugin, bool isInstalling, bool userRemovable) {
    if (!this->extDetailOpen || !this->sersifExtDetailPanel ||
        this->sersifExtDetailPanel->getCurrentId() != extId) {
        return;
    }
    this->sersifExtDetailPanel->showExtension(marketExt, installedPlugin, isInstalling, userRemovable);
    refreshSersifProjectTabsBar();
}

void MainWindow::closeExtensionDetailView() {
    if (!this->extDetailOpen) {
        return;
    }
    this->extDetailOpen = false;
    if (this->sersifExtDetailPanel) {
        gtk_widget_hide(this->sersifExtDetailPanel->getWidget());
    }
    if (this->sersifCanvasOverlay) {
        gtk_widget_show(this->sersifCanvasOverlay);
    } else if (this->winXournal) {
        gtk_widget_show(this->winXournal);
    }
    refreshSersifProjectTabsBar();
}

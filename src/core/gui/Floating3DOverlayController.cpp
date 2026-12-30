#include "Floating3DOverlayController.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

#include "control/Control.h"
#include "control/actions/ActionDatabase.h"
#include "control/settings/Settings.h"
#include "enums/Action.enum.h"
#include "extensions/CommandPaletteDialog.h"
#include "gui/BoardView.h"
#include "gui/ExtensionShapesDrawer.h"
#include "gui/Floating3DInspectorPanel.h"
#include "gui/MainWindow.h"
#include "gui/NewBoardHub.h"
#include "gui/PageView.h"
#include "gui/WelcomeScreen.h"
#include "gui/scroll/ScrollHandling.h"
#include "gui/sidebar/Sidebar.h"
#include "model/Document.h"
#include "model/SrbPage.h"
#include "util/Color.h"
#include "util/JsonValue.h"
#include "util/PathUtil.h"
#include "util/Point.h"
#include "util/Rectangle.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <gdk/gdkwin32.h>
#endif

namespace {

int g_externalObscuredDepth = 0;
std::vector<Floating3DOverlayController*> g_overlayInstances;

bool isAirspacePopupWidget(GtkWidget* w, GtkWidget* mainWin, GtkWidget* inspectorWin) {
    if (!w || w == mainWin || (inspectorWin && w == inspectorWin)) {
        return false;
    }
    if (inspectorWin && gtk_widget_get_toplevel(w) == inspectorWin) {
        return false;
    }
    if (GTK_IS_POPOVER(w) || GTK_IS_MENU(w)) {
        return true;
    }
    if (GTK_IS_WINDOW(w)) {
        if (gtk_window_get_window_type(GTK_WINDOW(w)) != GTK_WINDOW_TOPLEVEL) {
            return false;
        }
        const GdkWindowTypeHint hint = gtk_window_get_type_hint(GTK_WINDOW(w));
        if (hint == GDK_WINDOW_TYPE_HINT_TOOLTIP || hint == GDK_WINDOW_TYPE_HINT_NOTIFICATION) {
            return false;
        }
        return true;
    }
    return false;
}

std::string normalizeRelativeWebEntry(std::string_view entry) {
    while (!entry.empty() && entry.front() == '/') {
        entry.remove_prefix(1);
    }
    return std::string(entry);
}

std::string extractModelParamFromEntry(std::string_view entry) {
    const size_t q = entry.find('?');
    if (q == std::string_view::npos) {
        return {};
    }
    const size_t hash = entry.find('#', q);
    std::string_view query = (hash == std::string_view::npos) ? entry.substr(q + 1) : entry.substr(q + 1, hash - q - 1);
    while (!query.empty()) {
        const size_t amp = query.find('&');
        const std::string_view pair = (amp == std::string_view::npos) ? query : query.substr(0, amp);
        if (pair.rfind("model=", 0) == 0) {
            return std::string(pair.substr(6));
        }
        if (amp == std::string_view::npos) {
            break;
        }
        query.remove_prefix(amp + 1);
    }
    return {};
}

std::string normalizePrimaryLocale(std::string_view raw) {
    const size_t sep = raw.find_first_of("_-@.");
    const std::string_view sub = (sep == std::string_view::npos) ? raw : raw.substr(0, sep);
    std::string out;
    out.reserve(sub.size());
    for (char c: sub) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (out.empty() || out == "c" || out == "posix") {
        return "en";
    }
    return out;
}

std::string resolvePrimaryLocale(Control* control) {
    if (control && control->getSettings()) {
        const auto& pref = control->getSettings()->getPreferredLocale();
        if (!pref.empty()) {
            return normalizePrimaryLocale(pref);
        }
    }
    const gchar* const* langs = g_get_language_names();
    if (langs) {
        for (size_t i = 0; langs[i] != nullptr; ++i) {
            std::string norm = normalizePrimaryLocale(langs[i]);
            if (langs[i][0] != '\0' && std::string_view(langs[i]) != "C" && std::string_view(langs[i]) != "POSIX") {
                return norm;
            }
        }
    }
    return "en";
}

std::string buildRestoreStateMessage(std::string_view stateJson, std::string* outModelId = nullptr) {
    if (stateJson.empty()) {
        return {};
    }
    const auto parsed = srb::json::parse(stateJson);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return {};
    }
    srb::json::JsonValue msg = *parsed.value;
    if (outModelId) {
        *outModelId = msg.getString("modelId");
    }
    msg["type"] = "restoreState";
    return msg.dump();
}

}  // namespace

ProjectedOverlayRect projectPageAnchorToOverlay(const PageAnchor& anchor, double zoom, double pageLayoutX,
                                                double pageLayoutY, double scrollX, double scrollY, int boardOffsetX,
                                                int boardOffsetY, int viewportW, int viewportH) {
    ProjectedOverlayRect out;
    const double safeZoom = std::max(0.01, zoom);
    const double wx = anchor.pageX * safeZoom + pageLayoutX - scrollX;
    const double wy = anchor.pageY * safeZoom + pageLayoutY - scrollY;
    const double ww = anchor.pageWidth * safeZoom;
    const double wh = anchor.pageHeight * safeZoom;

    const int rawW = static_cast<int>(std::lround(ww));
    const int rawH = static_cast<int>(std::lround(wh));

    out.overlayX = static_cast<int>(std::lround(wx)) + boardOffsetX;
    out.overlayY = static_cast<int>(std::lround(wy)) + boardOffsetY;
    out.overlayW = std::max(48, rawW);
    out.overlayH = std::max(48, rawH);

    const int ix1 = std::max(0, out.overlayX);
    const int iy1 = std::max(0, out.overlayY);
    const int ix2 = std::min(viewportW, out.overlayX + out.overlayW);
    const int iy2 = std::min(viewportH, out.overlayY + out.overlayH);

    out.clipX = ix1;
    out.clipY = iy1;
    out.clipW = std::max(0, ix2 - ix1);
    out.clipH = std::max(0, iy2 - iy1);

    out.visibleInViewport = anchor.valid && (rawW >= 24) && (rawH >= 24) && (viewportW > 0) && (viewportH > 0) &&
                            (out.clipW > 0) && (out.clipH > 0);
    return out;
}

PageAnchor computeFillCanvasPageAnchor(const FillCanvasAnchorParams& params) noexcept {
    if (params.availVisW < 48.0 || params.availVisH < 48.0) {
        return {params.pageNo, 0.0, 0.0, 0.0, 0.0, false};
    }
    const double safeZoom = std::max(0.01, params.zoom);
    const double margin = std::clamp(params.marginPx, 0.0, std::min(params.availVisW, params.availVisH) * 0.25);
    const double targetScreenW = std::max(48.0, params.availVisW - 2.0 * margin);
    const double targetScreenH = std::max(48.0, params.availVisH - 2.0 * margin);

    PageAnchor out;
    out.pageNo = params.pageNo;
    out.pageWidth = targetScreenW / safeZoom;
    out.pageHeight = targetScreenH / safeZoom;
    out.pageX = (params.availVisX + margin - static_cast<double>(params.boardOffsetX) - params.pageLayoutX +
                 params.scrollX) /
                safeZoom;
    out.pageY = (params.availVisY + margin - static_cast<double>(params.boardOffsetY) - params.pageLayoutY +
                 params.scrollY) /
                safeZoom;
    out.valid = true;
    return out;
}

Floating3DOverlayController::Floating3DOverlayController(MainWindow* mainWindow, Control* control,
                                                         GtkWidget* canvasOverlay):
        mainWindow(mainWindow), control(control), canvasOverlay(canvasOverlay) {
    g_overlayInstances.push_back(this);
    currentTheme.locale = resolvePrimaryLocale(control);
    currentTheme.rtl = (currentTheme.locale == "ar" || currentTheme.locale == "he");
    if (this->control) {
        registerListener(this->control);
    }
    if (this->canvasOverlay) {
        this->overlayAllocHandler = g_signal_connect_after(
                this->canvasOverlay, "size-allocate",
                G_CALLBACK(+[](GtkWidget*, GtkAllocation*, gpointer selfPtr) {
                    if (auto* self = static_cast<Floating3DOverlayController*>(selfPtr)) {
                        self->syncGeometry();
                        self->updateAirspaceVisibility();
                    }
                }),
                this);
    }
    connectBoardHooks();
    installSignalHooks();
}

Floating3DOverlayController::~Floating3DOverlayController() {
    alive->store(false);
    unregisterListener();
    g_overlayInstances.erase(std::remove(g_overlayInstances.begin(), g_overlayInstances.end(), this),
                             g_overlayInstances.end());
    if (inspectorPanel) {
        inspectorPanel->clearOverlayController();
        inspectorPanel = nullptr;
    }
    close();
    disconnectBoardHooks();
    removeSignalHooks();
    if (inspectorWindow) {
        g_object_remove_weak_pointer(G_OBJECT(inspectorWindow), reinterpret_cast<gpointer*>(&inspectorWindow));
        inspectorWindow = nullptr;
    }
    if (canvasOverlay && overlayAllocHandler != 0) {
        g_signal_handler_disconnect(canvasOverlay, overlayAllocHandler);
        overlayAllocHandler = 0;
    }
    if (hubBackdrop) {
        if (hubShowHandler != 0) {
            g_signal_handler_disconnect(hubBackdrop, hubShowHandler);
            hubShowHandler = 0;
        }
        if (hubHideHandler != 0) {
            g_signal_handler_disconnect(hubBackdrop, hubHideHandler);
            hubHideHandler = 0;
        }
        g_object_remove_weak_pointer(G_OBJECT(hubBackdrop), reinterpret_cast<gpointer*>(&hubBackdrop));
        hubBackdrop = nullptr;
    }
    if (welcomeWidget) {
        if (welcomeShowHandler != 0) {
            g_signal_handler_disconnect(welcomeWidget, welcomeShowHandler);
            welcomeShowHandler = 0;
        }
        if (welcomeHideHandler != 0) {
            g_signal_handler_disconnect(welcomeWidget, welcomeHideHandler);
            welcomeHideHandler = 0;
        }
        g_object_remove_weak_pointer(G_OBJECT(welcomeWidget), reinterpret_cast<gpointer*>(&welcomeWidget));
        welcomeWidget = nullptr;
    }
    for (GtkWidget* w: mappedPopups) {
        if (w) {
            g_signal_handlers_disconnect_by_data(w, this);
        }
    }
    mappedPopups.clear();
}

void Floating3DOverlayController::connectBoardHooks() {
    BoardView* bv = mainWindow ? mainWindow->getMainBoard() : nullptr;
    if (!bv || hookedBoardView == bv) {
        return;
    }
    disconnectBoardHooks();
    hookedBoardView = bv;

    auto aliveToken = this->alive;
    bv->setViewportChangedListener([this, aliveToken]() {
        if (!aliveToken->load()) return;
        syncGeometry();
        updateAirspaceVisibility();
    });
    bv->setPageLifecycleListener([this, aliveToken](BoardView::PageLifecycleEvent ev, size_t page) {
        if (!aliveToken->load()) return;
        if (ev == BoardView::PageLifecycleEvent::DocumentReset) {
            onDocumentReset();
        } else if (ev == BoardView::PageLifecycleEvent::PageDeleted) {
            onPageDeleted(page);
        }
    });
    bv->setOutsideClickListener([this, aliveToken]() {
        if (!aliveToken->load()) return;
        onOutsideClick();
    });

    if (ScrollHandling* scroll = bv->getScrollHandling()) {
        hookedHAdj = scroll->getHorizontal();
        hookedVAdj = scroll->getVertical();
        if (hookedHAdj) {
            g_object_add_weak_pointer(G_OBJECT(hookedHAdj), reinterpret_cast<gpointer*>(&hookedHAdj));
            hAdjHandler = g_signal_connect(
                    hookedHAdj, "value-changed",
                    G_CALLBACK(+[](GtkAdjustment*, gpointer d) {
                        auto* self = static_cast<Floating3DOverlayController*>(d);
                        if (self && self->alive->load()) {
                            self->syncGeometry();
                            self->updateAirspaceVisibility();
                        }
                    }),
                    this);
        }
        if (hookedVAdj) {
            g_object_add_weak_pointer(G_OBJECT(hookedVAdj), reinterpret_cast<gpointer*>(&hookedVAdj));
            vAdjHandler = g_signal_connect(
                    hookedVAdj, "value-changed",
                    G_CALLBACK(+[](GtkAdjustment*, gpointer d) {
                        auto* self = static_cast<Floating3DOverlayController*>(d);
                        if (self && self->alive->load()) {
                            self->syncGeometry();
                            self->updateAirspaceVisibility();
                        }
                    }),
                    this);
        }
    }
}

void Floating3DOverlayController::disconnectBoardHooks() {
    if (hookedHAdj) {
        if (hAdjHandler != 0) {
            g_signal_handler_disconnect(hookedHAdj, hAdjHandler);
            hAdjHandler = 0;
        }
        g_object_remove_weak_pointer(G_OBJECT(hookedHAdj), reinterpret_cast<gpointer*>(&hookedHAdj));
        hookedHAdj = nullptr;
    }
    if (hookedVAdj) {
        if (vAdjHandler != 0) {
            g_signal_handler_disconnect(hookedVAdj, vAdjHandler);
            vAdjHandler = 0;
        }
        g_object_remove_weak_pointer(G_OBJECT(hookedVAdj), reinterpret_cast<gpointer*>(&hookedVAdj));
        hookedVAdj = nullptr;
    }
    if (hookedBoardView) {
        hookedBoardView->setViewportChangedListener(nullptr);
        hookedBoardView->setPageLifecycleListener(nullptr);
        hookedBoardView->setOutsideClickListener(nullptr);
        hookedBoardView = nullptr;
    }
}

void Floating3DOverlayController::setInspectorPanel(Floating3DInspectorPanel* panel) {
    inspectorPanel = panel;
}

void Floating3DOverlayController::setInspectorWindow(GtkWidget* window) {
    if (inspectorWindow == window) {
        return;
    }
    if (inspectorWindow) {
        g_object_remove_weak_pointer(G_OBJECT(inspectorWindow), reinterpret_cast<gpointer*>(&inspectorWindow));
        inspectorWindow = nullptr;
    }
    inspectorWindow = window;
    if (inspectorWindow) {
        g_object_add_weak_pointer(G_OBJECT(inspectorWindow), reinterpret_cast<gpointer*>(&inspectorWindow));
    }
    updateAirspaceVisibility();
}

void Floating3DOverlayController::setExternalObscured(bool obscured) {
    if (obscured) {
        ++g_externalObscuredDepth;
    } else if (g_externalObscuredDepth > 0) {
        --g_externalObscuredDepth;
    }
    const auto snapshot = g_overlayInstances;
    for (Floating3DOverlayController* inst: snapshot) {
        if (inst) {
            inst->updateAirspaceVisibility();
        }
    }
}

bool Floating3DOverlayController::isExternalObscured() noexcept { return g_externalObscuredDepth > 0; }

void Floating3DOverlayController::attachNewBoardHub(GtkWidget* backdrop) {
    if (hubBackdrop == backdrop) {
        return;
    }
    if (hubBackdrop) {
        if (hubShowHandler != 0) g_signal_handler_disconnect(hubBackdrop, hubShowHandler);
        if (hubHideHandler != 0) g_signal_handler_disconnect(hubBackdrop, hubHideHandler);
        g_object_remove_weak_pointer(G_OBJECT(hubBackdrop), reinterpret_cast<gpointer*>(&hubBackdrop));
    }
    hubBackdrop = backdrop;
    hubShowHandler = 0;
    hubHideHandler = 0;
    if (hubBackdrop) {
        g_object_add_weak_pointer(G_OBJECT(hubBackdrop), reinterpret_cast<gpointer*>(&hubBackdrop));
        hubShowHandler = g_signal_connect(hubBackdrop, "show",
                                          G_CALLBACK(+[](GtkWidget*, gpointer d) {
                                              static_cast<Floating3DOverlayController*>(d)->updateAirspaceVisibility();
                                          }),
                                          this);
        hubHideHandler = g_signal_connect(hubBackdrop, "hide",
                                          G_CALLBACK(+[](GtkWidget*, gpointer d) {
                                              static_cast<Floating3DOverlayController*>(d)->updateAirspaceVisibility();
                                          }),
                                          this);
    }
}

void Floating3DOverlayController::attachWelcomeScreen(GtkWidget* widget) {
    if (welcomeWidget == widget) {
        return;
    }
    if (welcomeWidget) {
        if (welcomeShowHandler != 0) g_signal_handler_disconnect(welcomeWidget, welcomeShowHandler);
        if (welcomeHideHandler != 0) g_signal_handler_disconnect(welcomeWidget, welcomeHideHandler);
        g_object_remove_weak_pointer(G_OBJECT(welcomeWidget), reinterpret_cast<gpointer*>(&welcomeWidget));
    }
    welcomeWidget = widget;
    welcomeShowHandler = 0;
    welcomeHideHandler = 0;
    if (welcomeWidget) {
        g_object_add_weak_pointer(G_OBJECT(welcomeWidget), reinterpret_cast<gpointer*>(&welcomeWidget));
        welcomeShowHandler = g_signal_connect(welcomeWidget, "show",
                                              G_CALLBACK(+[](GtkWidget*, gpointer d) {
                                                  static_cast<Floating3DOverlayController*>(d)->updateAirspaceVisibility();
                                              }),
                                              this);
        welcomeHideHandler = g_signal_connect(welcomeWidget, "hide",
                                              G_CALLBACK(+[](GtkWidget*, gpointer d) {
                                                  static_cast<Floating3DOverlayController*>(d)->updateAirspaceVisibility();
                                              }),
                                              this);
    }
}

void Floating3DOverlayController::installSignalHooks() {
    if (mapHookId == 0) {
        const guint mapSig = g_signal_lookup("map", GTK_TYPE_WIDGET);
        if (mapSig != 0) {
            mapHookId = g_signal_add_emission_hook(mapSig, 0, &Floating3DOverlayController::onWidgetMapHook, this,
                                                   nullptr);
        }
    }
    if (unmapHookId == 0) {
        const guint unmapSig = g_signal_lookup("unmap", GTK_TYPE_WIDGET);
        if (unmapSig != 0) {
            unmapHookId = g_signal_add_emission_hook(unmapSig, 0, &Floating3DOverlayController::onWidgetUnmapHook, this,
                                                     nullptr);
        }
    }
}

void Floating3DOverlayController::removeSignalHooks() {
    if (mapHookId != 0) {
        const guint mapSig = g_signal_lookup("map", GTK_TYPE_WIDGET);
        if (mapSig != 0) {
            g_signal_remove_emission_hook(mapSig, mapHookId);
        }
        mapHookId = 0;
    }
    if (unmapHookId != 0) {
        const guint unmapSig = g_signal_lookup("unmap", GTK_TYPE_WIDGET);
        if (unmapSig != 0) {
            g_signal_remove_emission_hook(unmapSig, unmapHookId);
        }
        unmapHookId = 0;
    }
}

gboolean Floating3DOverlayController::onWidgetMapHook(GSignalInvocationHint*, guint nParams, const GValue* paramValues,
                                                      gpointer userData) {
    auto* self = static_cast<Floating3DOverlayController*>(userData);
    if (!self || !self->alive->load() || nParams < 1) {
        return TRUE;
    }
    GObject* obj = static_cast<GObject*>(g_value_get_object(&paramValues[0]));
    if (!obj || !GTK_IS_WIDGET(obj)) {
        return TRUE;
    }
    GtkWidget* w = GTK_WIDGET(obj);
    GtkWidget* mainWin = self->mainWindow ? self->mainWindow->getWindow() : nullptr;
    if (isAirspacePopupWidget(w, mainWin, self->inspectorWindow)) {
        if (std::find(self->mappedPopups.begin(), self->mappedPopups.end(), w) == self->mappedPopups.end()) {
            self->mappedPopups.push_back(w);
            g_signal_connect(
                    w, "destroy",
                    G_CALLBACK(+[](GtkWidget* destroyed, gpointer d) {
                        auto* ctrl = static_cast<Floating3DOverlayController*>(d);
                        auto& vec = ctrl->mappedPopups;
                        vec.erase(std::remove(vec.begin(), vec.end(), destroyed), vec.end());
                        ctrl->updateAirspaceVisibility();
                    }),
                    self);
        }
        self->updateAirspaceVisibility();
    }
    return TRUE;
}

gboolean Floating3DOverlayController::onWidgetUnmapHook(GSignalInvocationHint*, guint nParams, const GValue* paramValues,
                                                        gpointer userData) {
    auto* self = static_cast<Floating3DOverlayController*>(userData);
    if (!self || !self->alive->load() || nParams < 1) {
        return TRUE;
    }
    GObject* obj = static_cast<GObject*>(g_value_get_object(&paramValues[0]));
    if (!obj || !GTK_IS_WIDGET(obj)) {
        return TRUE;
    }
    GtkWidget* w = GTK_WIDGET(obj);
    auto it = std::find(self->mappedPopups.begin(), self->mappedPopups.end(), w);
    if (it != self->mappedPopups.end()) {
        g_signal_handlers_disconnect_by_data(w, self);
        self->mappedPopups.erase(it);
        self->updateAirspaceVisibility();
    }
    return TRUE;
}

bool Floating3DOverlayController::isObscured() const {
    if (mainWindowMinimized || g_externalObscuredDepth > 0) {
        return true;
    }
    GtkWidget* mainWin = mainWindow ? mainWindow->getWindow() : nullptr;
    if (!mainWin || !gtk_widget_get_visible(mainWin) || !gtk_widget_get_mapped(mainWin)) {
        return true;
    }
    if (mainWindow->getNewBoardHub() && mainWindow->getNewBoardHub()->isVisible()) {
        return true;
    }
    if (mainWindow->getWelcomeScreen() && mainWindow->getWelcomeScreen()->isVisible()) {
        return true;
    }
    const bool anyPopupMapped = std::any_of(mappedPopups.begin(), mappedPopups.end(), [](GtkWidget* w) {
        return w && GTK_IS_WIDGET(w) && gtk_widget_get_mapped(w) && gtk_widget_get_visible(w);
    });
    if (anyPopupMapped) {
        return true;
    }
    GList* toplevels = gtk_window_list_toplevels();
    bool otherModal = false;
    for (GList* l = toplevels; l != nullptr; l = l->next) {
        GtkWidget* w = GTK_WIDGET(l->data);
        if (w && w != mainWin && w != inspectorWindow && gtk_widget_get_visible(w) && gtk_widget_get_mapped(w) &&
            gtk_window_get_window_type(GTK_WINDOW(w)) == GTK_WINDOW_TOPLEVEL) {
            const GdkWindowTypeHint hint = gtk_window_get_type_hint(GTK_WINDOW(w));
            if (hint != GDK_WINDOW_TYPE_HINT_TOOLTIP && hint != GDK_WINDOW_TYPE_HINT_NOTIFICATION) {
                otherModal = true;
                break;
            }
        }
    }
    g_list_free(toplevels);
    return otherModal;
}

bool Floating3DOverlayController::open(const srb::ext::WebviewLaunchRequest& req, std::string* errorOut) {
    pendingRestoreStateJson.clear();
    return openInternal(req, nullptr, {}, errorOut);
}

bool Floating3DOverlayController::openWithState(const srb::ext::WebviewLaunchRequest& req,
                                                const PageAnchor& customAnchor, std::string_view initialStateJson,
                                                std::string* errorOut) {
    if (!initialStateJson.empty()) {
        const auto parsed = srb::json::parse(initialStateJson);
        if (!parsed.ok() || !parsed.value->isObject()) {
            if (errorOut) *errorOut = "Invalid restore state JSON";
            return false;
        }
    }
    pendingRestoreStateJson.clear();
    return openInternal(req, &customAnchor, initialStateJson, errorOut);
}

void Floating3DOverlayController::computeCenteredAnchor(double defaultWidth, double defaultHeight, bool noInspector,
                                                        double reclaimedDrawerW, bool fillCanvas,
                                                        size_t preferredPageNo) {
    BoardView* bv = mainWindow ? mainWindow->getMainBoard() : nullptr;
    if (bv && !bv->getViewPages().empty()) {
        const size_t rawPage = (preferredPageNo != static_cast<size_t>(-1)) ? preferredPageNo : bv->getCurrentPage();
        const size_t curPage = std::min(rawPage, bv->getViewPages().size() - 1);
        SrbPageView* pv = bv->getViewPages()[curPage].get();
        const double zoom = std::max(0.1, bv->getZoom());
        const double pageW = pv && pv->getPage() ? pv->getPage()->getWidth() : 595.0;
        const double pageH = pv && pv->getPage() ? pv->getPage()->getHeight() : 842.0;

        GtkAllocation ovAlloc{};
        if (canvasOverlay) {
            gtk_widget_get_allocation(canvasOverlay, &ovAlloc);
        }

        if (noInspector) {
            double topW = 0.0;
            if (canvasOverlay) {
                GtkWidget* toplevel = gtk_widget_get_toplevel(canvasOverlay);
                if (toplevel && GTK_IS_WINDOW(toplevel)) {
                    GtkAllocation topAlloc{};
                    gtk_widget_get_allocation(toplevel, &topAlloc);
                    topW = static_cast<double>(topAlloc.width);
                }
            }
            const double availVisW =
                    (ovAlloc.width > 80)
                            ? std::max(320.0, std::min(topW > 80.0 ? topW : 1e9,
                                                       static_cast<double>(ovAlloc.width) + reclaimedDrawerW))
                            : defaultWidth;
            const double availVisH = (ovAlloc.height > 80) ? static_cast<double>(ovAlloc.height) : defaultHeight;

            const auto pageLayoutPos = pv ? pv->getPixelPosition() : srb::util::Point<int>{0, 0};
            const auto scrollPos =
                    bv->getScrollHandling() ? bv->getScrollHandling()->getPosition() : srb::util::Point<double>{0.0, 0.0};
            gint boardOffX = 0;
            gint boardOffY = 0;
            if (GtkWidget* bvWidget = bv->getWidget();
                bvWidget && canvasOverlay && gtk_widget_get_realized(bvWidget) && gtk_widget_get_realized(canvasOverlay)) {
                gtk_widget_translate_coordinates(bvWidget, canvasOverlay, 0, 0, &boardOffX, &boardOffY);
            }

            if (fillCanvas) {
                const FillCanvasViewportBounds visBounds =
                        computeFillCanvasViewportBounds(bv, pv, availVisW, availVisH, reclaimedDrawerW);
                FillCanvasAnchorParams fillParams;
                fillParams.pageNo = curPage;
                fillParams.zoom = zoom;
                fillParams.pageLayoutX = static_cast<double>(pageLayoutPos.x);
                fillParams.pageLayoutY = static_cast<double>(pageLayoutPos.y);
                fillParams.scrollX = scrollPos.x;
                fillParams.scrollY = scrollPos.y;
                fillParams.boardOffsetX = boardOffX;
                fillParams.boardOffsetY = boardOffY;
                fillParams.availVisX = visBounds.x;
                fillParams.availVisY = visBounds.y;
                fillParams.availVisW = visBounds.width;
                fillParams.availVisH = visBounds.height;
                fillParams.marginPx = 6.0;
                anchor = computeFillCanvasPageAnchor(fillParams);
            } else {
                const double targetScreenW = std::min(std::max(100.0, defaultWidth), availVisW * 0.94);
                const double targetScreenH = std::min(std::max(90.0, defaultHeight), availVisH * 0.92);

                anchor.pageNo = curPage;
                anchor.pageWidth = targetScreenW / zoom;
                anchor.pageHeight = targetScreenH / zoom;

                anchor.pageX = (availVisW * 0.5 - static_cast<double>(boardOffX) -
                                static_cast<double>(pageLayoutPos.x) + scrollPos.x) /
                                       zoom -
                               anchor.pageWidth * 0.5;
                anchor.pageY = (availVisH * 0.5 - static_cast<double>(boardOffY) -
                                static_cast<double>(pageLayoutPos.y) + scrollPos.y) /
                                       zoom -
                               anchor.pageHeight * 0.5;
                anchor.valid = true;
            }
        } else {
            ExtensionShapesDrawer* drawer = mainWindow ? mainWindow->getExtensionShapesDrawer() : nullptr;
            const bool willOpenDockedDrawer = drawer && !drawer->isOpen() && !drawer->isDetached();
            const double pendingSidebarW = willOpenDockedDrawer ? 272.0 : 0.0;

            const double availVisW =
                    (ovAlloc.width > 80) ? std::max(320.0, static_cast<double>(ovAlloc.width) - pendingSidebarW)
                                         : defaultWidth;
            const double availVisH = (ovAlloc.height > 80) ? static_cast<double>(ovAlloc.height) : defaultHeight;

            const double targetScreenW = std::min(std::max(100.0, defaultWidth), availVisW * 0.94);
            const double targetScreenH = std::min(std::max(90.0, defaultHeight), availVisH * 0.92);

            anchor.pageNo = curPage;
            anchor.pageWidth = std::min(targetScreenW / zoom, pageW * 0.94);
            anchor.pageHeight = std::min(targetScreenH / zoom, pageH * 0.92);

            double centerX = pageW * 0.5;
            double centerY = pageH * 0.5;
            if (auto* vis = bv->getVisibleRect(curPage)) {
                const double effectiveVisW = std::max(100.0, vis->width - pendingSidebarW / zoom);
                centerX = vis->x + effectiveVisW * 0.5;
                centerY = vis->y + vis->height * 0.5;
                delete vis;
            }
            anchor.pageX = std::clamp(centerX - anchor.pageWidth * 0.5, 0.0, std::max(0.0, pageW - anchor.pageWidth));
            anchor.pageY = std::clamp(centerY - anchor.pageHeight * 0.5, 0.0, std::max(0.0, pageH - anchor.pageHeight));
            anchor.valid = true;
        }
    } else {
        anchor = {0, 40.0, 40.0, std::max(120.0, defaultWidth), std::max(100.0, defaultHeight), true};
    }
}

FillCanvasViewportBounds Floating3DOverlayController::computeFillCanvasViewportBounds(
        BoardView* bv, SrbPageView* pv, double fallbackW, double fallbackH, double reclaimedDrawerW) const {
    GtkAllocation ovAlloc{};
    if (canvasOverlay) {
        gtk_widget_get_allocation(canvasOverlay, &ovAlloc);
    }

    double vpLeft = 0.0;
    double vpTop = 0.0;
    double vpRight = (ovAlloc.width > 40) ? static_cast<double>(ovAlloc.width) : fallbackW;
    double vpBottom = (ovAlloc.height > 40) ? static_cast<double>(ovAlloc.height) : fallbackH;

    if (reclaimedDrawerW > 0.0 && ovAlloc.width > 80) {
        double topW = 1e9;
        if (GtkWidget* toplevel = canvasOverlay ? gtk_widget_get_toplevel(canvasOverlay) : nullptr;
            toplevel && GTK_IS_WINDOW(toplevel)) {
            GtkAllocation topAlloc{};
            gtk_widget_get_allocation(toplevel, &topAlloc);
            if (topAlloc.width > 80) {
                topW = static_cast<double>(topAlloc.width);
            }
        }
        vpRight = std::max(320.0, std::min(topW, static_cast<double>(ovAlloc.width) + reclaimedDrawerW));
    }

    gint boardOffX = 0;
    gint boardOffY = 0;
    GtkWidget* bvWidget = bv ? bv->getWidget() : nullptr;
    if (bvWidget && canvasOverlay && gtk_widget_get_realized(bvWidget) && gtk_widget_get_realized(canvasOverlay)) {
        gtk_widget_translate_coordinates(bvWidget, canvasOverlay, 0, 0, &boardOffX, &boardOffY);
        GtkAllocation bvAlloc{};
        gtk_widget_get_allocation(bvWidget, &bvAlloc);

        if (GtkWidget* sw = gtk_widget_get_parent(bvWidget); sw && GTK_IS_SCROLLED_WINDOW(sw)) {
            if (!gtk_scrolled_window_get_overlay_scrolling(GTK_SCROLLED_WINDOW(sw))) {
                if (GtkWidget* vsb = gtk_scrolled_window_get_vscrollbar(GTK_SCROLLED_WINDOW(sw));
                    vsb && gtk_widget_get_mapped(vsb) && gtk_widget_get_visible(vsb)) {
                    GtkAllocation sbAlloc{};
                    gtk_widget_get_allocation(vsb, &sbAlloc);
                    if (sbAlloc.width > 0) {
                        if (gtk_widget_get_direction(sw) == GTK_TEXT_DIR_RTL) {
                            vpLeft = std::min(vpRight - 48.0, vpLeft + static_cast<double>(sbAlloc.width));
                        } else {
                            vpRight = std::max(vpLeft + 48.0, vpRight - static_cast<double>(sbAlloc.width));
                        }
                    }
                }
                if (GtkWidget* hsb = gtk_scrolled_window_get_hscrollbar(GTK_SCROLLED_WINDOW(sw));
                    hsb && gtk_widget_get_mapped(hsb) && gtk_widget_get_visible(hsb)) {
                    GtkAllocation sbAlloc{};
                    gtk_widget_get_allocation(hsb, &sbAlloc);
                    if (sbAlloc.height > 0) {
                        vpBottom = std::max(vpTop + 48.0, vpBottom - static_cast<double>(sbAlloc.height));
                    }
                }
            }
        }

        if (bvAlloc.width > 40 && bvAlloc.height > 40) {
            const double bvLeft = static_cast<double>(boardOffX);
            const double bvTop = static_cast<double>(boardOffY);
            const double bvRight =
                    bvLeft + static_cast<double>(bvAlloc.width) + (reclaimedDrawerW > 0.0 ? reclaimedDrawerW : 0.0);
            const double bvBottom = bvTop + static_cast<double>(bvAlloc.height);
            const double nextLeft = std::max(vpLeft, bvLeft);
            const double nextTop = std::max(vpTop, bvTop);
            const double nextRight = std::min(vpRight, bvRight);
            const double nextBottom = std::min(vpBottom, bvBottom);
            if (nextRight - nextLeft >= 48.0 && nextBottom - nextTop >= 48.0) {
                vpLeft = nextLeft;
                vpTop = nextTop;
                vpRight = nextRight;
                vpBottom = nextBottom;
            }
        }
    }

    if (bv && pv) {
        const auto pageLayoutPos = pv->getPixelPosition();
        const auto scrollPos =
                bv->getScrollHandling() ? bv->getScrollHandling()->getPosition() : srb::util::Point<double>{0.0, 0.0};
        const double pageScreenX = static_cast<double>(boardOffX) + static_cast<double>(pageLayoutPos.x) - scrollPos.x;
        const double pageScreenY = static_cast<double>(boardOffY) + static_cast<double>(pageLayoutPos.y) - scrollPos.y;
        const double pageScreenW = static_cast<double>(pv->getDisplayWidth());
        const double pageScreenH = static_cast<double>(pv->getDisplayHeight());
        if (pageScreenW > 48.0 && pageScreenH > 48.0) {
            const double vpW = vpRight - vpLeft;
            const double interLeft = std::max(vpLeft, pageScreenX);
            const double interTop = std::max(vpTop, pageScreenY);
            const double interRight = std::min(vpRight, pageScreenX + pageScreenW);
            const double interBottom = std::min(vpBottom, pageScreenY + pageScreenH);
            const double interW = interRight - interLeft;
            const double interH = interBottom - interTop;
            if (interW >= std::min(vpW * 0.72, 760.0) && interH >= 360.0) {
                vpLeft = interLeft;
                vpTop = interTop;
                vpRight = interRight;
                vpBottom = interBottom;
            }
        }
    }

    return {vpLeft, vpTop, std::max(0.0, vpRight - vpLeft), std::max(0.0, vpBottom - vpTop)};
}

void Floating3DOverlayController::maybeRecenterAfterDrawerReclaim() {
    if (!active || !isNoInspectorMode() || !pendingNoInspectorRecenter || !canvasOverlay) {
        return;
    }
    ExtensionShapesDrawer* drawer = mainWindow ? mainWindow->getExtensionShapesDrawer() : nullptr;
    if (drawer && drawer->isOpen() && !drawer->isDetached()) {
        return;
    }
    GtkAllocation ovAlloc{};
    gtk_widget_get_allocation(canvasOverlay, &ovAlloc);
    if (ovAlloc.width <= preRelayoutOverlayW + 10) {
        return;
    }
    pendingNoInspectorRecenter = false;
    preRelayoutOverlayW = 0;
    computeCenteredAnchor(lastDefaultWidth, lastDefaultHeight, true, 0.0, activeFillCanvas,
                          (activeFillCanvas && anchor.valid) ? anchor.pageNo : static_cast<size_t>(-1));
}

bool Floating3DOverlayController::openInternal(const srb::ext::WebviewLaunchRequest& req, const PageAnchor* customAnchor,
                                               std::string_view initialStateJson, std::string* errorOut) {
    if (!mainWindow || !canvasOverlay) {
        if (errorOut) *errorOut = "Canvas overlay unavailable";
        return false;
    }

    connectBoardHooks();
    const bool noInspector = (req.inspectorMode == "none");
    ExtensionShapesDrawer* drawer = mainWindow->getExtensionShapesDrawer();

    // Update locale and rtl flag from preferred locale (or system language fallback)
    currentTheme.locale = resolvePrimaryLocale(control);
    currentTheme.rtl = (currentTheme.locale == "ar" || currentTheme.locale == "he");

    const std::string targetUri = "sersif-ext://" + req.extensionId + "/" + normalizeRelativeWebEntry(req.entry);
    const std::string modelFromUri = extractModelParamFromEntry(req.entry);
    if (!modelFromUri.empty()) {
        activeModelId = modelFromUri;
    }

    if (active && webview && activeExtensionId == req.extensionId) {
        const bool wasNoInspector = isNoInspectorMode();
        const bool wasFillCanvas = activeFillCanvas;
        const bool hadDockedDrawer = drawer && drawer->isOpen() && !drawer->isDetached();
        const double reclaimedDrawerW = (noInspector && hadDockedDrawer) ? 272.0 : 0.0;
        if (noInspector && hadDockedDrawer) {
            GtkAllocation preAlloc{};
            if (canvasOverlay) {
                gtk_widget_get_allocation(canvasOverlay, &preAlloc);
            }
            preRelayoutOverlayW = preAlloc.width;
            pendingNoInspectorRecenter = true;
            drawer->closeDrawer();
        } else {
            pendingNoInspectorRecenter = false;
            preRelayoutOverlayW = 0;
        }
        activeInspectorMode = req.inspectorMode;
        activeFillCanvas = req.fillCanvas;
        lastDefaultWidth = req.defaultWidth;
        lastDefaultHeight = req.defaultHeight;

        if (customAnchor != nullptr) {
            if (customAnchor->valid) {
                anchor = *customAnchor;
                pendingNoInspectorRecenter = false;
                preRelayoutOverlayW = 0;
            } else {
                const size_t prefPage = (activeFillCanvas && noInspector) ? customAnchor->pageNo : static_cast<size_t>(-1);
                computeCenteredAnchor(req.defaultWidth, req.defaultHeight, noInspector, reclaimedDrawerW,
                                      activeFillCanvas, prefPage);
            }
            webview->updateThemeVars(currentTheme);
            syncAppContext();
            std::string restoredModelId;
            const std::string restoreMsg = buildRestoreStateMessage(initialStateJson, &restoredModelId);
            if (!restoredModelId.empty()) {
                activeModelId = restoredModelId;
            }
            if (!restoreMsg.empty()) {
                webview->postMessageToWeb(restoreMsg);
            }
        } else {
            if (!anchor.valid || !lastProjectedVisible || (wasNoInspector != noInspector) ||
                (wasFillCanvas != req.fillCanvas) || (noInspector && hadDockedDrawer)) {
                computeCenteredAnchor(req.defaultWidth, req.defaultHeight, noInspector, reclaimedDrawerW,
                                      activeFillCanvas);
            }
            webview->updateThemeVars(currentTheme);
            syncAppContext();
            if (!modelFromUri.empty()) {
                switchModel(modelFromUri);
            } else {
                webReady = false;
                webview->navigate(targetUri);
            }
        }
        if (noInspector) {
            if (inspectorPanel) {
                inspectorPanel->hidePanel();
            }
        } else {
            if (drawer) {
                drawer->syncForOverlayExtension(req.extensionId);
            }
            if (inspectorPanel) {
                inspectorPanel->showForOverlay(req.title);
            }
        }
        syncGeometry();
        updateAirspaceVisibility();
        if (noInspector && hadDockedDrawer) {
            auto aliveToken = this->alive;
            g_idle_add(
                    +[](gpointer d) -> gboolean {
                        auto* pair = static_cast<
                                std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>*>(d);
                        if (pair->second && pair->second->load() && pair->first->isOpen()) {
                            pair->first->syncGeometry();
                            pair->first->updateAirspaceVisibility();
                        }
                        delete pair;
                        return G_SOURCE_REMOVE;
                    },
                    new std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>(this, aliveToken));
        }
        return true;
    }

    const bool hadDockedDrawer = drawer && drawer->isOpen() && !drawer->isDetached();
    int preAllocW = 0;
    if (noInspector && hadDockedDrawer && canvasOverlay) {
        GtkAllocation preAlloc{};
        gtk_widget_get_allocation(canvasOverlay, &preAlloc);
        preAllocW = preAlloc.width;
    }
    close();
    activeInspectorMode = req.inspectorMode;
    activeFillCanvas = req.fillCanvas;
    lastDefaultWidth = req.defaultWidth;
    lastDefaultHeight = req.defaultHeight;
    webReady = false;
    if (noInspector && hadDockedDrawer) {
        preRelayoutOverlayW = preAllocW;
        pendingNoInspectorRecenter = true;
        drawer->closeDrawer();
    }
    const double reclaimedDrawerW = (noInspector && hadDockedDrawer) ? 272.0 : 0.0;
    // Compute or restore anchor AFTER close() (since close() resets anchor.valid = false and clears pendingRestoreStateJson)
    if (customAnchor != nullptr && customAnchor->valid) {
        anchor = *customAnchor;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
    } else {
        const size_t prefPage =
                (customAnchor != nullptr && activeFillCanvas && noInspector) ? customAnchor->pageNo
                                                                            : static_cast<size_t>(-1);
        computeCenteredAnchor(req.defaultWidth, req.defaultHeight, noInspector, reclaimedDrawerW, activeFillCanvas,
                              prefPage);
    }
    if (!initialStateJson.empty()) {
        pendingRestoreStateJson = std::string(initialStateJson);
    }

    webview = srb::webview::createNativeWebView();
    if (!webview) {
        pendingRestoreStateJson.clear();
        anchor.valid = false;
        activeInspectorMode.clear();
        activeFillCanvas = false;
        webReady = false;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
        const std::string msg = _("Transparent 3D WebView overlay is currently supported on Windows only.");
        if (errorOut) *errorOut = msg;
        showNonCrashingNotice(msg);
        return false;
    }

    uintptr_t ownerHandle = 0;
#ifdef _WIN32
    GtkWidget* mainWin = mainWindow->getWindow();
    if (mainWin) {
        if (!gtk_widget_get_realized(mainWin)) {
            gtk_widget_realize(mainWin);
        }
        if (GdkWindow* gdkWin = gtk_widget_get_window(mainWin)) {
            ownerHandle = reinterpret_cast<uintptr_t>(GDK_WINDOW_HWND(gdkWin));
        }
    }
#endif
    if (ownerHandle == 0) {
        pendingRestoreStateJson.clear();
        anchor.valid = false;
        activeInspectorMode.clear();
        activeFillCanvas = false;
        webReady = false;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
        const std::string msg = _("Native window handle unavailable for 3D overlay.");
        if (errorOut) *errorOut = msg;
        webview.reset();
        return false;
    }

    std::vector<fs::path> resourceRoots;
    for (const auto& r: req.localResourceRoots) {
        if (!r.empty()) {
            resourceRoots.emplace_back(std::u8string(reinterpret_cast<const char8_t*>(r.data()), r.size()));
        }
    }

    srb::webview::WebViewHostCallbacks cbs;
    auto aliveToken = this->alive;
    cbs.onWebMessage = [this, aliveToken](std::string_view jsonMsg) {
        if (!aliveToken->load()) return;
        handleWebMessage(jsonMsg);
    };
    cbs.onMoveBy = [this, aliveToken](int dx, int dy) {
        if (!aliveToken->load()) return;
        if (activeFillCanvas && isNoInspectorMode()) return;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
        BoardView* mainBv = mainWindow ? mainWindow->getMainBoard() : nullptr;
        const double zoom = (mainBv && mainBv->getZoom() > 0.05) ? mainBv->getZoom() : 1.0;
        anchor.pageX += static_cast<double>(dx) / zoom;
        anchor.pageY += static_cast<double>(dy) / zoom;
        syncGeometry();
        updateAirspaceVisibility();
    };
    cbs.onResizeBy = [this, aliveToken](int dw, int dh) {
        if (!aliveToken->load()) return;
        if (activeFillCanvas && isNoInspectorMode()) return;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
        BoardView* mainBv = mainWindow ? mainWindow->getMainBoard() : nullptr;
        const double zoom = (mainBv && mainBv->getZoom() > 0.05) ? mainBv->getZoom() : 1.0;
        anchor.pageWidth = std::max(100.0 / zoom, anchor.pageWidth + static_cast<double>(dw) / zoom);
        anchor.pageHeight = std::max(90.0 / zoom, anchor.pageHeight + static_cast<double>(dh) / zoom);
        syncGeometry();
        updateAirspaceVisibility();
    };
    cbs.onCloseRequested = [this, aliveToken]() {
        if (!aliveToken->load()) return;
        g_idle_add(
                +[](gpointer d) -> gboolean {
                    auto* pair =
                            static_cast<std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>*>(d);
                    if (pair->second && pair->second->load()) {
                        pair->first->close();
                    }
                    delete pair;
                    return G_SOURCE_REMOVE;
                },
                new std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>(this, aliveToken));
    };
    cbs.onInsertToBoard = [this, aliveToken](std::string_view kind, std::string_view data, double w, double h,
                                             std::string_view metadata) {
        if (!aliveToken->load()) return;
        handleInsertToBoard(kind, data, w, h, metadata);
    };
    cbs.onAcceleratorKey = [this, aliveToken](uint32_t vk, bool ctrl, bool shift, bool alt) {
        if (!aliveToken->load()) return;
        handleAccelerator(vk, ctrl, shift, alt);
    };
    cbs.onRuntimeUnavailable = [this, aliveToken](std::string_view msg) {
        if (!aliveToken->load()) return;
        const std::string copy(msg);
        g_idle_add(
                +[](gpointer d) -> gboolean {
                    auto* p = static_cast<std::pair<Floating3DOverlayController*,
                                                      std::pair<std::shared_ptr<std::atomic_bool>, std::string>>*>(d);
                    if (p->second.first && p->second.first->load()) {
                        p->first->showNonCrashingNotice(p->second.second);
                        p->first->close();
                    }
                    delete p;
                    return G_SOURCE_REMOVE;
                },
                new std::pair<Floating3DOverlayController*, std::pair<std::shared_ptr<std::atomic_bool>, std::string>>(
                        this, {aliveToken, copy}));
    };

    const fs::path userDataDir = Util::getConfigSubfolder("webview2-profile");
    std::string initErr;
    if (!webview->initialize(ownerHandle, userDataDir, req.extensionId, req.installDir, resourceRoots,
                             req.networkAllowed, currentTheme, std::move(cbs), &initErr)) {
        pendingRestoreStateJson.clear();
        anchor.valid = false;
        activeInspectorMode.clear();
        activeFillCanvas = false;
        webReady = false;
        pendingNoInspectorRecenter = false;
        preRelayoutOverlayW = 0;
        if (errorOut) *errorOut = initErr;
        showNonCrashingNotice(initErr.empty() ? _("Failed to start 3D WebView2 overlay.") : initErr);
        webview.reset();
        return false;
    }

    active = true;
    activeExtensionId = req.extensionId;
    webview->navigate(targetUri);
    if (noInspector) {
        if (inspectorPanel) {
            inspectorPanel->hidePanel();
        }
    } else {
        if (drawer) {
            drawer->syncForOverlayExtension(req.extensionId);
        }
        if (inspectorPanel) {
            inspectorPanel->showForOverlay(req.title);
        }
    }
    syncGeometry();
    updateAirspaceVisibility();
    // Re-sync on the next idle tick after GTK finishes laying out the left drawer/inspector transition
    g_idle_add(
            +[](gpointer d) -> gboolean {
                auto* pair =
                        static_cast<std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>*>(d);
                if (pair->second && pair->second->load() && pair->first->isOpen()) {
                    pair->first->syncGeometry();
                    pair->first->updateAirspaceVisibility();
                }
                delete pair;
                return G_SOURCE_REMOVE;
            },
            new std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>(this, aliveToken));
    return true;
}

void Floating3DOverlayController::close() {
    active = false;
    activeFillCanvas = false;
    webReady = false;
    pendingNoInspectorRecenter = false;
    preRelayoutOverlayW = 0;
    activeExtensionId.clear();
    activeModelId.clear();
    activeInspectorMode.clear();
    lastDefaultWidth = 460.0;
    lastDefaultHeight = 380.0;
    pendingRestoreStateJson.clear();
    anchor.valid = false;
    lastProjectedVisible = true;
    if (webview) {
        webview->destroy();
        webview.reset();
    }
    if (inspectorPanel) {
        inspectorPanel->hidePanel();
    }
}

void Floating3DOverlayController::switchModel(std::string_view modelId) {
    if (!active || !webview || modelId.empty()) {
        return;
    }
    activeModelId = std::string(modelId);
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setModel";
    msg["model"] = activeModelId;
    webview->postMessageToWeb(msg.dump());
}

void Floating3DOverlayController::postWebMessage(std::string_view jsonOrText) {
    if (!active || !webview || jsonOrText.empty()) {
        return;
    }
    webview->postMessageToWeb(jsonOrText);
}

void Floating3DOverlayController::onPageDeleted(size_t deletedIdx) {
    if (!active || !anchor.valid) {
        return;
    }
    if (deletedIdx == anchor.pageNo) {
        close();
        return;
    }
    if (deletedIdx < anchor.pageNo) {
        --anchor.pageNo;
        syncGeometry();
        updateAirspaceVisibility();
    }
}

void Floating3DOverlayController::onDocumentReset() {
    if (active) {
        close();
    }
}

void Floating3DOverlayController::onOutsideClick() {
    if (!active || !webview) {
        return;
    }
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setSelected";
    msg["selected"] = false;
    webview->postMessageToWeb(msg.dump());
    if (inspectorPanel) {
        inspectorPanel->setSelected(false);
    }
}

void Floating3DOverlayController::handleWebMessage(std::string_view jsonMsg) {
    const auto parsed = srb::json::parse(jsonMsg);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return;
    }
    const auto& obj = *parsed.value;
    const std::string type = obj.getString("type");
    bool skipInspectorForward = false;
    if (type == "modelMetadata") {
        const std::string mid = obj.getString("modelId");
        if (!mid.empty()) {
            activeModelId = mid;
        }
        webReady = obj.getBool("ready", webReady);
        const std::string incomingMode = obj.getString("inspectorMode");
        if (incomingMode == "none" && activeInspectorMode != "none") {
            ExtensionShapesDrawer* drawer = mainWindow ? mainWindow->getExtensionShapesDrawer() : nullptr;
            const bool hadDockedDrawer = drawer && drawer->isOpen() && !drawer->isDetached();
            if (hadDockedDrawer) {
                GtkAllocation preAlloc{};
                if (canvasOverlay) {
                    gtk_widget_get_allocation(canvasOverlay, &preAlloc);
                }
                preRelayoutOverlayW = preAlloc.width;
                pendingNoInspectorRecenter = true;
                drawer->closeDrawer();
            }
            activeInspectorMode = "none";
            if (inspectorPanel) {
                inspectorPanel->hidePanel();
            }
            computeCenteredAnchor(lastDefaultWidth, lastDefaultHeight, true, hadDockedDrawer ? 272.0 : 0.0,
                                  activeFillCanvas,
                                  (activeFillCanvas && anchor.valid) ? anchor.pageNo : static_cast<size_t>(-1));
            syncGeometry();
            if (hadDockedDrawer) {
                auto aliveToken = this->alive;
                g_idle_add(
                        +[](gpointer d) -> gboolean {
                            auto* pair = static_cast<
                                    std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>*>(d);
                            if (pair->second && pair->second->load() && pair->first->isOpen()) {
                                pair->first->syncGeometry();
                                pair->first->updateAirspaceVisibility();
                            }
                            delete pair;
                            return G_SOURCE_REMOVE;
                        },
                        new std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>(this,
                                                                                                       aliveToken));
            }
        }
        if (isNoInspectorMode() && (incomingMode.empty() || incomingMode == "none")) {
            skipInspectorForward = true;
        }
        if (obj.getBool("ready", false) && webview) {
            syncAppContext();
            if (!pendingRestoreStateJson.empty()) {
                const std::string restoreMsg = buildRestoreStateMessage(pendingRestoreStateJson);
                pendingRestoreStateJson.clear();
                if (!restoreMsg.empty()) {
                    webview->postMessageToWeb(restoreMsg);
                }
            }
        }
    }
    if (!skipInspectorForward && inspectorPanel &&
        (type == "modelMetadata" || type == "telemetry" || type == "selectionState")) {
        inspectorPanel->onWebMessage(obj);
    }
}

void Floating3DOverlayController::syncGeometry() {
    if (!active || !webview || !canvasOverlay || !mainWindow) {
        return;
    }
    maybeRecenterAfterDrawerReclaim();
    GtkWidget* toplevel = gtk_widget_get_toplevel(canvasOverlay);
    if (!toplevel || !GTK_IS_WINDOW(toplevel) || !gtk_widget_get_realized(toplevel)) {
        return;
    }

    GtkAllocation ovAlloc{};
    gtk_widget_get_allocation(canvasOverlay, &ovAlloc);
    if (ovAlloc.width < 40 || ovAlloc.height < 40) {
        return;
    }

    BoardView* bv = mainWindow->getMainBoard();
    if (!bv) {
        return;
    }
    const auto& viewPages = bv->getViewPages();
    if (viewPages.empty() || anchor.pageNo >= viewPages.size()) {
        close();
        return;
    }
    SrbPageView* pv = viewPages[anchor.pageNo].get();
    if (!pv) {
        close();
        return;
    }

    const double zoom = bv->getZoom();
    const auto pageLayoutPos = pv->getPixelPosition();
    const auto scrollPos = bv->getScrollHandling() ? bv->getScrollHandling()->getPosition() : srb::util::Point<double>{0.0, 0.0};

    gint boardOffX = 0;
    gint boardOffY = 0;
    if (GtkWidget* bvWidget = bv->getWidget();
        bvWidget && gtk_widget_get_realized(bvWidget) && gtk_widget_get_realized(canvasOverlay)) {
        gtk_widget_translate_coordinates(bvWidget, canvasOverlay, 0, 0, &boardOffX, &boardOffY);
    }

    if (activeFillCanvas && isNoInspectorMode() && ovAlloc.width >= 48 && ovAlloc.height >= 48) {
        const FillCanvasViewportBounds visBounds = computeFillCanvasViewportBounds(
                bv, pv, static_cast<double>(ovAlloc.width), static_cast<double>(ovAlloc.height));
        FillCanvasAnchorParams fillParams;
        fillParams.pageNo = anchor.pageNo;
        fillParams.zoom = zoom;
        fillParams.pageLayoutX = static_cast<double>(pageLayoutPos.x);
        fillParams.pageLayoutY = static_cast<double>(pageLayoutPos.y);
        fillParams.scrollX = scrollPos.x;
        fillParams.scrollY = scrollPos.y;
        fillParams.boardOffsetX = boardOffX;
        fillParams.boardOffsetY = boardOffY;
        fillParams.availVisX = visBounds.x;
        fillParams.availVisY = visBounds.y;
        fillParams.availVisW = visBounds.width;
        fillParams.availVisH = visBounds.height;
        fillParams.marginPx = 6.0;
        anchor = computeFillCanvasPageAnchor(fillParams);
    }

    const ProjectedOverlayRect proj = projectPageAnchorToOverlay(
            anchor, zoom, static_cast<double>(pageLayoutPos.x), static_cast<double>(pageLayoutPos.y), scrollPos.x,
            scrollPos.y, boardOffX, boardOffY, ovAlloc.width, ovAlloc.height);

    if (!proj.visibleInViewport) {
        lastProjectedVisible = false;
        if (webview->isVisible()) {
            webview->setVisible(false);
        }
        return;
    }
    lastProjectedVisible = true;

#ifdef _WIN32
    GdkWindow* gdkWin = gtk_widget_get_window(toplevel);
    HWND mainHwnd = gdkWin ? reinterpret_cast<HWND>(GDK_WINDOW_HWND(gdkWin)) : nullptr;
    if (!mainHwnd || !IsWindow(mainHwnd)) {
        return;
    }
    RECT clientRc{};
    GetClientRect(mainHwnd, &clientRc);
    const int gtkTopW = std::max(1, gtk_widget_get_allocated_width(toplevel));
    const int gtkTopH = std::max(1, gtk_widget_get_allocated_height(toplevel));
    const double scaleX = static_cast<double>(clientRc.right - clientRc.left) / static_cast<double>(gtkTopW);
    const double scaleY = static_cast<double>(clientRc.bottom - clientRc.top) / static_cast<double>(gtkTopH);

    gint ovX = 0;
    gint ovY = 0;
    if (gtk_widget_get_realized(canvasOverlay)) {
        gtk_widget_translate_coordinates(canvasOverlay, toplevel, 0, 0, &ovX, &ovY);
    }

    POINT originPt{static_cast<LONG>(std::lround((ovX + proj.overlayX) * scaleX)),
                   static_cast<LONG>(std::lround((ovY + proj.overlayY) * scaleY))};
    ClientToScreen(mainHwnd, &originPt);

    const int physW = std::max(24, static_cast<int>(std::lround(proj.overlayW * scaleX)));
    const int physH = std::max(24, static_cast<int>(std::lround(proj.overlayH * scaleY)));
    webview->setBoundsScreen(originPt.x, originPt.y, physW, physH);

    if (proj.clipW < proj.overlayW || proj.clipH < proj.overlayH) {
        const int localX = proj.clipX - proj.overlayX;
        const int localY = proj.clipY - proj.overlayY;
        const int physClipX = static_cast<int>(std::lround(localX * scaleX));
        const int physClipY = static_cast<int>(std::lround(localY * scaleY));
        const int physClipW = std::max(1, static_cast<int>(std::lround(proj.clipW * scaleX)));
        const int physClipH = std::max(1, static_cast<int>(std::lround(proj.clipH * scaleY)));
        webview->setClipRegion(physClipX, physClipY, physClipW, physClipH);
    } else {
        webview->clearClipRegion();
    }
#endif
}

void Floating3DOverlayController::updateAirspaceVisibility() {
    const std::string liveLocale = resolvePrimaryLocale(control);
    if (liveLocale != currentTheme.locale) {
        currentTheme.locale = liveLocale;
        currentTheme.rtl = (liveLocale == "ar" || liveLocale == "he");
        if (active && webview) {
            webview->updateThemeVars(currentTheme);
            syncAppContext();
        }
        if (mainWindow && mainWindow->getExtensionShapesDrawer()) {
            mainWindow->getExtensionShapesDrawer()->refreshShapes();
        }
    }
    if (!active || !webview) {
        return;
    }
    if (!isObscured()) {
        syncGeometry();
        if (!active || !webview) {
            return;
        }
    }
    const bool wantVisible = !isObscured() && lastProjectedVisible;
    if (webview->isVisible() != wantVisible) {
        webview->setVisible(wantVisible);
    }
}

void Floating3DOverlayController::updateTheme(const srb::webview::WebViewThemeVars& themeVars) {
    currentTheme = themeVars;
    currentTheme.locale = resolvePrimaryLocale(control);
    currentTheme.rtl = (currentTheme.locale == "ar" || currentTheme.locale == "he");
    if (active && webview) {
        webview->updateThemeVars(currentTheme);
        syncAppContext();
    }
}

void Floating3DOverlayController::documentChanged(DocumentChangeType) {
    if (active && webview) {
        syncAppContext();
    }
}

void Floating3DOverlayController::pageChanged(size_t) {
    if (active && webview) {
        syncAppContext();
    }
}

void Floating3DOverlayController::pageSelected(size_t) {
    if (active && webview) {
        syncAppContext();
    }
}

void Floating3DOverlayController::syncAppContext() {
    if (!active || !webview) {
        return;
    }
    const std::string locale = resolvePrimaryLocale(control);
    const bool rtl = (locale == "ar" || locale == "he");
    const std::string theme = (control && control->getSettings())
                                      ? control->getSettings()->getSersifTheme()
                                      : (currentTheme.isLight ? "light" : "eclipse");
    const bool isLight = currentTheme.isLight;
    bool boardIsLight = currentTheme.isLight;

    size_t pageIdx = 0;
    if (anchor.valid) {
        pageIdx = anchor.pageNo;
    } else if (control) {
        pageIdx = control->getCurrentPageNo();
    }

    PageRef activePage;
    if (mainWindow) {
        if (BoardView* bv = mainWindow->getMainBoard()) {
            const auto& viewPages = bv->getViewPages();
            if (!viewPages.empty()) {
                const size_t idx = std::min(pageIdx, viewPages.size() - 1);
                if (viewPages[idx]) {
                    activePage = viewPages[idx]->getPage();
                }
            }
        }
    }
    if (!activePage && control) {
        if (Document* doc = control->getDocument()) {
            if (doc->try_lock_shared()) {
                const size_t count = doc->getPageCount();
                if (count > 0) {
                    activePage = doc->getPage(std::min(pageIdx, count - 1));
                }
                doc->unlock_shared();
            }
        }
    }
    if (activePage) {
        const Color bg = activePage->getBackgroundColor();
        const double lum = 0.2126 * bg.red + 0.7152 * bg.green + 0.0722 * bg.blue;
        boardIsLight = (lum > 128.0);
    }

    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setAppContext";
    msg["locale"] = locale;
    msg["rtl"] = rtl;
    msg["theme"] = theme;
    msg["isLight"] = isLight;
    msg["boardIsLight"] = boardIsLight;
    msg["fillCanvas"] = isFillCanvasMode();
    webview->postMessageToWeb(msg.dump());
}

void Floating3DOverlayController::onMainWindowStateChanged(GdkWindowState newState) {
    mainWindowMinimized = ((newState & (GDK_WINDOW_STATE_ICONIFIED | GDK_WINDOW_STATE_WITHDRAWN)) != 0);
    updateAirspaceVisibility();
}

void Floating3DOverlayController::showNonCrashingNotice(std::string_view message) {
    g_warning("[3D Overlay] %s", std::string(message).c_str());
    if (!canvasOverlay || !GTK_IS_OVERLAY(canvasOverlay)) {
        return;
    }
    GtkWidget* bar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(bar), GTK_MESSAGE_WARNING);
    gtk_info_bar_set_show_close_button(GTK_INFO_BAR(bar), TRUE);
    gtk_widget_set_halign(bar, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(bar, GTK_ALIGN_START);
    gtk_widget_set_margin_top(bar, 12);

    const std::string msgStr(message);
    GtkWidget* lbl = gtk_label_new(msgStr.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_container_add(GTK_CONTAINER(gtk_info_bar_get_content_area(GTK_INFO_BAR(bar))), lbl);

    g_signal_connect(bar, "response", G_CALLBACK(+[](GtkInfoBar* b, gint, gpointer) { gtk_widget_destroy(GTK_WIDGET(b)); }),
                     nullptr);
    gtk_overlay_add_overlay(GTK_OVERLAY(canvasOverlay), bar);
    gtk_widget_show_all(bar);
}

void Floating3DOverlayController::handleInsertToBoard(std::string_view kind, std::string_view data, double width,
                                                      double height, std::string_view metadata) {
    auto* extSvc = control ? control->getExtensionService() : nullptr;
    if (!extSvc || activeExtensionId.empty() || data.empty()) {
        return;
    }
    srb::json::JsonValue params = srb::json::JsonValue::object();
    if (isNoInspectorMode() && width > 8.0 && height > 8.0) {
        size_t targetPageNo = anchor.valid ? anchor.pageNo : control->getCurrentPageNo();
        double pageW = 595.0;
        double pageH = 842.0;
        BoardView* bv = mainWindow ? mainWindow->getMainBoard() : nullptr;
        if (bv && !bv->getViewPages().empty()) {
            targetPageNo = std::min(targetPageNo, bv->getViewPages().size() - 1);
            if (SrbPageView* pv = bv->getViewPages()[targetPageNo].get(); pv && pv->getPage()) {
                pageW = pv->getPage()->getWidth();
                pageH = pv->getPage()->getHeight();
            }
        } else if (Document* doc = control->getDocument()) {
            doc->lock_shared();
            const size_t cnt = doc->getPageCount();
            if (cnt > 0) {
                targetPageNo = std::min(targetPageNo, cnt - 1);
                if (PageRef pg = doc->getPage(targetPageNo)) {
                    pageW = pg->getWidth();
                    pageH = pg->getHeight();
                }
            }
            doc->unlock_shared();
        }
        double maxW = pageW * 0.88;
        double maxH = pageH * 0.84;
        double centerX = pageW * 0.5;
        double centerY = pageH * 0.5;
        if (bv) {
            if (auto* vis = bv->getVisibleRect(targetPageNo)) {
                if (vis->width > 60.0 && vis->height > 60.0) {
                    maxW = std::min(maxW, vis->width * 0.88);
                    maxH = std::min(maxH, vis->height * 0.84);
                    centerX = vis->x + vis->width * 0.5;
                    centerY = vis->y + vis->height * 0.5;
                }
                delete vis;
            }
        }
        const double scale = std::min({1.0, maxW / width, maxH / height});
        const double stampW = width * scale;
        const double stampH = height * scale;
        const double stampX = std::clamp(centerX - stampW * 0.5, 0.0, std::max(0.0, pageW - stampW));
        const double stampY = std::clamp(centerY - stampH * 0.5, 0.0, std::max(0.0, pageH - stampH));

        params["pageIndex"] = static_cast<int64_t>(targetPageNo);
        params["x"] = stampX;
        params["y"] = stampY;
        params["width"] = stampW;
        params["height"] = stampH;
    } else if (anchor.valid) {
        params["pageIndex"] = static_cast<int64_t>(anchor.pageNo);
        params["x"] = anchor.pageX;
        params["y"] = anchor.pageY;
        params["width"] = anchor.pageWidth;
        params["height"] = anchor.pageHeight;
    } else {
        params["width"] = width > 8.0 ? width : 320.0;
        params["height"] = height > 8.0 ? height : 240.0;
    }
    const std::string method = (kind == "svg") ? "board/insertSvg" : "board/insertImage";
    if (kind == "svg") {
        params["svgContent"] = std::string(data);
    } else {
        params["dataBase64"] = std::string(data);
        if (!metadata.empty()) {
            params["extensionMetadata"] = std::string(metadata);
        }
    }
    bool handled = false;
    int errCode = 0;
    std::string errMsg;
    (void)extSvc->dispatchBoardRpc(activeExtensionId, method, params, handled, errCode, errMsg);
    if (!handled && !errMsg.empty()) {
        showNonCrashingNotice(errMsg);
    }
}

void Floating3DOverlayController::handleAccelerator(uint32_t vk, bool ctrl, bool shift, bool alt) {
    if (!control || !mainWindow || alt) {
        return;
    }
#ifdef _WIN32
    if (vk == VK_ESCAPE && !ctrl && !shift) {
        if (isNoInspectorMode() && webReady && webview) {
            webview->postMessageToWeb(R"({"type":"escape"})");
            return;
        }
        auto aliveToken = this->alive;
        g_idle_add(
                +[](gpointer d) -> gboolean {
                    auto* pair =
                            static_cast<std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>*>(d);
                    if (pair->second && pair->second->load()) {
                        pair->first->close();
                    }
                    delete pair;
                    return G_SOURCE_REMOVE;
                },
                new std::pair<Floating3DOverlayController*, std::shared_ptr<std::atomic_bool>>(this, aliveToken));
        return;
    }
    auto fireAction = [this](Action act) {
        if (auto* db = control->getActionDatabase()) {
            if (auto gAct = db->getAction(act)) {
                g_action_activate(G_ACTION(gAct.get()), nullptr);
            }
        }
    };
    if (vk == VK_F11 && !ctrl && !shift) {
        fireAction(Action::FULLSCREEN);
        return;
    }
    if (ctrl && !shift && vk == 'S') {
        fireAction(Action::SAVE);
        return;
    }
    if (ctrl && !shift && vk == 'Z') {
        fireAction(Action::UNDO);
        return;
    }
    if (ctrl && shift && vk == 'K') {
        if (GtkWidget* w = mainWindow->getWindow()) {
            srb::ext::CommandPaletteDialog::show(GTK_WINDOW(w), control);
        }
        return;
    }
    if (ctrl && shift && vk == 'X') {
        if (auto* sb = control->getSidebar()) {
            sb->showExtensionsSidebar();
        }
    }
#else
    (void)vk;
    (void)ctrl;
    (void)shift;
#endif
}

/*
 * Sersif Board
 *
 * Controller managing the transparent floating 3D WebView overlay over
 * `#sersifCanvasOverlay`, including page-anchored scroll/zoom/clipping sync,
 * DPI-safe DirectComposition + hit-test clipping, modal/popover airspace guarding,
 * theme/locale propagation, inspector WebMessage bridging, and Board RPC bridging.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <gdk/gdk.h>
#include <glib-object.h>
#include <gtk/gtk.h>

#include "extensions/SersifExtensionService.h"
#include "extensions/webview/INativeWebView.h"
#include "model/DocumentChangeType.h"
#include "model/DocumentListener.h"

class BoardView;
class Control;
class Floating3DInspectorPanel;
class MainWindow;
class SrbPageView;

struct PageAnchor {
    size_t pageNo = 0;
    double pageX = 0.0;      // Document page units (1/72 pt, SrbPage space)
    double pageY = 0.0;
    double pageWidth = 420.0;
    double pageHeight = 360.0;
    bool valid = false;
};

struct ProjectedOverlayRect {
    int overlayX = 0;        // Relative to #sersifCanvasOverlay
    int overlayY = 0;
    int overlayW = 0;
    int overlayH = 0;
    int clipX = 0;           // Clip rect in overlay-local coordinates (inside [0, viewportW] x [0, viewportH])
    int clipY = 0;
    int clipW = 0;
    int clipH = 0;
    bool visibleInViewport = false;
};

[[nodiscard]] ProjectedOverlayRect projectPageAnchorToOverlay(
        const PageAnchor& anchor, double zoom,
        double pageLayoutX, double pageLayoutY,
        double scrollX, double scrollY,
        int boardOffsetX, int boardOffsetY,
        int viewportW, int viewportH);

struct FillCanvasAnchorParams {
    size_t pageNo = 0;
    double zoom = 1.0;
    double pageLayoutX = 0.0;
    double pageLayoutY = 0.0;
    double scrollX = 0.0;
    double scrollY = 0.0;
    int boardOffsetX = 0;
    int boardOffsetY = 0;
    double availVisX = 0.0;
    double availVisY = 0.0;
    double availVisW = 0.0;
    double availVisH = 0.0;
    double marginPx = 6.0;
};

struct FillCanvasViewportBounds {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
};

[[nodiscard]] PageAnchor computeFillCanvasPageAnchor(const FillCanvasAnchorParams& params) noexcept;

class Floating3DOverlayController: public DocumentListener {
public:
    Floating3DOverlayController(MainWindow* mainWindow, Control* control, GtkWidget* canvasOverlay);
    ~Floating3DOverlayController() override;

    Floating3DOverlayController(const Floating3DOverlayController&) = delete;
    Floating3DOverlayController& operator=(const Floating3DOverlayController&) = delete;

    bool open(const srb::ext::WebviewLaunchRequest& req, std::string* errorOut = nullptr);
    bool openWithState(const srb::ext::WebviewLaunchRequest& req, const PageAnchor& customAnchor,
                       std::string_view initialStateJson, std::string* errorOut = nullptr);
    void close();
    [[nodiscard]] bool isOpen() const noexcept { return active; }
    [[nodiscard]] bool isNoInspectorMode() const noexcept { return activeInspectorMode == "none"; }
    [[nodiscard]] bool isFillCanvasMode() const noexcept { return activeFillCanvas && isNoInspectorMode(); }
    [[nodiscard]] const std::string& getActiveInspectorMode() const noexcept { return activeInspectorMode; }
    [[nodiscard]] const std::string& getActiveExtensionId() const noexcept { return activeExtensionId; }
    [[nodiscard]] const std::string& getActiveModelId() const noexcept { return activeModelId; }
    [[nodiscard]] const PageAnchor& getAnchor() const noexcept { return anchor; }

    void syncGeometry();
    void updateAirspaceVisibility();
    void updateTheme(const srb::webview::WebViewThemeVars& themeVars);
    void onMainWindowStateChanged(GdkWindowState newState);

    void attachNewBoardHub(GtkWidget* hubBackdrop);
    void attachWelcomeScreen(GtkWidget* welcomeWidget);
    void setInspectorPanel(Floating3DInspectorPanel* panel);
    void setInspectorWindow(GtkWidget* window);

    void switchModel(std::string_view modelId);
    void postWebMessage(std::string_view jsonOrText);

    void onPageDeleted(size_t deletedIdx);
    void onDocumentReset();
    void onOutsideClick();

    // DocumentListener interface
    void documentChanged(DocumentChangeType type) override;
    void pageChanged(size_t page) override;
    void pageSelected(size_t page) override;

    static void setExternalObscured(bool obscured);
    [[nodiscard]] static bool isExternalObscured() noexcept;

private:
    [[nodiscard]] bool isObscured() const;
    bool openInternal(const srb::ext::WebviewLaunchRequest& req, const PageAnchor* customAnchor,
                      std::string_view initialStateJson, std::string* errorOut);
    void computeCenteredAnchor(double defaultWidth, double defaultHeight, bool noInspector,
                               double reclaimedDrawerW = 0.0, bool fillCanvas = false,
                               size_t preferredPageNo = static_cast<size_t>(-1));
    [[nodiscard]] FillCanvasViewportBounds computeFillCanvasViewportBounds(
            BoardView* bv, SrbPageView* pv, double fallbackW, double fallbackH,
            double reclaimedDrawerW = 0.0) const;
    void maybeRecenterAfterDrawerReclaim();
    void showNonCrashingNotice(std::string_view message);
    void installSignalHooks();
    void removeSignalHooks();
    void connectBoardHooks();
    void disconnectBoardHooks();
    void handleWebMessage(std::string_view jsonMsg);
    void handleAccelerator(uint32_t vk, bool ctrl, bool shift, bool alt);
    void handleInsertToBoard(std::string_view kind, std::string_view data, double width, double height,
                             std::string_view metadata);
    void syncAppContext();

    static gboolean onWidgetMapHook(GSignalInvocationHint* ihint, guint nParams, const GValue* paramValues,
                                    gpointer userData);
    static gboolean onWidgetUnmapHook(GSignalInvocationHint* ihint, guint nParams, const GValue* paramValues,
                                      gpointer userData);

    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    GtkWidget* canvasOverlay = nullptr;
    GtkWidget* hubBackdrop = nullptr;
    GtkWidget* welcomeWidget = nullptr;
    Floating3DInspectorPanel* inspectorPanel = nullptr;
    GtkWidget* inspectorWindow = nullptr;

    std::unique_ptr<srb::webview::INativeWebView> webview;
    std::shared_ptr<std::atomic_bool> alive = std::make_shared<std::atomic_bool>(true);

    bool active = false;
    bool activeFillCanvas = false;
    bool webReady = false;
    bool pendingNoInspectorRecenter = false;
    int preRelayoutOverlayW = 0;
    bool mainWindowMinimized = false;
    bool lastProjectedVisible = true;
    std::string activeExtensionId;
    std::string activeModelId;
    std::string activeInspectorMode;
    double lastDefaultWidth = 460.0;
    double lastDefaultHeight = 380.0;
    std::string pendingRestoreStateJson;
    srb::webview::WebViewThemeVars currentTheme;

    PageAnchor anchor;

    GtkAdjustment* hookedHAdj = nullptr;
    GtkAdjustment* hookedVAdj = nullptr;
    gulong hAdjHandler = 0;
    gulong vAdjHandler = 0;
    BoardView* hookedBoardView = nullptr;

    std::vector<GtkWidget*> mappedPopups;
    gulong mapHookId = 0;
    gulong unmapHookId = 0;
    gulong overlayAllocHandler = 0;
    gulong hubShowHandler = 0;
    gulong hubHideHandler = 0;
    gulong welcomeShowHandler = 0;
    gulong welcomeHideHandler = 0;
};

/*
 * Sersif Board
 *
 * Dockable / detachable 3D inspector panel controlling rendering styles,
 * manipulation gizmos, clipping plane, dynamic shape parameters, formulas,
 * and offline 3D model imports for the active 3D WebView overlay.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <gtk/gtk.h>

#include "util/JsonValue.h"

class Control;
class Floating3DOverlayController;
class MainWindow;

class Floating3DInspectorPanel {
public:
    Floating3DInspectorPanel(MainWindow* mainWindow, Control* control, Floating3DOverlayController* overlayCtrl);
    ~Floating3DInspectorPanel();

    Floating3DInspectorPanel(const Floating3DInspectorPanel&) = delete;
    Floating3DInspectorPanel& operator=(const Floating3DInspectorPanel&) = delete;

    [[nodiscard]] GtkWidget* getWidget() const noexcept { return rootHost; }
    [[nodiscard]] GtkWidget* getDetachedWindow() const noexcept { return detachedWindow; }
    [[nodiscard]] bool isVisualDetached() const noexcept { return embeddedMode ? embeddedDetached : detached; }

    void showForOverlay(std::string_view title);
    void hidePanel();
    void updateTheme(bool isLight);
    void onWebMessage(const srb::json::JsonValue& msg);
    void setSelected(bool selected);
    void clearOverlayController() noexcept { overlayCtrl = nullptr; }
    void setEmbeddedCallbacks(std::function<void()> onBackToShapes, std::function<void()> onShow,
                              std::function<void()> onHide, std::function<void()> onToggleDetach = {});
    void setEmbeddedDetachedState(bool isDetached);
    void setShowBackButton(bool show);

private:
    struct StyleState {
        std::string gizmoMode = "orbit";
        std::string renderMode = "solid-edges";
        std::string primaryColor = "#38bdf8";
        std::string edgeColor = "#e2e8f0";
        std::string accentColor = "#f59e0b";
        double opacity = 0.88;
        double scale = 1.0;
        bool showAxes = true;
        bool showLabels = true;
        bool showFrame = false;
        bool autoRotate = false;
        bool clipEnabled = false;
        std::string clipAxis = "y";
        double clipOffset = 0.0;
    };

    void buildUi();
    void rebuildDynamicParams(const srb::json::JsonValue* paramsArr);
    void rebuildOrUpdateControls(const srb::json::JsonValue& msg);
    void updateSectionVisibility();
    void syncStyleWidgetsFromState();
    void sendStyleUpdate();
    void sendParamUpdate(std::string_view key, const srb::json::JsonValue& val);
    void sendInvokeAction(std::string_view action, const srb::json::JsonValue& val = {});
    void sendFormulaUpdate();
    void sendParametricUpdate();
    void handleImportCustomModel();
    void toggleCollapsed();
    void toggleDetached();
    void dockBack();

    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    Floating3DOverlayController* overlayCtrl = nullptr;

    GtkCssProvider* cssProvider = nullptr;
    bool isLightTheme = false;
    bool syncingFromWeb = false;
    bool overlayVisible = false;
    bool collapsed = false;
    bool detached = false;

    std::string activeModelId;
    StyleState style;

    GtkWidget* rootHost = nullptr;
    GtkWidget* collapseTabBtn = nullptr;
    GtkWidget* revealer = nullptr;
    GtkWidget* dockSlot = nullptr;
    GtkWidget* panelContent = nullptr;
    GtkWidget* detachedWindow = nullptr;

    GtkWidget* titleLabel = nullptr;
    GtkWidget* backBtn = nullptr;
    GtkWidget* collapseBtn = nullptr;
    GtkWidget* detachBtn = nullptr;

    bool embeddedMode = false;
    bool embeddedDetached = false;
    bool showBackButton = true;
    bool controlsMode = false;
    std::function<void()> onBackToShapesCb;
    std::function<void()> onShowCb;
    std::function<void()> onHideCb;
    std::function<void()> onToggleDetachCb;

    struct ModePill {
        std::string id;
        GtkWidget* btn = nullptr;
    };
    std::vector<ModePill> gizmoPills;
    std::vector<ModePill> renderPills;
    std::vector<ModePill> clipAxisPills;
    std::vector<ModePill> controlTabPills;

    struct ControlPillItem {
        srb::json::JsonValue value;
        std::string action;
        GtkWidget* btn = nullptr;
    };
    struct ControlItemHandle {
        std::string sectionId;
        std::string key;
        std::string type;
        GtkWidget* primaryWidget = nullptr;
        GtkWidget* extraWidget = nullptr;
        GtkWidget* secondaryWidget = nullptr;
        GtkWidget* containerWidget = nullptr;
        std::shared_ptr<std::string> syncedText;
        std::shared_ptr<srb::json::JsonValue> actionVal;
        std::vector<ControlPillItem> pills;
        std::vector<std::pair<GtkWidget*, GtkWidget*>> infoRows;
    };
    std::vector<ControlItemHandle> controlItems;
    std::string tabsSignature;
    std::string controlsSignature;
    std::string stampTargetsSignature;
    std::string stampTargetKey = "stampTarget";
    std::string resetActionName;

    GtkWidget* hintLbl = nullptr;
    GtkWidget* controlsRootBox = nullptr;
    GtkWidget* tabsFlowBox = nullptr;
    GtkWidget* sectionsBox = nullptr;

    GtkWidget* manipCard = nullptr;
    GtkWidget* renderCard = nullptr;
    GtkWidget* colorsCard = nullptr;
    GtkWidget* transformCard = nullptr;
    GtkWidget* clipCard = nullptr;

    GtkWidget* primaryColorBtn = nullptr;
    GtkWidget* edgeColorBtn = nullptr;
    GtkWidget* accentColorBtn = nullptr;

    GtkWidget* opacityScale = nullptr;
    GtkWidget* axesSwitch = nullptr;
    GtkWidget* labelsSwitch = nullptr;
    GtkWidget* frameSwitch = nullptr;
    GtkWidget* autoRotateSwitch = nullptr;

    GtkWidget* clipSwitch = nullptr;
    GtkWidget* clipOffsetScale = nullptr;

    GtkWidget* dynamicParamsFrame = nullptr;
    GtkWidget* dynamicParamsBox = nullptr;

    GtkWidget* formulaSection = nullptr;
    GtkWidget* formulaEntry = nullptr;

    GtkWidget* parametricSection = nullptr;
    GtkWidget* paramFxEntry = nullptr;
    GtkWidget* paramFyEntry = nullptr;
    GtkWidget* paramFzEntry = nullptr;
    GtkWidget* paramUMinEntry = nullptr;
    GtkWidget* paramUMaxEntry = nullptr;
    GtkWidget* paramVMinEntry = nullptr;
    GtkWidget* paramVMaxEntry = nullptr;

    GtkWidget* importSection = nullptr;
    GtkWidget* telemetryLabel = nullptr;

    GtkWidget* stampTargetRow = nullptr;
    GtkWidget* stampTargetCombo = nullptr;
    GtkWidget* resetBtn = nullptr;
    GtkWidget* stampBtn = nullptr;
};

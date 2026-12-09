/*
 * Sersif Board
 *
 * Interactive, page-anchored, backgroundless 3D overlay manager over the whiteboard canvas
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include "control/zoom/ZoomListener.h"

class Control;
class MainWindow;

struct Sersif3DVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Sersif3DEdge {
    size_t a = 0;
    size_t b = 0;
    uint32_t color = 0x38bdf8U;
    double width = 2.4;
    bool dashed = false;
};

struct Sersif3DFace {
    std::vector<size_t> indices;
    uint32_t color = 0x38bdf8U;
    double alpha = 0.14;
};

struct Sersif3DMeshSpec {
    std::string id = "object-3d";
    std::string title = "Objet 3D";
    std::vector<Sersif3DVec3> vertices;
    std::vector<Sersif3DEdge> edges;
    std::vector<Sersif3DFace> faces;

    double initialYaw = 0.62;
    double initialPitch = 0.42;
    double initialRoll = 0.0;
    double sizePx = 240.0;

    bool showHiddenDashed = true;
    bool showFaces = false;  // Transparent wireframe by default (no background fill)
    bool showAxes = false;
    bool replaceExisting = false;

    uint32_t edgeColor = 0x38bdf8U;
    uint32_t faceColor = 0x38bdf8U;
    double edgeWidth = 2.4;
};

/**
 * Manages interactive, completely transparent 3D overlays anchored to document pages
 * over the whiteboard canvas (#sersifCanvasOverlay), scrolling and zooming seamlessly
 * with their host page and supporting independent duplication.
 */
class Sersif3DOverlayManager: public ZoomListener {
public:
    struct ObjectInstance;

    Sersif3DOverlayManager(MainWindow* mainWindow, Control* control);
    ~Sersif3DOverlayManager() override;

    Sersif3DOverlayManager(const Sersif3DOverlayManager&) = delete;
    Sersif3DOverlayManager& operator=(const Sersif3DOverlayManager&) = delete;

    uint64_t showMesh(const Sersif3DMeshSpec& spec);
    uint64_t duplicateByUid(uint64_t uid);
    bool removeByUid(uint64_t uid);
    bool removeById(const std::string& id);
    void clearAll();
    void syncAllPositions();
    size_t count() const;

    void zoomChanged() override;

private:
    void ensureViewportHooks();
    void disconnectViewportHooks();
    void initDefaultDocAnchor(ObjectInstance& inst, double desiredScreenSizePx, size_t stackIndex);
    void updateDocAnchorFromOverlay(ObjectInstance& inst);
    void syncInstancePosition(ObjectInstance& inst);
    uint64_t createWidgetForInstance(std::unique_ptr<ObjectInstance> inst);
    void detachWidget(ObjectInstance& inst);
    void stampToBoard(ObjectInstance& inst);

    static void onViewportChanged(gpointer userData);
    static gboolean onOverlayGetChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                              gpointer userData);
    static gboolean onDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static gboolean onButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onMotionNotify(GtkWidget* widget, GdkEventMotion* ev, gpointer userData);
    static gboolean onButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onScroll(GtkWidget* widget, GdkEventScroll* ev, gpointer userData);
    static gboolean onEnterNotify(GtkWidget* widget, GdkEventCrossing* ev, gpointer userData);
    static gboolean onLeaveNotify(GtkWidget* widget, GdkEventCrossing* ev, gpointer userData);

private:
    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    GtkWidget* canvasOverlay = nullptr;
    gulong overlayPosHandlerId = 0;
    gulong overlayAllocHandlerId = 0;
    GtkWidget* hookedCanvasWidget = nullptr;
    gulong canvasAllocHandlerId = 0;
    GtkAdjustment* hookedHAdj = nullptr;
    gulong hAdjHandlerId = 0;
    GtkAdjustment* hookedVAdj = nullptr;
    gulong vAdjHandlerId = 0;
    bool zoomListenerAttached = false;
    bool viewportCallbacksActive = false;
    uint64_t nextUid = 1;
    std::vector<std::unique_ptr<ObjectInstance>> instances;
};

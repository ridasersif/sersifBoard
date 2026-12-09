#include "Sersif3DOverlayManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <mutex>
#include <utility>

#include "control/Control.h"
#include "control/zoom/ZoomControl.h"
#include "gui/MainWindow.h"
#include "gui/PageView.h"
#include "gui/XournalView.h"
#include "gui/scroll/ScrollHandling.h"
#include "model/Document.h"
#include "model/Layer.h"
#include "model/Point.h"
#include "model/Stroke.h"
#include "model/StrokeStyle.h"
#include "model/XojPage.h"
#include "undo/InsertUndoAction.h"
#include "undo/UndoRedoHandler.h"

namespace {

constexpr double kSidePad = 40.0;
constexpr double kTopPad = 36.0;
constexpr double kBottomPad = 48.0;
constexpr double kMinWidgetW = 340.0;
constexpr double kMinDocSize = 60.0;
constexpr double kMaxDocSize = 900.0;
constexpr double kMinScreenSizePx = 36.0;
constexpr double kMaxScreenSizePx = 1400.0;
constexpr double kCamDist = 4.6;
constexpr double kPi = 3.14159265358979323846;

enum class DragMode { None, Rotate, Move };

enum class PillAction {
    None = -1,
    Move = 0,
    Duplicate,
    ZoomOut,
    ZoomIn,
    ToggleHidden,
    ToggleFaces,
    ToggleAxes,
    ResetAngle,
    StampToBoard,
    Close,
    Count
};

struct PillButtonRect {
    PillAction action = PillAction::None;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

using Mat3 = std::array<std::array<double, 3>, 3>;

Sersif3DVec3 operator+(const Sersif3DVec3& a, const Sersif3DVec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Sersif3DVec3 operator-(const Sersif3DVec3& a, const Sersif3DVec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Sersif3DVec3 operator*(const Sersif3DVec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }

double dotVec(const Sersif3DVec3& a, const Sersif3DVec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Sersif3DVec3 crossVec(const Sersif3DVec3& a, const Sersif3DVec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double normVec(const Sersif3DVec3& a) { return std::sqrt(dotVec(a, a)); }

Sersif3DVec3 normalizeVec(const Sersif3DVec3& a) {
    double n = normVec(a);
    return (n > 1e-9) ? Sersif3DVec3{a.x / n, a.y / n, a.z / n} : Sersif3DVec3{0.0, 0.0, 1.0};
}

Mat3 makeIdentity() {
    return {{{{1.0, 0.0, 0.0}}, {{0.0, 1.0, 0.0}}, {{0.0, 0.0, 1.0}}}};
}

Mat3 makeRotX(double a) {
    double c = std::cos(a);
    double s = std::sin(a);
    return {{{{1.0, 0.0, 0.0}}, {{0.0, c, -s}}, {{0.0, s, c}}}};
}

Mat3 makeRotY(double a) {
    double c = std::cos(a);
    double s = std::sin(a);
    return {{{{c, 0.0, s}}, {{0.0, 1.0, 0.0}}, {{-s, 0.0, c}}}};
}

Mat3 makeRotZ(double a) {
    double c = std::cos(a);
    double s = std::sin(a);
    return {{{{c, -s, 0.0}}, {{s, c, 0.0}}, {{0.0, 0.0, 1.0}}}};
}

Mat3 mulMat(const Mat3& A, const Mat3& B) {
    Mat3 C{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            C[i][j] = A[i][0] * B[0][j] + A[i][1] * B[1][j] + A[i][2] * B[2][j];
        }
    }
    return C;
}

void orthonormalize(Mat3& M) {
    Sersif3DVec3 c0{M[0][0], M[1][0], M[2][0]};
    Sersif3DVec3 c1{M[0][1], M[1][1], M[2][1]};
    c0 = normalizeVec(c0);
    c1 = normalizeVec(c1 - c0 * dotVec(c0, c1));
    Sersif3DVec3 c2 = normalizeVec(crossVec(c0, c1));
    M[0][0] = c0.x;
    M[1][0] = c0.y;
    M[2][0] = c0.z;
    M[0][1] = c1.x;
    M[1][1] = c1.y;
    M[2][1] = c1.z;
    M[0][2] = c2.x;
    M[1][2] = c2.y;
    M[2][2] = c2.z;
}

Sersif3DVec3 mulMatVec(const Mat3& M, const Sersif3DVec3& v) {
    return {
            M[0][0] * v.x + M[0][1] * v.y + M[0][2] * v.z,
            M[1][0] * v.x + M[1][1] * v.y + M[1][2] * v.z,
            M[2][0] * v.x + M[2][1] * v.y + M[2][2] * v.z,
    };
}

Mat3 makeEuler(double yaw, double pitch, double roll) {
    return mulMat(makeRotZ(roll), mulMat(makeRotX(pitch), makeRotY(yaw)));
}

void rgbFromHex(uint32_t hex, double& r, double& g, double& b) {
    r = static_cast<double>((hex >> 16) & 0xFFU) / 255.0;
    g = static_cast<double>((hex >> 8) & 0xFFU) / 255.0;
    b = static_cast<double>(hex & 0xFFU) / 255.0;
}

void drawRoundedRect(cairo_t* cr, double x, double y, double w, double h, double rad) {
    double r = std::min(rad, std::min(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -kPi * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, kPi * 0.5);
    cairo_arc(cr, x + r, y + h - r, r, kPi * 0.5, kPi);
    cairo_arc(cr, x + r, y + r, r, kPi, kPi * 1.5);
    cairo_close_path(cr);
}

void setWidgetCursor(GtkWidget* w, const char* name) {
    if (!w) {
        return;
    }
    GdkWindow* gw = gtk_widget_get_window(w);
    if (!gw) {
        return;
    }
    if (!name) {
        gdk_window_set_cursor(gw, nullptr);
        return;
    }
    GdkCursor* c = gdk_cursor_new_from_name(gtk_widget_get_display(w), name);
    if (!c && std::string(name) == "grab") {
        c = gdk_cursor_new_from_name(gtk_widget_get_display(w), "fleur");
    }
    if (c) {
        gdk_window_set_cursor(gw, c);
        g_object_unref(c);
    }
}

void getScrollOffsets(XournalView* xv, double& scrollX, double& scrollY) {
    scrollX = 0.0;
    scrollY = 0.0;
    if (!xv) {
        return;
    }
    if (ScrollHandling* sh = xv->getScrollHandling()) {
        if (GtkAdjustment* hadj = sh->getHorizontal()) {
            scrollX = gtk_adjustment_get_value(hadj);
        }
        if (GtkAdjustment* vadj = sh->getVertical()) {
            scrollY = gtk_adjustment_get_value(vadj);
        }
    }
}

size_t findNearestPageForCanvasPoint(XournalView* xv, double canvasX, double canvasY, double& outPagePxX,
                                      double& outPagePxY) {
    outPagePxX = 0.0;
    outPagePxY = 0.0;
    if (!xv) {
        return 0;
    }
    const auto& pages = xv->getViewPages();
    size_t bestIdx = 0;
    double bestDist = std::numeric_limits<double>::max();
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto& pvPtr = pages[i];
        if (!pvPtr || !pvPtr->getPage()) {
            continue;
        }
        auto pos = pvPtr->getPixelPosition();
        double px = static_cast<double>(pos.x);
        double py = static_cast<double>(pos.y);
        double pw = pvPtr->getDisplayWidthDouble();
        double ph = pvPtr->getDisplayHeight();

        double dx = (canvasX < px) ? (px - canvasX) : (canvasX > px + pw ? canvasX - (px + pw) : 0.0);
        double dy = (canvasY < py) ? (py - canvasY) : (canvasY > py + ph ? canvasY - (py + ph) : 0.0);
        double d2 = dx * dx + dy * dy;
        if (d2 < bestDist) {
            bestDist = d2;
            bestIdx = i;
            outPagePxX = px;
            outPagePxY = py;
            if (d2 == 0.0) {
                break;
            }
        }
    }
    return bestIdx;
}

}  // namespace

struct Sersif3DOverlayManager::ObjectInstance {
    uint64_t uid = 0;
    Sersif3DOverlayManager* owner = nullptr;
    Sersif3DMeshSpec spec;

    std::vector<Sersif3DVec3> normVertices;
    std::vector<Sersif3DVec3> faceLocalNormals;
    std::vector<std::vector<size_t>> edgeAdjacentFaces;

    // Document-space anchor (tracks page scrolling & zoom seamlessly!)
    size_t pageNr = 0;
    double docCenterX = 250.0;
    double docCenterY = 260.0;
    double docSize = 200.0;

    // Computed overlay-space pixels
    double overlayX = 240.0;
    double overlayY = 140.0;
    double sizePx = 240.0;
    int lastAllocW = 0;
    int lastAllocH = 0;
    bool visibleInViewport = false;

    Mat3 rot = makeIdentity();
    bool showHiddenDashed = true;
    bool showFaces = false;
    bool showAxes = false;

    bool isHovered = false;
    DragMode dragMode = DragMode::None;
    double dragStartRootX = 0.0;
    double dragStartRootY = 0.0;
    double dragStartObjX = 0.0;
    double dragStartObjY = 0.0;
    double lastMotionX = 0.0;
    double lastMotionY = 0.0;
    PillAction hoveredBtn = PillAction::None;
    gint64 stampedFeedbackUntilUs = 0;

    GtkWidget* widget = nullptr;

    double widgetWidth() const { return std::max(kMinWidgetW, this->sizePx + 2.0 * kSidePad); }
    double widgetHeight() const { return this->sizePx + kTopPad + kBottomPad; }
    double cubeCenterX() const { return widgetWidth() * 0.5; }
    double cubeCenterY() const { return kTopPad + this->sizePx * 0.5; }
    double baseScalePx() const { return this->sizePx * 0.31; }

    void prepareGeometry() {
        normVertices.clear();
        faceLocalNormals.clear();
        edgeAdjacentFaces.clear();

        if (spec.vertices.empty()) {
            return;
        }

        Sersif3DVec3 centroid{};
        for (const auto& v: spec.vertices) {
            centroid = centroid + v;
        }
        centroid = centroid * (1.0 / static_cast<double>(spec.vertices.size()));

        double maxDist = 0.0;
        for (const auto& v: spec.vertices) {
            maxDist = std::max(maxDist, normVec(v - centroid));
        }
        if (maxDist < 1e-6) {
            maxDist = 1.0;
        }

        const double invScale = std::sqrt(3.0) / maxDist;
        normVertices.reserve(spec.vertices.size());
        for (const auto& v: spec.vertices) {
            normVertices.push_back((v - centroid) * invScale);
        }

        faceLocalNormals.reserve(spec.faces.size());
        for (const auto& face: spec.faces) {
            Sersif3DVec3 n{0.0, 0.0, 1.0};
            if (face.indices.size() >= 3) {
                const auto& a = normVertices[face.indices[0] % normVertices.size()];
                const auto& b = normVertices[face.indices[1] % normVertices.size()];
                const auto& c = normVertices[face.indices[2] % normVertices.size()];
                n = normalizeVec(crossVec(b - a, c - a));
                Sersif3DVec3 fc{};
                for (size_t idx: face.indices) {
                    fc = fc + normVertices[idx % normVertices.size()];
                }
                fc = fc * (1.0 / static_cast<double>(face.indices.size()));
                if (dotVec(n, fc) < 0.0) {
                    n = n * -1.0;
                }
            }
            faceLocalNormals.push_back(n);
        }

        edgeAdjacentFaces.resize(spec.edges.size());
        for (size_t ei = 0; ei < spec.edges.size(); ++ei) {
            size_t ea = spec.edges[ei].a;
            size_t eb = spec.edges[ei].b;
            for (size_t fi = 0; fi < spec.faces.size(); ++fi) {
                const auto& ind = spec.faces[fi].indices;
                bool hasA = false;
                bool hasB = false;
                for (size_t k: ind) {
                    if (k == ea) {
                        hasA = true;
                    }
                    if (k == eb) {
                        hasB = true;
                    }
                }
                if (hasA && hasB) {
                    edgeAdjacentFaces[ei].push_back(fi);
                }
            }
        }
    }

    struct ProjectedState {
        std::vector<Sersif3DVec3> camVerts;
        std::vector<double> sx;
        std::vector<double> sy;
        std::vector<bool> faceFront;
        std::vector<double> faceDepth;
        std::vector<double> faceLight;
        std::vector<bool> edgeFront;
    };

    ProjectedState project() const {
        ProjectedState st;
        const size_t vn = normVertices.size();
        st.camVerts.resize(vn);
        st.sx.resize(vn);
        st.sy.resize(vn);

        const double cx = cubeCenterX();
        const double cy = cubeCenterY();
        const double baseScale = baseScalePx();

        for (size_t i = 0; i < vn; ++i) {
            Sersif3DVec3 p = mulMatVec(rot, normVertices[i]);
            st.camVerts[i] = p;
            double persp = kCamDist / std::max(0.55, kCamDist - p.z);
            st.sx[i] = cx + p.x * baseScale * persp;
            st.sy[i] = cy - p.y * baseScale * persp;
        }

        const Sersif3DVec3 camPos{0.0, 0.0, kCamDist};
        const Sersif3DVec3 lightDir = normalizeVec({-0.45, 0.65, 0.85});
        const size_t fn = spec.faces.size();
        st.faceFront.resize(fn, true);
        st.faceDepth.resize(fn, 0.0);
        st.faceLight.resize(fn, 0.5);

        for (size_t fi = 0; fi < fn; ++fi) {
            const auto& ind = spec.faces[fi].indices;
            if (ind.empty()) {
                continue;
            }
            Sersif3DVec3 fc{};
            for (size_t idx: ind) {
                fc = fc + st.camVerts[idx % vn];
            }
            fc = fc * (1.0 / static_cast<double>(ind.size()));
            Sersif3DVec3 rn = normalizeVec(mulMatVec(rot, faceLocalNormals[fi]));
            Sersif3DVec3 toCam = camPos - fc;
            st.faceFront[fi] = (dotVec(rn, toCam) > 0.0);
            st.faceDepth[fi] = fc.z;
            st.faceLight[fi] = std::clamp(dotVec(rn, lightDir), 0.15, 1.0);
        }

        const size_t en = spec.edges.size();
        st.edgeFront.resize(en, true);
        for (size_t ei = 0; ei < en; ++ei) {
            const auto& adj = edgeAdjacentFaces[ei];
            if (adj.empty()) {
                st.edgeFront[ei] = true;
            } else {
                bool anyFront = false;
                for (size_t fi: adj) {
                    if (fi < st.faceFront.size() && st.faceFront[fi]) {
                        anyFront = true;
                        break;
                    }
                }
                st.edgeFront[ei] = anyFront;
            }
        }
        return st;
    }

    std::vector<PillButtonRect> computePillLayout() const {
        const double totalW = 322.0;
        const double pillH = 28.0;
        const double pillX = (widgetWidth() - totalW) * 0.5;
        const double pillY = widgetHeight() - pillH - 6.0;

        struct ItemSpec {
            PillAction act;
            double w;
        };
        const std::array<ItemSpec, 10> items = {{
                {PillAction::Move, 26.0},
                {PillAction::Duplicate, 24.0},
                {PillAction::ZoomOut, 22.0},
                {PillAction::ZoomIn, 22.0},
                {PillAction::ToggleHidden, 24.0},
                {PillAction::ToggleFaces, 24.0},
                {PillAction::ToggleAxes, 28.0},
                {PillAction::ResetAngle, 24.0},
                {PillAction::StampToBoard, 64.0},
                {PillAction::Close, 24.0},
        }};

        std::vector<PillButtonRect> out;
        out.reserve(items.size());
        double curX = pillX + 7.0;
        for (const auto& it: items) {
            out.push_back({it.act, curX, pillY + 2.0, it.w, pillH - 4.0});
            curX += it.w + 3.0;
        }
        return out;
    }

    PillAction hitTestPill(double x, double y) const {
        if (!isHovered && dragMode == DragMode::None) {
            return PillAction::None;
        }
        for (const auto& r: computePillLayout()) {
            if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
                return r.action;
            }
        }
        return PillAction::None;
    }

    bool isNearCubeBody(double x, double y) const {
        double dx = x - cubeCenterX();
        double dy = y - cubeCenterY();
        double maxR = sizePx * 0.5 + 26.0;
        return (dx * dx + dy * dy) <= (maxR * maxR);
    }
};

Sersif3DOverlayManager::Sersif3DOverlayManager(MainWindow* mainWindow, Control* control):
        mainWindow(mainWindow), control(control) {
    ensureViewportHooks();
}

Sersif3DOverlayManager::~Sersif3DOverlayManager() {
    clearAll();
    disconnectViewportHooks();
}

void Sersif3DOverlayManager::ensureViewportHooks() {
    if (!this->canvasOverlay && this->mainWindow) {
        this->canvasOverlay = this->mainWindow->getSersifCanvasOverlay();
    }
    if (this->canvasOverlay && GTK_IS_OVERLAY(this->canvasOverlay) && this->overlayPosHandlerId == 0) {
        this->overlayPosHandlerId = g_signal_connect(this->canvasOverlay, "get-child-position",
                                                     G_CALLBACK(onOverlayGetChildPosition), this);
        this->overlayAllocHandlerId = g_signal_connect(
                this->canvasOverlay, "size-allocate",
                G_CALLBACK(+[](GtkWidget*, GtkAllocation*, gpointer d) { onViewportChanged(d); }), this);
    }

    XournalView* xv = this->mainWindow ? this->mainWindow->getXournal() : nullptr;
    if (xv) {
        GtkWidget* cw = xv->getWidget();
        if (cw && cw != this->hookedCanvasWidget) {
            if (this->hookedCanvasWidget && GTK_IS_WIDGET(this->hookedCanvasWidget) &&
                this->canvasAllocHandlerId != 0) {
                g_signal_handler_disconnect(this->hookedCanvasWidget, this->canvasAllocHandlerId);
            }
            this->hookedCanvasWidget = cw;
            this->canvasAllocHandlerId = g_signal_connect(
                    cw, "size-allocate",
                    G_CALLBACK(+[](GtkWidget*, GtkAllocation*, gpointer d) { onViewportChanged(d); }), this);
        }

        if (ScrollHandling* sh = xv->getScrollHandling()) {
            GtkAdjustment* ha = sh->getHorizontal();
            if (ha && ha != this->hookedHAdj) {
                if (this->hookedHAdj && G_IS_OBJECT(this->hookedHAdj) && this->hAdjHandlerId != 0) {
                    g_signal_handler_disconnect(this->hookedHAdj, this->hAdjHandlerId);
                }
                this->hookedHAdj = ha;
                this->hAdjHandlerId = g_signal_connect(
                        ha, "value-changed",
                        G_CALLBACK(+[](GtkAdjustment*, gpointer d) { onViewportChanged(d); }), this);
            }
            GtkAdjustment* va = sh->getVertical();
            if (va && va != this->hookedVAdj) {
                if (this->hookedVAdj && G_IS_OBJECT(this->hookedVAdj) && this->vAdjHandlerId != 0) {
                    g_signal_handler_disconnect(this->hookedVAdj, this->vAdjHandlerId);
                }
                this->hookedVAdj = va;
                this->vAdjHandlerId = g_signal_connect(
                        va, "value-changed",
                        G_CALLBACK(+[](GtkAdjustment*, gpointer d) { onViewportChanged(d); }), this);
            }
        }
    }

    if (!this->zoomListenerAttached && this->control) {
        if (ZoomControl* zc = this->control->getZoomControl()) {
            zc->addZoomListener(this);
            this->zoomListenerAttached = true;
        }
    }
}

void Sersif3DOverlayManager::disconnectViewportHooks() {
    if (this->zoomListenerAttached && this->control) {
        if (ZoomControl* zc = this->control->getZoomControl()) {
            zc->removeZoomListener(this);
        }
        this->zoomListenerAttached = false;
    }
    if (this->hookedHAdj && G_IS_OBJECT(this->hookedHAdj) && this->hAdjHandlerId != 0) {
        g_signal_handler_disconnect(this->hookedHAdj, this->hAdjHandlerId);
        this->hAdjHandlerId = 0;
        this->hookedHAdj = nullptr;
    }
    if (this->hookedVAdj && G_IS_OBJECT(this->hookedVAdj) && this->vAdjHandlerId != 0) {
        g_signal_handler_disconnect(this->hookedVAdj, this->vAdjHandlerId);
        this->vAdjHandlerId = 0;
        this->hookedVAdj = nullptr;
    }
    if (this->hookedCanvasWidget && GTK_IS_WIDGET(this->hookedCanvasWidget) && this->canvasAllocHandlerId != 0) {
        g_signal_handler_disconnect(this->hookedCanvasWidget, this->canvasAllocHandlerId);
        this->canvasAllocHandlerId = 0;
        this->hookedCanvasWidget = nullptr;
    }
    if (this->canvasOverlay && GTK_IS_WIDGET(this->canvasOverlay)) {
        if (this->overlayPosHandlerId != 0) {
            g_signal_handler_disconnect(this->canvasOverlay, this->overlayPosHandlerId);
            this->overlayPosHandlerId = 0;
        }
        if (this->overlayAllocHandlerId != 0) {
            g_signal_handler_disconnect(this->canvasOverlay, this->overlayAllocHandlerId);
            this->overlayAllocHandlerId = 0;
        }
    }
}

void Sersif3DOverlayManager::onViewportChanged(gpointer userData) {
    auto* self = static_cast<Sersif3DOverlayManager*>(userData);
    if (!self || self->viewportCallbacksActive || self->instances.empty()) {
        return;
    }
    self->viewportCallbacksActive = true;
    self->syncAllPositions();
    self->viewportCallbacksActive = false;
}

void Sersif3DOverlayManager::zoomChanged() { syncAllPositions(); }

uint64_t Sersif3DOverlayManager::showMesh(const Sersif3DMeshSpec& spec) {
    ensureViewportHooks();
    if (!this->canvasOverlay || !GTK_IS_OVERLAY(this->canvasOverlay) || spec.vertices.empty()) {
        return 0;
    }

    if (spec.replaceExisting && !spec.id.empty()) {
        removeById(spec.id);
    }

    auto inst = std::make_unique<ObjectInstance>();
    inst->uid = this->nextUid++;
    inst->owner = this;
    inst->spec = spec;
    inst->showHiddenDashed = spec.showHiddenDashed;
    inst->showFaces = spec.showFaces;
    inst->showAxes = spec.showAxes;
    inst->rot = makeEuler(spec.initialYaw, spec.initialPitch, spec.initialRoll);
    orthonormalize(inst->rot);
    inst->prepareGeometry();

    initDefaultDocAnchor(*inst, std::clamp(spec.sizePx, 80.0, 640.0), this->instances.size());
    return createWidgetForInstance(std::move(inst));
}

uint64_t Sersif3DOverlayManager::duplicateByUid(uint64_t uid) {
    ensureViewportHooks();
    const ObjectInstance* src = nullptr;
    for (const auto& inst: this->instances) {
        if (inst && inst->uid == uid) {
            src = inst.get();
            break;
        }
    }
    if (!src || !this->canvasOverlay || !GTK_IS_OVERLAY(this->canvasOverlay)) {
        return 0;
    }

    auto copy = std::make_unique<ObjectInstance>();
    copy->uid = this->nextUid++;
    copy->owner = this;
    copy->spec = src->spec;
    copy->normVertices = src->normVertices;
    copy->faceLocalNormals = src->faceLocalNormals;
    copy->edgeAdjacentFaces = src->edgeAdjacentFaces;
    copy->pageNr = src->pageNr;
    copy->docCenterX = src->docCenterX + 36.0;
    copy->docCenterY = src->docCenterY + 36.0;
    copy->docSize = src->docSize;
    copy->rot = src->rot;
    copy->showHiddenDashed = src->showHiddenDashed;
    copy->showFaces = src->showFaces;
    copy->showAxes = src->showAxes;

    if (Document* doc = this->control ? this->control->getDocument() : nullptr) {
        if (copy->pageNr < doc->getPageCount()) {
            if (PageRef page = doc->getPage(copy->pageNr)) {
                double half = copy->docSize * 0.5;
                if (copy->docCenterX + half > page->getWidth()) {
                    copy->docCenterX = std::max(half, src->docCenterX - 36.0);
                }
                if (copy->docCenterY + half > page->getHeight()) {
                    copy->docCenterY = std::max(half, src->docCenterY - 36.0);
                }
            }
        }
    }

    return createWidgetForInstance(std::move(copy));
}

uint64_t Sersif3DOverlayManager::createWidgetForInstance(std::unique_ptr<ObjectInstance> inst) {
    uint64_t uid = inst->uid;
    GtkWidget* box = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(box), FALSE);
    gtk_event_box_set_above_child(GTK_EVENT_BOX(box), TRUE);
    gtk_widget_set_app_paintable(box, TRUE);
    gtk_widget_set_halign(box, GTK_ALIGN_START);
    gtk_widget_set_valign(box, GTK_ALIGN_START);
    gtk_widget_set_can_focus(box, FALSE);
    gtk_widget_set_support_multidevice(box, TRUE);
    gtk_widget_add_events(box, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                       GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_ENTER_NOTIFY_MASK |
                                       GDK_LEAVE_NOTIFY_MASK);

    g_signal_connect(box, "draw", G_CALLBACK(onDraw), inst.get());
    g_signal_connect(box, "button-press-event", G_CALLBACK(onButtonPress), inst.get());
    g_signal_connect(box, "motion-notify-event", G_CALLBACK(onMotionNotify), inst.get());
    g_signal_connect(box, "button-release-event", G_CALLBACK(onButtonRelease), inst.get());
    g_signal_connect(box, "scroll-event", G_CALLBACK(onScroll), inst.get());
    g_signal_connect(box, "enter-notify-event", G_CALLBACK(onEnterNotify), inst.get());
    g_signal_connect(box, "leave-notify-event", G_CALLBACK(onLeaveNotify), inst.get());

    inst->widget = box;
    gtk_overlay_add_overlay(GTK_OVERLAY(this->canvasOverlay), box);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(this->canvasOverlay), box, FALSE);

    ObjectInstance* rawPtr = inst.get();
    this->instances.push_back(std::move(inst));
    syncInstancePosition(*rawPtr);
    return uid;
}

bool Sersif3DOverlayManager::removeByUid(uint64_t uid) {
    for (auto it = this->instances.begin(); it != this->instances.end(); ++it) {
        if (*it && (*it)->uid == uid) {
            detachWidget(**it);
            this->instances.erase(it);
            return true;
        }
    }
    return false;
}

bool Sersif3DOverlayManager::removeById(const std::string& id) {
    bool removed = false;
    for (auto it = this->instances.begin(); it != this->instances.end();) {
        if (*it && (*it)->spec.id == id) {
            detachWidget(**it);
            it = this->instances.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    return removed;
}

void Sersif3DOverlayManager::clearAll() {
    for (auto& inst: this->instances) {
        if (inst) {
            detachWidget(*inst);
        }
    }
    this->instances.clear();
}

size_t Sersif3DOverlayManager::count() const { return this->instances.size(); }

void Sersif3DOverlayManager::syncAllPositions() {
    ensureViewportHooks();
    for (auto& inst: this->instances) {
        if (inst) {
            syncInstancePosition(*inst);
        }
    }
}

void Sersif3DOverlayManager::initDefaultDocAnchor(ObjectInstance& inst, double desiredScreenSizePx, size_t stackIndex) {
    XournalView* xv = this->mainWindow ? this->mainWindow->getXournal() : nullptr;
    if (!xv || !this->canvasOverlay) {
        inst.pageNr = this->control ? this->control->getCurrentPageNo() : 0;
        inst.docCenterX = 280.0;
        inst.docCenterY = 260.0;
        inst.docSize = desiredScreenSizePx;
        return;
    }

    int ovW = std::max(400, gtk_widget_get_allocated_width(this->canvasOverlay));
    int ovH = std::max(300, gtk_widget_get_allocated_height(this->canvasOverlay));
    gint cxWidget = 0;
    gint cyWidget = 0;
    if (!gtk_widget_translate_coordinates(this->canvasOverlay, xv->getWidget(), ovW / 2, static_cast<gint>(ovH * 0.46),
                                          &cxWidget, &cyWidget)) {
        cxWidget = ovW / 2;
        cyWidget = ovH / 2;
    }

    double scrollX = 0.0;
    double scrollY = 0.0;
    getScrollOffsets(xv, scrollX, scrollY);
    const double zoom = std::max(0.05, xv->getZoom());
    const double canvasCenterX = static_cast<double>(cxWidget) + scrollX;
    const double canvasCenterY = static_cast<double>(cyWidget) + scrollY;

    double pagePxX = 0.0;
    double pagePxY = 0.0;
    inst.pageNr = findNearestPageForCanvasPoint(xv, canvasCenterX, canvasCenterY, pagePxX, pagePxY);
    double offsetDoc = static_cast<double>((stackIndex % 5) * 28);
    inst.docCenterX = (canvasCenterX - pagePxX) / zoom + offsetDoc;
    inst.docCenterY = (canvasCenterY - pagePxY) / zoom + offsetDoc;
    inst.docSize = std::clamp(desiredScreenSizePx / zoom, kMinDocSize, kMaxDocSize);
}

void Sersif3DOverlayManager::updateDocAnchorFromOverlay(ObjectInstance& inst) {
    XournalView* xv = this->mainWindow ? this->mainWindow->getXournal() : nullptr;
    if (!xv || !this->canvasOverlay) {
        return;
    }

    gint vx = 0;
    gint vy = 0;
    double ovCenterX = inst.overlayX + inst.cubeCenterX();
    double ovCenterY = inst.overlayY + inst.cubeCenterY();
    if (!gtk_widget_translate_coordinates(this->canvasOverlay, xv->getWidget(), static_cast<gint>(std::round(ovCenterX)),
                                          static_cast<gint>(std::round(ovCenterY)), &vx, &vy)) {
        return;
    }

    double scrollX = 0.0;
    double scrollY = 0.0;
    getScrollOffsets(xv, scrollX, scrollY);
    const double zoom = std::max(0.05, xv->getZoom());
    const double canvasCenterX = static_cast<double>(vx) + scrollX;
    const double canvasCenterY = static_cast<double>(vy) + scrollY;

    double pagePxX = 0.0;
    double pagePxY = 0.0;
    inst.pageNr = findNearestPageForCanvasPoint(xv, canvasCenterX, canvasCenterY, pagePxX, pagePxY);
    inst.docCenterX = (canvasCenterX - pagePxX) / zoom;
    inst.docCenterY = (canvasCenterY - pagePxY) / zoom;
}

void Sersif3DOverlayManager::syncInstancePosition(ObjectInstance& inst) {
    if (!inst.widget || !GTK_IS_WIDGET(inst.widget) || !this->canvasOverlay) {
        return;
    }

    XournalView* xv = this->mainWindow ? this->mainWindow->getXournal() : nullptr;
    if (!xv || !xv->getWidget()) {
        return;
    }

    const auto& pages = xv->getViewPages();
    if (inst.pageNr >= pages.size() || !pages[inst.pageNr] || !pages[inst.pageNr]->getPage()) {
        if (inst.visibleInViewport) {
            inst.visibleInViewport = false;
            gtk_widget_hide(inst.widget);
        }
        return;
    }

    const auto& pvPtr = pages[inst.pageNr];
    auto pos = pvPtr->getPixelPosition();
    double scrollX = 0.0;
    double scrollY = 0.0;
    getScrollOffsets(xv, scrollX, scrollY);
    const double zoom = std::max(0.05, xv->getZoom());

    inst.sizePx = std::clamp(inst.docSize * zoom, kMinScreenSizePx, kMaxScreenSizePx);
    const int wW = static_cast<int>(std::round(inst.widgetWidth()));
    const int wH = static_cast<int>(std::round(inst.widgetHeight()));

    const double canvasCenterX = static_cast<double>(pos.x) + inst.docCenterX * zoom - scrollX;
    const double canvasCenterY = static_cast<double>(pos.y) + inst.docCenterY * zoom - scrollY;

    gint ovCenterX = 0;
    gint ovCenterY = 0;
    if (!gtk_widget_translate_coordinates(xv->getWidget(), this->canvasOverlay,
                                          static_cast<gint>(std::round(canvasCenterX)),
                                          static_cast<gint>(std::round(canvasCenterY)), &ovCenterX, &ovCenterY)) {
        return;
    }

    double nextOverlayX = static_cast<double>(ovCenterX) - inst.cubeCenterX();
    double nextOverlayY = static_cast<double>(ovCenterY) - inst.cubeCenterY();

    int ovW = gtk_widget_get_allocated_width(this->canvasOverlay);
    int ovH = gtk_widget_get_allocated_height(this->canvasOverlay);
    bool inView = (nextOverlayX + wW > 0.0 && nextOverlayX < ovW && nextOverlayY + wH > 0.0 && nextOverlayY < ovH);

    bool moved = (std::abs(nextOverlayX - inst.overlayX) > 0.4) || (std::abs(nextOverlayY - inst.overlayY) > 0.4);
    bool resized = (wW != inst.lastAllocW) || (wH != inst.lastAllocH);

    inst.overlayX = nextOverlayX;
    inst.overlayY = nextOverlayY;

    if (!inView) {
        if (inst.visibleInViewport) {
            inst.visibleInViewport = false;
            gtk_widget_hide(inst.widget);
        }
        return;
    }

    if (!inst.visibleInViewport) {
        inst.visibleInViewport = true;
        gtk_widget_show(inst.widget);
        moved = true;
    }
    if (resized) {
        inst.lastAllocW = wW;
        inst.lastAllocH = wH;
        gtk_widget_set_size_request(inst.widget, wW, wH);
    }
    if (moved || resized) {
        gtk_widget_queue_allocate(this->canvasOverlay);
        gtk_widget_queue_draw(inst.widget);
    }
}

void Sersif3DOverlayManager::detachWidget(ObjectInstance& inst) {
    if (inst.widget && GTK_IS_WIDGET(inst.widget)) {
        g_signal_handlers_disconnect_by_data(inst.widget, &inst);
        if (GtkWidget* parent = gtk_widget_get_parent(inst.widget); parent && GTK_IS_CONTAINER(parent)) {
            gtk_container_remove(GTK_CONTAINER(parent), inst.widget);
        }
    }
    inst.widget = nullptr;
}

void Sersif3DOverlayManager::stampToBoard(ObjectInstance& inst) {
    if (!this->mainWindow || !this->control || !this->canvasOverlay) {
        return;
    }
    XournalView* xv = this->mainWindow->getXournal();
    if (!xv) {
        return;
    }
    const auto& pages = xv->getViewPages();
    if (inst.pageNr >= pages.size() || !pages[inst.pageNr]) {
        return;
    }

    Document* doc = this->control->getDocument();
    if (!doc || inst.pageNr >= doc->getPageCount()) {
        return;
    }
    PageRef page = doc->getPage(inst.pageNr);
    if (!page) {
        return;
    }
    Layer* layer = page->getSelectedLayer();
    if (!layer) {
        return;
    }

    const double zoom = std::max(0.05, xv->getZoom());
    auto st = inst.project();
    std::vector<const Element*> created;

    auto toDoc = [&](double localX, double localY) -> Point {
        double dxPx = localX - inst.cubeCenterX();
        double dyPx = localY - inst.cubeCenterY();
        return Point(inst.docCenterX + dxPx / zoom, inst.docCenterY + dyPx / zoom);
    };

    for (size_t ei = 0; ei < inst.spec.edges.size(); ++ei) {
        const auto& edge = inst.spec.edges[ei];
        bool front = st.edgeFront[ei];
        if (!front && !inst.showHiddenDashed) {
            continue;
        }
        size_t ia = edge.a % st.sx.size();
        size_t ib = edge.b % st.sx.size();

        auto stroke = std::make_unique<Stroke>();
        stroke->addPoint(toDoc(st.sx[ia], st.sy[ia]));
        stroke->addPoint(toDoc(st.sx[ib], st.sy[ib]));
        stroke->setToolType(StrokeTool::PEN);
        stroke->setColor(Color(edge.color != 0 ? edge.color : inst.spec.edgeColor));
        double w = (edge.width > 0.0 ? edge.width : inst.spec.edgeWidth) / zoom;
        stroke->setWidth(std::clamp(front ? w : w * 0.85, 0.9, 6.0));
        stroke->setLineStyle(StrokeStyle::parseStyle((!front || edge.dashed) ? "dash" : "plain"));

        created.push_back(stroke.get());
        std::lock_guard lock(*doc);
        layer->addElement(std::move(stroke));
    }

    if (!created.empty()) {
        if (UndoRedoHandler* undo = this->control->getUndoRedoHandler()) {
            undo->addUndoAction(std::make_unique<InsertsUndoAction>(page, layer, created));
        }
        page->firePageChanged();
        inst.stampedFeedbackUntilUs = g_get_monotonic_time() + 1000000;
        if (inst.widget) {
            gtk_widget_queue_draw(inst.widget);
        }
    }
}

gboolean Sersif3DOverlayManager::onOverlayGetChildPosition(GtkOverlay*, GtkWidget* child, GdkRectangle* alloc,
                                                           gpointer userData) {
    auto* self = static_cast<Sersif3DOverlayManager*>(userData);
    if (!self || !child || !alloc) {
        return FALSE;
    }
    for (const auto& inst: self->instances) {
        if (inst && inst->widget == child) {
            alloc->x = static_cast<int>(std::round(inst->overlayX));
            alloc->y = static_cast<int>(std::round(inst->overlayY));
            alloc->width = static_cast<int>(std::round(inst->widgetWidth()));
            alloc->height = static_cast<int>(std::round(inst->widgetHeight()));
            return TRUE;
        }
    }
    return FALSE;
}

gboolean Sersif3DOverlayManager::onDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst || !widget || !cr) {
        return FALSE;
    }

    // Clip strictly to the whiteboard canvasOverlay bounds so partially scrolled 3D objects never bleed into toolbars
    cairo_save(cr);
    if (inst->owner && inst->owner->canvasOverlay && GTK_IS_WIDGET(inst->owner->canvasOverlay)) {
        gint ox = 0;
        gint oy = 0;
        if (gtk_widget_translate_coordinates(widget, inst->owner->canvasOverlay, 0, 0, &ox, &oy)) {
            int ovW = gtk_widget_get_allocated_width(inst->owner->canvasOverlay);
            int ovH = gtk_widget_get_allocated_height(inst->owner->canvasOverlay);
            cairo_rectangle(cr, static_cast<double>(-ox), static_cast<double>(-oy), static_cast<double>(ovW),
                            static_cast<double>(ovH));
            cairo_clip(cr);
        }
    }

    auto st = inst->project();
    const size_t vn = st.sx.size();
    if (vn == 0) {
        cairo_restore(cr);
        return FALSE;
    }

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    // 1. Optional subtle translucent glass faces (OFF by default -> zero fill/background!)
    if (inst->showFaces && !inst->spec.faces.empty()) {
        std::vector<size_t> order(inst->spec.faces.size());
        for (size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        std::sort(order.begin(), order.end(),
                  [&](size_t a, size_t b) { return st.faceDepth[a] < st.faceDepth[b]; });

        for (size_t fi: order) {
            const auto& face = inst->spec.faces[fi];
            if (face.indices.size() < 3) {
                continue;
            }
            double fr = 0.0, fg = 0.0, fb = 0.0;
            rgbFromHex(face.color != 0 ? face.color : inst->spec.faceColor, fr, fg, fb);
            double shade = 0.55 + 0.45 * st.faceLight[fi];
            double alpha = (st.faceFront[fi] ? 0.16 : 0.06) * shade;

            cairo_new_path(cr);
            for (size_t k = 0; k < face.indices.size(); ++k) {
                size_t vi = face.indices[k] % vn;
                if (k == 0) {
                    cairo_move_to(cr, st.sx[vi], st.sy[vi]);
                } else {
                    cairo_line_to(cr, st.sx[vi], st.sy[vi]);
                }
            }
            cairo_close_path(cr);
            cairo_set_source_rgba(cr, fr * shade, fg * shade, fb * shade, alpha);
            cairo_fill(cr);
        }
    }

    // 2. Hidden back edges (dashed, subtle opacity)
    if (inst->showHiddenDashed) {
        const double dashes[2] = {6.0, 5.0};
        cairo_set_dash(cr, dashes, 2, 0.0);
        for (size_t ei = 0; ei < inst->spec.edges.size(); ++ei) {
            if (st.edgeFront[ei]) {
                continue;
            }
            const auto& edge = inst->spec.edges[ei];
            double er = 0.0, eg = 0.0, eb = 0.0;
            rgbFromHex(edge.color != 0 ? edge.color : inst->spec.edgeColor, er, eg, eb);
            cairo_set_source_rgba(cr, er, eg, eb, 0.46);
            cairo_set_line_width(cr, std::max(1.2, (edge.width > 0.0 ? edge.width : inst->spec.edgeWidth) * 0.8));
            size_t ia = edge.a % vn;
            size_t ib = edge.b % vn;
            cairo_move_to(cr, st.sx[ia], st.sy[ia]);
            cairo_line_to(cr, st.sx[ib], st.sy[ib]);
            cairo_stroke(cr);
        }
        cairo_set_dash(cr, nullptr, 0, 0.0);
    }

    // 3. Optional 3D coordinate axes indicator
    if (inst->showAxes) {
        struct AxisInfo {
            Sersif3DVec3 dir;
            double r, g, b;
            const char* lbl;
        };
        const std::array<AxisInfo, 3> axes = {{
                {{1.28, 0.0, 0.0}, 0.96, 0.36, 0.36, "X"},
                {{0.0, 1.28, 0.0}, 0.25, 0.88, 0.52, "Y"},
                {{0.0, 0.0, 1.28}, 0.22, 0.74, 0.97, "Z"},
        }};
        const double cx = inst->cubeCenterX();
        const double cy = inst->cubeCenterY();
        const double baseScale = inst->baseScalePx();
        cairo_set_line_width(cr, 1.8);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 11.0);

        for (const auto& ax: axes) {
            Sersif3DVec3 p = mulMatVec(inst->rot, ax.dir);
            double persp = kCamDist / std::max(0.55, kCamDist - p.z);
            double ex = cx + p.x * baseScale * persp;
            double ey = cy - p.y * baseScale * persp;
            cairo_set_source_rgba(cr, ax.r, ax.g, ax.b, 0.9);
            cairo_move_to(cr, cx, cy);
            cairo_line_to(cr, ex, ey);
            cairo_stroke(cr);
            cairo_arc(cr, ex, ey, 2.5, 0.0, 2.0 * kPi);
            cairo_fill(cr);
            cairo_move_to(cr, ex + 5.0, ey + 4.0);
            cairo_show_text(cr, ax.lbl);
        }
    }

    // 4. Front visible edges
    cairo_set_dash(cr, nullptr, 0, 0.0);
    for (size_t ei = 0; ei < inst->spec.edges.size(); ++ei) {
        if (!st.edgeFront[ei]) {
            continue;
        }
        const auto& edge = inst->spec.edges[ei];
        double er = 0.0, eg = 0.0, eb = 0.0;
        rgbFromHex(edge.color != 0 ? edge.color : inst->spec.edgeColor, er, eg, eb);
        if (edge.dashed) {
            const double dashes[2] = {6.0, 5.0};
            cairo_set_dash(cr, dashes, 2, 0.0);
        } else {
            cairo_set_dash(cr, nullptr, 0, 0.0);
        }
        cairo_set_source_rgba(cr, er, eg, eb, 0.96);
        cairo_set_line_width(cr, edge.width > 0.0 ? edge.width : inst->spec.edgeWidth);
        size_t ia = edge.a % vn;
        size_t ib = edge.b % vn;
        cairo_move_to(cr, st.sx[ia], st.sy[ia]);
        cairo_line_to(cr, st.sx[ib], st.sy[ib]);
        cairo_stroke(cr);
    }
    cairo_set_dash(cr, nullptr, 0, 0.0);

    // 5. Crisp vertex nodes
    for (size_t i = 0; i < vn; ++i) {
        bool usedFront = false;
        for (size_t ei = 0; ei < inst->spec.edges.size(); ++ei) {
            if (st.edgeFront[ei] && (inst->spec.edges[ei].a == i || inst->spec.edges[ei].b == i)) {
                usedFront = true;
                break;
            }
        }
        double er = 0.0, eg = 0.0, eb = 0.0;
        rgbFromHex(inst->spec.edgeColor, er, eg, eb);
        cairo_set_source_rgba(cr, er, eg, eb, usedFront ? 0.98 : 0.42);
        cairo_arc(cr, st.sx[i], st.sy[i], usedFront ? 3.1 : 2.0, 0.0, 2.0 * kPi);
        cairo_fill(cr);
    }

    // 6. Hover-only floating mini control pill
    if (inst->isHovered || inst->dragMode != DragMode::None) {
        const auto buttons = inst->computePillLayout();
        const double totalW = 322.0;
        const double pillH = 28.0;
        const double pillX = (inst->widgetWidth() - totalW) * 0.5;
        const double pillY = inst->widgetHeight() - pillH - 6.0;

        drawRoundedRect(cr, pillX, pillY, totalW, pillH, 14.0);
        cairo_set_source_rgba(cr, 0.06, 0.09, 0.16, 0.88);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.35, 0.52, 0.72, 0.45);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);

        const bool justStamped = (g_get_monotonic_time() < inst->stampedFeedbackUntilUs);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);

        for (const auto& b: buttons) {
            bool activeHover = (inst->hoveredBtn == b.action);
            bool toggledOn = (b.action == PillAction::ToggleHidden && inst->showHiddenDashed) ||
                             (b.action == PillAction::ToggleFaces && inst->showFaces) ||
                             (b.action == PillAction::ToggleAxes && inst->showAxes);

            if (b.action == PillAction::StampToBoard) {
                drawRoundedRect(cr, b.x, b.y, b.w, b.h, 10.0);
                if (justStamped) {
                    cairo_set_source_rgba(cr, 0.13, 0.77, 0.37, 0.92);
                } else if (activeHover) {
                    cairo_set_source_rgba(cr, 0.05, 0.65, 0.91, 0.95);
                } else {
                    cairo_set_source_rgba(cr, 0.05, 0.55, 0.80, 0.85);
                }
                cairo_fill(cr);

                cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.98);
                cairo_set_font_size(cr, 11.0);
                cairo_move_to(cr, b.x + 8.0, b.y + 16.0);
                cairo_show_text(cr, justStamped ? "✓ Fixé" : "✓ Fixer");
                continue;
            }

            if (activeHover || toggledOn) {
                drawRoundedRect(cr, b.x, b.y, b.w, b.h, 7.0);
                if (b.action == PillAction::Close && activeHover) {
                    cairo_set_source_rgba(cr, 0.93, 0.27, 0.27, 0.88);
                } else if (toggledOn) {
                    cairo_set_source_rgba(cr, 0.22, 0.74, 0.97, activeHover ? 0.34 : 0.22);
                } else {
                    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
                }
                cairo_fill(cr);
            }

            double mx = b.x + b.w * 0.5;
            double my = b.y + b.h * 0.5;
            if (b.action == PillAction::Close && activeHover) {
                cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.98);
            } else if (toggledOn) {
                cairo_set_source_rgba(cr, 0.45, 0.88, 1.0, 0.98);
            } else {
                cairo_set_source_rgba(cr, 0.86, 0.91, 0.97, 0.92);
            }
            cairo_set_line_width(cr, 1.5);

            switch (b.action) {
                case PillAction::Move: {
                    cairo_move_to(cr, mx - 6.0, my);
                    cairo_line_to(cr, mx + 6.0, my);
                    cairo_move_to(cr, mx, my - 6.0);
                    cairo_line_to(cr, mx, my + 6.0);
                    cairo_move_to(cr, mx - 4.0, my - 2.0);
                    cairo_line_to(cr, mx - 6.0, my);
                    cairo_line_to(cr, mx - 4.0, my + 2.0);
                    cairo_move_to(cr, mx + 4.0, my - 2.0);
                    cairo_line_to(cr, mx + 6.0, my);
                    cairo_line_to(cr, mx + 4.0, my + 2.0);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::Duplicate: {
                    // Two crisp overlapping squares
                    cairo_rectangle(cr, mx - 5.5, my - 2.5, 7.5, 7.5);
                    cairo_stroke(cr);
                    cairo_move_to(cr, mx - 2.5, my - 2.5);
                    cairo_line_to(cr, mx - 2.5, my - 5.5);
                    cairo_line_to(cr, mx + 5.0, my - 5.5);
                    cairo_line_to(cr, mx + 5.0, my + 2.0);
                    cairo_line_to(cr, mx + 2.0, my + 2.0);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::ZoomOut: {
                    cairo_move_to(cr, mx - 4.5, my);
                    cairo_line_to(cr, mx + 4.5, my);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::ZoomIn: {
                    cairo_move_to(cr, mx - 4.5, my);
                    cairo_line_to(cr, mx + 4.5, my);
                    cairo_move_to(cr, mx, my - 4.5);
                    cairo_line_to(cr, mx, my + 4.5);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::ToggleHidden: {
                    const double d[2] = {2.5, 2.0};
                    cairo_set_dash(cr, d, 2, 0.0);
                    cairo_rectangle(cr, mx - 5.5, my - 5.5, 11.0, 11.0);
                    cairo_stroke(cr);
                    cairo_set_dash(cr, nullptr, 0, 0.0);
                    break;
                }
                case PillAction::ToggleFaces: {
                    cairo_move_to(cr, mx, my - 6.0);
                    cairo_line_to(cr, mx + 6.0, my);
                    cairo_line_to(cr, mx, my + 6.0);
                    cairo_line_to(cr, mx - 6.0, my);
                    cairo_close_path(cr);
                    cairo_fill_preserve(cr);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::ToggleAxes: {
                    cairo_set_font_size(cr, 9.5);
                    cairo_move_to(cr, b.x + 4.0, my + 3.5);
                    cairo_show_text(cr, "XYZ");
                    break;
                }
                case PillAction::ResetAngle: {
                    cairo_arc(cr, mx, my, 5.2, 0.4, 1.8 * kPi);
                    cairo_stroke(cr);
                    cairo_move_to(cr, mx + 3.0, my - 5.5);
                    cairo_line_to(cr, mx + 5.8, my - 2.0);
                    cairo_line_to(cr, mx + 2.0, my - 1.5);
                    cairo_stroke(cr);
                    break;
                }
                case PillAction::Close: {
                    cairo_move_to(cr, mx - 4.0, my - 4.0);
                    cairo_line_to(cr, mx + 4.0, my + 4.0);
                    cairo_move_to(cr, mx + 4.0, my - 4.0);
                    cairo_line_to(cr, mx - 4.0, my + 4.0);
                    cairo_stroke(cr);
                    break;
                }
                default:
                    break;
            }
        }
    }

    cairo_restore(cr);
    return TRUE;
}

gboolean Sersif3DOverlayManager::onButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst || !ev) {
        return FALSE;
    }

    PillAction hit = inst->hitTestPill(ev->x, ev->y);
    if (hit != PillAction::None && ev->button == 1) {
        if (hit == PillAction::Move) {
            inst->dragMode = DragMode::Move;
            inst->dragStartRootX = ev->x_root;
            inst->dragStartRootY = ev->y_root;
            inst->dragStartObjX = inst->overlayX;
            inst->dragStartObjY = inst->overlayY;
            setWidgetCursor(widget, "fleur");
            return TRUE;
        }
        if (hit == PillAction::Duplicate) {
            if (inst->owner) {
                inst->owner->duplicateByUid(inst->uid);
            }
            return TRUE;
        }
        if (hit == PillAction::ZoomOut || hit == PillAction::ZoomIn) {
            inst->docSize = std::clamp(inst->docSize * (hit == PillAction::ZoomIn ? 1.14 : 0.88), kMinDocSize,
                                       kMaxDocSize);
            if (inst->owner) {
                inst->owner->syncInstancePosition(*inst);
            }
            return TRUE;
        }
        if (hit == PillAction::ToggleHidden) {
            inst->showHiddenDashed = !inst->showHiddenDashed;
            gtk_widget_queue_draw(widget);
            return TRUE;
        }
        if (hit == PillAction::ToggleFaces) {
            inst->showFaces = !inst->showFaces;
            gtk_widget_queue_draw(widget);
            return TRUE;
        }
        if (hit == PillAction::ToggleAxes) {
            inst->showAxes = !inst->showAxes;
            gtk_widget_queue_draw(widget);
            return TRUE;
        }
        if (hit == PillAction::ResetAngle) {
            inst->rot = makeEuler(inst->spec.initialYaw, inst->spec.initialPitch, inst->spec.initialRoll);
            orthonormalize(inst->rot);
            gtk_widget_queue_draw(widget);
            return TRUE;
        }
        if (hit == PillAction::StampToBoard) {
            if (inst->owner) {
                inst->owner->stampToBoard(*inst);
            }
            return TRUE;
        }
        if (hit == PillAction::Close) {
            if (inst->owner) {
                inst->owner->removeByUid(inst->uid);
            }
            return TRUE;
        }
    }

    // Move when Right-click drag or Alt+Left-click drag anywhere
    const bool wantsMove = (ev->button == 3) || ((ev->state & GDK_MOD1_MASK) != 0);
    if (wantsMove) {
        inst->isHovered = true;
        inst->dragMode = DragMode::Move;
        inst->dragStartRootX = ev->x_root;
        inst->dragStartRootY = ev->y_root;
        inst->dragStartObjX = inst->overlayX;
        inst->dragStartObjY = inst->overlayY;
        setWidgetCursor(widget, "fleur");
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (ev->button == 1 && inst->isNearCubeBody(ev->x, ev->y)) {
        inst->isHovered = true;
        inst->dragMode = DragMode::Rotate;
        inst->lastMotionX = ev->x_root;
        inst->lastMotionY = ev->y_root;
        setWidgetCursor(widget, "grabbing");
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    return FALSE;
}

gboolean Sersif3DOverlayManager::onMotionNotify(GtkWidget* widget, GdkEventMotion* ev, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst || !ev) {
        return FALSE;
    }
    if (!inst->isHovered) {
        inst->isHovered = true;
        gtk_widget_queue_draw(widget);
    }

    if (inst->dragMode == DragMode::Rotate) {
        double dx = ev->x_root - inst->lastMotionX;
        double dy = ev->y_root - inst->lastMotionY;
        inst->lastMotionX = ev->x_root;
        inst->lastMotionY = ev->y_root;

        const double sensitivity = 0.011;
        Mat3 dRot = mulMat(makeRotX(dy * sensitivity), makeRotY(dx * sensitivity));
        inst->rot = mulMat(dRot, inst->rot);
        orthonormalize(inst->rot);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (inst->dragMode == DragMode::Move) {
        double dx = ev->x_root - inst->dragStartRootX;
        double dy = ev->y_root - inst->dragStartRootY;
        inst->overlayX = inst->dragStartObjX + dx;
        inst->overlayY = inst->dragStartObjY + dy;
        if (inst->owner) {
            inst->owner->updateDocAnchorFromOverlay(*inst);
            if (inst->owner->canvasOverlay) {
                gtk_widget_queue_resize(inst->owner->canvasOverlay);
            }
        }
        return TRUE;
    }

    PillAction nextBtn = inst->hitTestPill(ev->x, ev->y);
    if (nextBtn != inst->hoveredBtn) {
        inst->hoveredBtn = nextBtn;
        gtk_widget_queue_draw(widget);
    }

    if (nextBtn == PillAction::Move) {
        setWidgetCursor(widget, "fleur");
    } else if (nextBtn != PillAction::None) {
        setWidgetCursor(widget, "pointer");
    } else if (inst->isNearCubeBody(ev->x, ev->y)) {
        setWidgetCursor(widget, "grab");
    } else {
        setWidgetCursor(widget, nullptr);
    }
    return FALSE;
}

gboolean Sersif3DOverlayManager::onButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst) {
        return FALSE;
    }
    if (inst->dragMode != DragMode::None) {
        if (inst->dragMode == DragMode::Move && inst->owner) {
            inst->owner->updateDocAnchorFromOverlay(*inst);
            inst->owner->syncInstancePosition(*inst);
        }
        inst->dragMode = DragMode::None;
        if (ev && inst->hitTestPill(ev->x, ev->y) != PillAction::None) {
            setWidgetCursor(widget, "pointer");
        } else {
            setWidgetCursor(widget, "grab");
        }
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    return FALSE;
}

gboolean Sersif3DOverlayManager::onScroll(GtkWidget* widget, GdkEventScroll* ev, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst || !ev) {
        return FALSE;
    }

    double delta = 0.0;
    if (ev->direction == GDK_SCROLL_UP) {
        delta = 1.0;
    } else if (ev->direction == GDK_SCROLL_DOWN) {
        delta = -1.0;
    } else if (ev->direction == GDK_SCROLL_SMOOTH) {
        delta = -ev->delta_y;
    }
    if (std::abs(delta) < 1e-4) {
        return FALSE;
    }

    double factor = (delta > 0.0) ? 1.10 : 0.90;
    inst->docSize = std::clamp(inst->docSize * factor, kMinDocSize, kMaxDocSize);
    if (inst->owner) {
        inst->owner->syncInstancePosition(*inst);
    }
    return TRUE;
}

gboolean Sersif3DOverlayManager::onEnterNotify(GtkWidget* widget, GdkEventCrossing*, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst) {
        return FALSE;
    }
    inst->isHovered = true;
    gtk_widget_queue_draw(widget);
    return FALSE;
}

gboolean Sersif3DOverlayManager::onLeaveNotify(GtkWidget* widget, GdkEventCrossing*, gpointer userData) {
    auto* inst = static_cast<ObjectInstance*>(userData);
    if (!inst) {
        return FALSE;
    }
    if (inst->dragMode == DragMode::None) {
        inst->isHovered = false;
        inst->hoveredBtn = PillAction::None;
        setWidgetCursor(widget, nullptr);
        gtk_widget_queue_draw(widget);
    }
    return FALSE;
}

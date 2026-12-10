/*
 * Sersif Board - Bidirectional cropped region transfer animation
 */

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gtk/gtk.h>

#include "util/raii/GObjectSPtr.h"

enum class TransferDirection {
    PdfToBoard,
    BoardToPdf
};

struct TransferRect {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

struct TransferPageLayout {
    size_t pageNr = 0;
    double pixelX = 0.0;
    double pixelY = 0.0;
    double displayW = 0.0;
    double displayH = 0.0;
    double docW = 595.28;
    double docH = 841.89;
};

struct TransferViewport {
    double scrollX = 0.0;
    double scrollY = 0.0;
    double width = 0.0;
    double height = 0.0;
    double zoom = 1.0;            // clamped internally to std::max(0.05, zoom)
    double maxPageCoverage = 0.85; // 0.85 for opposite-canvas send, 0.96 for drop
    double minDocDim = 16.0;      // 16.0 for opposite-canvas send, 12.0 for drop
};

struct TransferPlacementResult {
    size_t pageNr = 0;
    double docX = 0.0;
    double docY = 0.0;
    double targetW = 0.0;
    double targetH = 0.0;
    TransferRect dstWidgetRect;  // in destination canvas widget coordinates (logical px)
};

struct TransferAnimationFrame {
    TransferRect rect;               // interpolated logical rect in mainOverlay
    double pixbufOpacity = 1.0;      // 1.0 during flight, 0.0 during settle (live paste already committed)
    double shadowAlpha = 0.0;        // soft elevation shadow
    double borderAlpha = 0.0;        // crisp sky-blue/accent frame
    double arrivalPulseAlpha = 0.0;  // post-arrival subtle glow ring
    double arrivalPulseExpand = 0.0; // px expansion of arrival ring
    bool commitPasteNow = false;     // true once elapsedMs >= flightDurationMs
    bool finished = false;           // true once elapsedMs >= flightDurationMs + settleDurationMs
};

TransferPlacementResult computeOppositeCanvasPlacement(const TransferViewport& vp,
                                                       const std::vector<TransferPageLayout>& pages,
                                                       size_t fallbackPageNr, double srcOverlayW, double srcOverlayH);

TransferPlacementResult computeDropCanvasPlacement(const TransferViewport& vp,
                                                   const std::vector<TransferPageLayout>& pages, size_t fallbackPageNr,
                                                   double widgetLeft, double widgetTop, double srcOverlayW,
                                                   double srcOverlayH);

TransferRect mapWidgetRectToOverlay(const TransferRect& widgetRect, double widgetOriginInOverlayX,
                                    double widgetOriginInOverlayY);

double easeOutCubic(double t);
double easeInOutCubic(double t);

TransferAnimationFrame evaluateTransferAnimation(const TransferRect& src, const TransferRect& dst, double elapsedMs,
                                                 double flightDurationMs = 260.0, double settleDurationMs = 110.0);

struct TransferFlightSpec {
    srb::util::GObjectSPtr<GdkPixbuf> pixbuf;
    TransferRect srcOverlayRect;
    TransferRect dstOverlayRect;                                   // initial & fallback target rect in mainOverlay
    std::function<std::optional<TransferRect>()> dstRectResolver;  // optional per-tick live re-projection
    TransferDirection direction = TransferDirection::PdfToBoard;
    bool transparentInk = false;
    double accentR = 0.22;
    double accentG = 0.74;
    double accentB = 0.97;
    double flightDurationMs = 260.0;
    double settleDurationMs = 110.0;
    std::function<void()> onLandCommit;  // invoked ONCE when commitPasteNow transitions false->true
};

class RegionTransferAnimator {
public:
    RegionTransferAnimator();
    ~RegionTransferAnimator();

    RegionTransferAnimator(const RegionTransferAnimator&) = delete;
    RegionTransferAnimator& operator=(const RegionTransferAnimator&) = delete;

    bool startFlight(GtkWidget* mainOverlay, TransferFlightSpec spec);
    void cancelAll(bool commitPending);
    void flushDirection(TransferDirection dir, bool commitPending);
    size_t activeFlightCount() const;

private:
    struct FlightState;

    void teardownFlight(const std::shared_ptr<FlightState>& flight, bool commitIfPending, bool removeFromContainer);
    static gboolean onTick(GtkWidget* widget, GdkFrameClock* frameClock, gpointer userData);
    static gboolean onDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static void onAreaDestroy(GtkWidget* widget, gpointer userData);
    static void onOverlayDestroy(GtkWidget* widget, gpointer userData);

    std::shared_ptr<bool> aliveToken = std::make_shared<bool>(true);
    std::vector<std::shared_ptr<FlightState>> flights;
};

#include "RegionTransferAnimation.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "util/Util.h"
#include "util/glib_casts.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

struct NearestPagePick {
    size_t pageNr = 0;
    double pixelX = 0.0;
    double pixelY = 0.0;
    double docW = 595.28;
    double docH = 841.89;
};

NearestPagePick pickNearestPage(const std::vector<TransferPageLayout>& pages, size_t fallbackPageNr, double queryX,
                                double queryY) {
    NearestPagePick pick;
    pick.pageNr = fallbackPageNr;

    double bestDist = std::numeric_limits<double>::max();
    for (const auto& page: pages) {
        const double px = page.pixelX;
        const double py = page.pixelY;
        const double pw = std::max(0.0, page.displayW);
        const double ph = std::max(0.0, page.displayH);

        const double dx = (queryX < px) ? (px - queryX) : ((queryX > px + pw) ? (queryX - (px + pw)) : 0.0);
        const double dy = (queryY < py) ? (py - queryY) : ((queryY > py + ph) ? (queryY - (py + ph)) : 0.0);
        const double d2 = dx * dx + dy * dy;
        if (d2 < bestDist) {
            bestDist = d2;
            pick.pageNr = page.pageNr;
            pick.pixelX = px;
            pick.pixelY = py;
            pick.docW = (page.docW > 0.0) ? page.docW : 595.28;
            pick.docH = (page.docH > 0.0) ? page.docH : 841.89;
            if (d2 == 0.0) {
                break;
            }
        }
    }

    return pick;
}

void drawRoundedRectPath(cairo_t* cr, double x, double y, double w, double h, double radius) {
    const double r = std::clamp(radius, 0.0, std::min(w, h) * 0.5);
    if (r <= 0.5) {
        cairo_rectangle(cr, x, y, w, h);
        return;
    }
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -0.5 * kPi, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, 0.5 * kPi);
    cairo_arc(cr, x + r, y + h - r, r, 0.5 * kPi, kPi);
    cairo_arc(cr, x + r, y + r, r, kPi, 1.5 * kPi);
    cairo_close_path(cr);
}

struct FlightCallbackCtx {
    std::weak_ptr<bool> ownerAlive;
    RegionTransferAnimator* owner = nullptr;
    std::weak_ptr<void> flightWeak;
};

}  // namespace

TransferPlacementResult computeOppositeCanvasPlacement(const TransferViewport& vp,
                                                       const std::vector<TransferPageLayout>& pages,
                                                       size_t fallbackPageNr, double srcOverlayW, double srcOverlayH) {
    const double zoom = std::max(0.05, vp.zoom);
    const double viewCenterX = vp.scrollX + std::max(40.0, vp.width) * 0.5;
    const double viewCenterY = vp.scrollY + std::max(40.0, vp.height) * 0.5;

    const NearestPagePick pick = pickNearestPage(pages, fallbackPageNr, viewCenterX, viewCenterY);

    double targetW = std::max(vp.minDocDim, srcOverlayW / zoom);
    double targetH = std::max(vp.minDocDim, srcOverlayH / zoom);
    const double maxCoverage = std::clamp(vp.maxPageCoverage, 0.05, 1.0);

    if (targetW > pick.docW * maxCoverage && targetW > 0.0) {
        const double ratio = (pick.docW * maxCoverage) / targetW;
        targetW *= ratio;
        targetH *= ratio;
    }
    if (targetH > pick.docH * maxCoverage && targetH > 0.0) {
        const double ratio = (pick.docH * maxCoverage) / targetH;
        targetW *= ratio;
        targetH *= ratio;
    }

    const double desiredLeft = viewCenterX - targetW * zoom * 0.5;
    const double desiredTop = viewCenterY - targetH * zoom * 0.5;
    const double docX = std::clamp((desiredLeft - pick.pixelX) / zoom, 0.0, std::max(0.0, pick.docW - targetW));
    const double docY = std::clamp((desiredTop - pick.pixelY) / zoom, 0.0, std::max(0.0, pick.docH - targetH));

    TransferPlacementResult res;
    res.pageNr = pick.pageNr;
    res.docX = docX;
    res.docY = docY;
    res.targetW = targetW;
    res.targetH = targetH;
    res.dstWidgetRect = {(pick.pixelX + docX * zoom) - vp.scrollX, (pick.pixelY + docY * zoom) - vp.scrollY,
                         targetW * zoom, targetH * zoom};
    return res;
}

TransferPlacementResult computeDropCanvasPlacement(const TransferViewport& vp,
                                                   const std::vector<TransferPageLayout>& pages, size_t fallbackPageNr,
                                                   double widgetLeft, double widgetTop, double srcOverlayW,
                                                   double srcOverlayH) {
    const double zoom = std::max(0.05, vp.zoom);
    const double canvasLeft = widgetLeft + vp.scrollX;
    const double canvasTop = widgetTop + vp.scrollY;
    const double canvasCenterX = canvasLeft + srcOverlayW * 0.5;
    const double canvasCenterY = canvasTop + srcOverlayH * 0.5;

    const NearestPagePick pick = pickNearestPage(pages, fallbackPageNr, canvasCenterX, canvasCenterY);

    double targetW = std::max(vp.minDocDim, srcOverlayW / zoom);
    double targetH = std::max(vp.minDocDim, srcOverlayH / zoom);
    const double maxCoverage = std::clamp(vp.maxPageCoverage, 0.05, 1.0);

    if (targetW > pick.docW * maxCoverage && targetW > 0.0) {
        const double ratio = (pick.docW * maxCoverage) / targetW;
        targetW *= ratio;
        targetH *= ratio;
    }
    if (targetH > pick.docH * maxCoverage && targetH > 0.0) {
        const double ratio = (pick.docH * maxCoverage) / targetH;
        targetW *= ratio;
        targetH *= ratio;
    }

    const double docX = std::clamp((canvasLeft - pick.pixelX) / zoom, 0.0, std::max(0.0, pick.docW - targetW));
    const double docY = std::clamp((canvasTop - pick.pixelY) / zoom, 0.0, std::max(0.0, pick.docH - targetH));

    TransferPlacementResult res;
    res.pageNr = pick.pageNr;
    res.docX = docX;
    res.docY = docY;
    res.targetW = targetW;
    res.targetH = targetH;
    res.dstWidgetRect = {(pick.pixelX + docX * zoom) - vp.scrollX, (pick.pixelY + docY * zoom) - vp.scrollY,
                         targetW * zoom, targetH * zoom};
    return res;
}

TransferRect mapWidgetRectToOverlay(const TransferRect& widgetRect, double widgetOriginInOverlayX,
                                    double widgetOriginInOverlayY) {
    return {widgetOriginInOverlayX + widgetRect.x, widgetOriginInOverlayY + widgetRect.y, widgetRect.w, widgetRect.h};
}

double easeOutCubic(double t) {
    const double u = std::clamp(t, 0.0, 1.0);
    const double inv = 1.0 - u;
    return 1.0 - inv * inv * inv;
}

double easeInOutCubic(double t) {
    const double u = std::clamp(t, 0.0, 1.0);
    if (u < 0.5) {
        return 4.0 * u * u * u;
    }
    const double inv = -2.0 * u + 2.0;
    return 1.0 - (inv * inv * inv) * 0.5;
}

TransferAnimationFrame evaluateTransferAnimation(const TransferRect& src, const TransferRect& dst, double elapsedMs,
                                                 double flightDurationMs, double settleDurationMs) {
    const double safeElapsed = std::max(0.0, elapsedMs);
    const double safeFlight = std::max(0.0, flightDurationMs);
    const double safeSettle = std::max(0.0, settleDurationMs);

    TransferAnimationFrame frame;

    if (safeFlight > 0.0 && safeElapsed < safeFlight) {
        const double u = std::clamp(safeElapsed / safeFlight, 0.0, 1.0);
        const double e = easeOutCubic(u);

        const double srcCx = src.x + src.w * 0.5;
        const double srcCy = src.y + src.h * 0.5;
        const double dstCx = dst.x + dst.w * 0.5;
        const double dstCy = dst.y + dst.h * 0.5;

        const double dist = std::hypot(dstCx - srcCx, dstCy - srcCy);
        const double arcY = -std::min(22.0, dist * 0.05) * std::sin(kPi * u);
        const double liftScale = 1.0 + 0.035 * std::sin(kPi * u);

        const double w = std::max(1.0, (src.w + (dst.w - src.w) * e) * liftScale);
        const double h = std::max(1.0, (src.h + (dst.h - src.h) * e) * liftScale);
        const double cx = srcCx + (dstCx - srcCx) * e;
        const double cy = srcCy + (dstCy - srcCy) * e + arcY;

        frame.rect = {cx - w * 0.5, cy - h * 0.5, w, h};
        frame.pixbufOpacity = std::min(1.0, 0.94 + 0.06 * std::sin(kPi * u));
        frame.shadowAlpha = 0.28 * std::sin(kPi * u);
        frame.borderAlpha = 0.92 * (1.0 - 0.35 * u);
        frame.arrivalPulseAlpha = 0.0;
        frame.arrivalPulseExpand = 0.0;
        frame.commitPasteNow = false;
        frame.finished = false;
        return frame;
    }

    const double settleElapsed = safeElapsed - safeFlight;
    if (safeSettle > 0.0 && settleElapsed < safeSettle) {
        const double v = std::clamp(settleElapsed / safeSettle, 0.0, 1.0);
        const double ev = easeOutCubic(v);

        frame.rect = dst;
        frame.pixbufOpacity = 0.0;
        frame.shadowAlpha = 0.0;
        frame.borderAlpha = 0.0;
        frame.arrivalPulseAlpha = 0.55 * (1.0 - ev);
        frame.arrivalPulseExpand = 10.0 * ev;
        frame.commitPasteNow = true;
        frame.finished = false;
        return frame;
    }

    frame.rect = dst;
    frame.pixbufOpacity = 0.0;
    frame.shadowAlpha = 0.0;
    frame.borderAlpha = 0.0;
    frame.arrivalPulseAlpha = 0.0;
    frame.arrivalPulseExpand = (safeSettle > 0.0) ? 10.0 : 0.0;
    frame.commitPasteNow = true;
    frame.finished = true;
    return frame;
}

struct RegionTransferAnimator::FlightState {
    RegionTransferAnimator* owner = nullptr;
    GtkWidget* mainOverlay = nullptr;
    GtkWidget* area = nullptr;
    guint tickId = 0;
    gulong drawHandlerId = 0;
    gulong areaDestroyHandlerId = 0;
    gulong overlayDestroyHandlerId = 0;
    gint64 startTimeUs = 0;
    TransferFlightSpec spec;
    TransferAnimationFrame lastFrame{};
    bool pasteCommitted = false;
    bool finishing = false;
    bool destroyed = false;
    bool inTickCallback = false;
};

RegionTransferAnimator::RegionTransferAnimator() = default;

RegionTransferAnimator::~RegionTransferAnimator() {
    *this->aliveToken = false;
    cancelAll(false);
}

bool RegionTransferAnimator::startFlight(GtkWidget* mainOverlay, TransferFlightSpec spec) {
    if (!mainOverlay || !GTK_IS_OVERLAY(mainOverlay) || !gtk_widget_get_mapped(mainOverlay)) {
        if (spec.onLandCommit) {
            auto cb = std::move(spec.onLandCommit);
            cb();
        }
        return false;
    }

    auto flight = std::make_shared<FlightState>();
    flight->owner = this;
    flight->mainOverlay = mainOverlay;
    flight->spec = std::move(spec);
    flight->lastFrame = evaluateTransferAnimation(flight->spec.srcOverlayRect, flight->spec.dstOverlayRect, 0.0,
                                                  flight->spec.flightDurationMs, flight->spec.settleDurationMs);

    GtkWidget* area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_can_focus(area, FALSE);
    gtk_widget_set_sensitive(area, FALSE);
    flight->area = area;

    auto makeCtx = [&]() {
        return new FlightCallbackCtx{this->aliveToken, this, std::weak_ptr<void>(flight)};
    };

    flight->drawHandlerId =
            g_signal_connect_data(area, "draw", srb::util::wrap_for_g_callback_v<onDraw>, makeCtx(),
                                  &srb::util::closure_notify_cb<FlightCallbackCtx>, static_cast<GConnectFlags>(0));
    flight->areaDestroyHandlerId =
            g_signal_connect_data(area, "destroy", srb::util::wrap_for_g_callback_v<onAreaDestroy>, makeCtx(),
                                  &srb::util::closure_notify_cb<FlightCallbackCtx>, static_cast<GConnectFlags>(0));
    flight->overlayDestroyHandlerId =
            g_signal_connect_data(mainOverlay, "destroy", srb::util::wrap_for_g_callback_v<onOverlayDestroy>, makeCtx(),
                                  &srb::util::closure_notify_cb<FlightCallbackCtx>, static_cast<GConnectFlags>(0));

    gtk_overlay_add_overlay(GTK_OVERLAY(mainOverlay), area);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(mainOverlay), area, TRUE);
    gtk_widget_show(area);

    flight->startTimeUs = g_get_monotonic_time();
    flight->tickId = gtk_widget_add_tick_callback(area, srb::util::wrap_v<onTick>, makeCtx(),
                                                  &srb::util::destroy_cb<FlightCallbackCtx>);

    this->flights.push_back(flight);
    gtk_widget_queue_draw(area);
    return true;
}

void RegionTransferAnimator::teardownFlight(const std::shared_ptr<FlightState>& flight, bool commitIfPending,
                                            bool removeFromContainer) {
    if (!flight) {
        return;
    }

    auto it = std::find(this->flights.begin(), this->flights.end(), flight);
    if (it != this->flights.end()) {
        this->flights.erase(it);
    }

    if (flight->area && GTK_IS_WIDGET(flight->area)) {
        if (flight->tickId != 0) {
            gtk_widget_remove_tick_callback(flight->area, flight->tickId);
            flight->tickId = 0;
        }
        if (flight->drawHandlerId != 0) {
            g_signal_handler_disconnect(flight->area, flight->drawHandlerId);
            flight->drawHandlerId = 0;
        }
        if (flight->areaDestroyHandlerId != 0) {
            g_signal_handler_disconnect(flight->area, flight->areaDestroyHandlerId);
            flight->areaDestroyHandlerId = 0;
        }
    } else {
        flight->tickId = 0;
        flight->drawHandlerId = 0;
        flight->areaDestroyHandlerId = 0;
    }

    if (flight->mainOverlay && GTK_IS_WIDGET(flight->mainOverlay)) {
        if (flight->overlayDestroyHandlerId != 0) {
            g_signal_handler_disconnect(flight->mainOverlay, flight->overlayDestroyHandlerId);
            flight->overlayDestroyHandlerId = 0;
        }
    } else {
        flight->overlayDestroyHandlerId = 0;
    }

    if (commitIfPending && !flight->pasteCommitted) {
        flight->pasteCommitted = true;
        if (flight->spec.onLandCommit) {
            auto cb = std::move(flight->spec.onLandCommit);
            cb();
        }
    }

    if (removeFromContainer && flight->mainOverlay && GTK_IS_OVERLAY(flight->mainOverlay) && flight->area &&
        GTK_IS_WIDGET(flight->area) && gtk_widget_get_parent(flight->area) == flight->mainOverlay) {
        gtk_container_remove(GTK_CONTAINER(flight->mainOverlay), flight->area);
    }

    flight->area = nullptr;
    flight->mainOverlay = nullptr;
    flight->destroyed = true;
}

void RegionTransferAnimator::cancelAll(bool commitPending) {
    auto snapshot = this->flights;
    for (const auto& flight: snapshot) {
        if (!flight) {
            continue;
        }
        if (flight->inTickCallback) {
            flight->finishing = true;
            if (commitPending && !flight->pasteCommitted) {
                flight->pasteCommitted = true;
                if (flight->spec.onLandCommit) {
                    auto cb = std::move(flight->spec.onLandCommit);
                    cb();
                }
            }
            if (flight->area && GTK_IS_WIDGET(flight->area)) {
                gtk_widget_hide(flight->area);
            }
            continue;
        }
        teardownFlight(flight, commitPending, true);
    }
}

void RegionTransferAnimator::flushDirection(TransferDirection dir, bool commitPending) {
    auto snapshot = this->flights;
    for (const auto& flight: snapshot) {
        if (!flight || flight->spec.direction != dir) {
            continue;
        }
        if (flight->inTickCallback) {
            flight->finishing = true;
            if (commitPending && !flight->pasteCommitted) {
                flight->pasteCommitted = true;
                if (flight->spec.onLandCommit) {
                    auto cb = std::move(flight->spec.onLandCommit);
                    cb();
                }
            }
            if (flight->area && GTK_IS_WIDGET(flight->area)) {
                gtk_widget_hide(flight->area);
            }
            continue;
        }
        teardownFlight(flight, commitPending, true);
    }
}

size_t RegionTransferAnimator::activeFlightCount() const {
    return this->flights.size();
}

gboolean RegionTransferAnimator::onTick(GtkWidget* widget, GdkFrameClock*, gpointer userData) {
    auto* ctx = static_cast<FlightCallbackCtx*>(userData);
    if (!ctx) {
        return G_SOURCE_REMOVE;
    }
    auto alive = ctx->ownerAlive.lock();
    auto flightVoid = ctx->flightWeak.lock();
    if (!alive || !*alive || !flightVoid || !ctx->owner) {
        return G_SOURCE_REMOVE;
    }

    auto flight = std::static_pointer_cast<FlightState>(flightVoid);
    if (flight->destroyed || flight->finishing) {
        flight->tickId = 0;
        return G_SOURCE_REMOVE;
    }

    flight->inTickCallback = true;

    if (flight->spec.dstRectResolver) {
        if (auto updatedDst = flight->spec.dstRectResolver()) {
            flight->spec.dstOverlayRect = *updatedDst;
        }
    }

    const double elapsedMs = static_cast<double>(g_get_monotonic_time() - flight->startTimeUs) / 1000.0;
    flight->lastFrame =
            evaluateTransferAnimation(flight->spec.srcOverlayRect, flight->spec.dstOverlayRect, elapsedMs,
                                      flight->spec.flightDurationMs, flight->spec.settleDurationMs);

    if (flight->lastFrame.commitPasteNow && !flight->pasteCommitted) {
        flight->pasteCommitted = true;
        if (flight->spec.onLandCommit) {
            auto cb = std::move(flight->spec.onLandCommit);
            cb();
        }
    }

    flight->inTickCallback = false;

    if (!*alive) {
        flight->tickId = 0;
        if (widget && GTK_IS_WIDGET(widget)) {
            gtk_widget_hide(widget);
            if (GtkWidget* parent = gtk_widget_get_parent(widget); parent && GTK_IS_OVERLAY(parent)) {
                struct OrphanRemoval {
                    GtkWidget* parent = nullptr;
                    GtkWidget* child = nullptr;
                };
                auto* orphan = new OrphanRemoval{parent, widget};
                g_object_add_weak_pointer(G_OBJECT(orphan->parent), reinterpret_cast<gpointer*>(&orphan->parent));
                g_object_add_weak_pointer(G_OBJECT(orphan->child), reinterpret_cast<gpointer*>(&orphan->child));
                Util::execInUiThread([orphan]() {
                    if (orphan->parent) {
                        g_object_remove_weak_pointer(G_OBJECT(orphan->parent),
                                                     reinterpret_cast<gpointer*>(&orphan->parent));
                    }
                    if (orphan->child) {
                        g_object_remove_weak_pointer(G_OBJECT(orphan->child),
                                                     reinterpret_cast<gpointer*>(&orphan->child));
                    }
                    if (orphan->parent && GTK_IS_OVERLAY(orphan->parent) && orphan->child &&
                        GTK_IS_WIDGET(orphan->child) && gtk_widget_get_parent(orphan->child) == orphan->parent) {
                        gtk_container_remove(GTK_CONTAINER(orphan->parent), orphan->child);
                    }
                    delete orphan;
                });
            }
        }
        return G_SOURCE_REMOVE;
    }

    if (flight->destroyed) {
        flight->tickId = 0;
        return G_SOURCE_REMOVE;
    }

    if (flight->lastFrame.finished || flight->finishing) {
        flight->finishing = true;
        flight->tickId = 0;
        if (widget && GTK_IS_WIDGET(widget)) {
            gtk_widget_hide(widget);
        }

        std::weak_ptr<bool> weakAlive = ctx->ownerAlive;
        std::weak_ptr<FlightState> weakFlight = flight;
        RegionTransferAnimator* ownerPtr = ctx->owner;
        Util::execInUiThread([weakAlive, weakFlight, ownerPtr]() {
            auto ownerLock = weakAlive.lock();
            auto flightLock = weakFlight.lock();
            if (!ownerLock || !*ownerLock || !flightLock || !ownerPtr) {
                return;
            }
            ownerPtr->teardownFlight(flightLock, false, true);
        });
        return G_SOURCE_REMOVE;
    }

    if (widget && GTK_IS_WIDGET(widget)) {
        gtk_widget_queue_draw(widget);
    }
    return G_SOURCE_CONTINUE;
}

gboolean RegionTransferAnimator::onDraw(GtkWidget*, cairo_t* cr, gpointer userData) {
    auto* ctx = static_cast<FlightCallbackCtx*>(userData);
    if (!ctx || !cr) {
        return FALSE;
    }
    auto alive = ctx->ownerAlive.lock();
    auto flightVoid = ctx->flightWeak.lock();
    if (!alive || !*alive || !flightVoid) {
        return FALSE;
    }

    auto flight = std::static_pointer_cast<FlightState>(flightVoid);
    if (flight->destroyed || flight->finishing) {
        return FALSE;
    }

    const TransferAnimationFrame& f = flight->lastFrame;
    const TransferFlightSpec& s = flight->spec;
    const TransferRect& r = f.rect;

    if (f.pixbufOpacity > 0.001 && r.w > 0.5 && r.h > 0.5) {
        if (f.shadowAlpha > 0.001) {
            cairo_save(cr);
            drawRoundedRectPath(cr, r.x + 2.0, r.y + 5.0, r.w, r.h, 5.0);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, f.shadowAlpha * 0.45);
            cairo_fill(cr);

            drawRoundedRectPath(cr, r.x + 1.0, r.y + 2.5, r.w, r.h, 4.0);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, f.shadowAlpha * 0.65);
            cairo_fill(cr);
            cairo_restore(cr);
        }

        if (s.transparentInk) {
            cairo_save(cr);
            drawRoundedRectPath(cr, r.x, r.y, r.w, r.h, 3.0);
            cairo_set_source_rgba(cr, 0.04, 0.09, 0.16, 0.65 * f.pixbufOpacity);
            cairo_fill(cr);
            cairo_restore(cr);
        }

        if (s.pixbuf) {
            const int pw = std::max(1, gdk_pixbuf_get_width(s.pixbuf.get()));
            const int ph = std::max(1, gdk_pixbuf_get_height(s.pixbuf.get()));
            cairo_save(cr);
            drawRoundedRectPath(cr, r.x, r.y, r.w, r.h, 3.0);
            cairo_clip(cr);
            cairo_translate(cr, r.x, r.y);
            cairo_scale(cr, r.w / static_cast<double>(pw), r.h / static_cast<double>(ph));
            gdk_cairo_set_source_pixbuf(cr, s.pixbuf.get(), 0.0, 0.0);
            cairo_paint_with_alpha(cr, f.pixbufOpacity);
            cairo_restore(cr);
        }

        if (f.borderAlpha > 0.001) {
            cairo_save(cr);
            drawRoundedRectPath(cr, r.x, r.y, r.w, r.h, 3.0);
            cairo_set_source_rgba(cr, s.accentR, s.accentG, s.accentB, f.borderAlpha);
            cairo_set_line_width(cr, 2.0);
            cairo_stroke(cr);
            cairo_restore(cr);
        }
    }

    if (f.arrivalPulseAlpha > 0.001 && r.w > 0.5 && r.h > 0.5) {
        const double ex = f.arrivalPulseExpand;
        cairo_save(cr);
        drawRoundedRectPath(cr, r.x - ex, r.y - ex, r.w + 2.0 * ex, r.h + 2.0 * ex, 4.0);
        cairo_set_source_rgba(cr, s.accentR, s.accentG, s.accentB, f.arrivalPulseAlpha * 0.14);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, s.accentR, s.accentG, s.accentB, f.arrivalPulseAlpha);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
        cairo_restore(cr);
    }

    return FALSE;
}

void RegionTransferAnimator::onAreaDestroy(GtkWidget*, gpointer userData) {
    auto* ctx = static_cast<FlightCallbackCtx*>(userData);
    if (!ctx) {
        return;
    }
    auto alive = ctx->ownerAlive.lock();
    auto flightVoid = ctx->flightWeak.lock();
    if (!flightVoid) {
        return;
    }
    auto flight = std::static_pointer_cast<FlightState>(flightVoid);
    flight->area = nullptr;
    flight->tickId = 0;
    flight->drawHandlerId = 0;
    flight->areaDestroyHandlerId = 0;
    flight->destroyed = true;
    if (alive && *alive && ctx->owner) {
        ctx->owner->teardownFlight(flight, false, false);
    }
}

void RegionTransferAnimator::onOverlayDestroy(GtkWidget*, gpointer userData) {
    auto* ctx = static_cast<FlightCallbackCtx*>(userData);
    if (!ctx) {
        return;
    }
    auto alive = ctx->ownerAlive.lock();
    auto flightVoid = ctx->flightWeak.lock();
    if (!flightVoid) {
        return;
    }
    auto flight = std::static_pointer_cast<FlightState>(flightVoid);
    flight->mainOverlay = nullptr;
    flight->overlayDestroyHandlerId = 0;
    if (alive && *alive && ctx->owner) {
        ctx->owner->teardownFlight(flight, false, false);
    }
}

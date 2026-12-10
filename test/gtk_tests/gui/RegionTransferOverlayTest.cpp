/*
 * Sersif Board
 *
 * GTK3 integration tests for RegionTransferAnimator & GtkOverlay lifecycle:
 * non-blocking pass-through overlay flags, tick-driven completion & cleanup,
 * cancellation/flush semantics, and unmapped-overlay synchronous fallback.
 */

#include <memory>

#include <glib.h>
#include <gtk/gtk.h>

#include "gui/RegionTransferAnimation.h"
#include "util/raii/GObjectSPtr.h"

#include "../dialog/GtkTest.h"

namespace {

int countOverlayChildren(GtkWidget* overlay) {
    GList* children = gtk_container_get_children(GTK_CONTAINER(overlay));
    int count = 0;
    for (GList* it = children; it != nullptr; it = it->next) {
        ++count;
    }
    g_list_free(children);
    return count;
}

GtkWidget* findAddedOverlayChild(GtkWidget* overlay, GtkWidget* baseChild) {
    GList* children = gtk_container_get_children(GTK_CONTAINER(overlay));
    GtkWidget* found = nullptr;
    for (GList* it = children; it != nullptr; it = it->next) {
        auto* w = static_cast<GtkWidget*>(it->data);
        if (w != baseChild) {
            found = w;
            break;
        }
    }
    g_list_free(children);
    return found;
}

void pumpMainLoopMs(int ms) {
    const gint64 deadlineUs = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
    while (g_get_monotonic_time() < deadlineUs) {
        while (g_main_context_iteration(nullptr, FALSE)) {
        }
        g_usleep(2000);
    }
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
}

template <typename Pred>
bool pumpUntil(Pred&& pred, int timeoutMs) {
    const gint64 deadlineUs = g_get_monotonic_time() + static_cast<gint64>(timeoutMs) * 1000;
    while (g_get_monotonic_time() < deadlineUs) {
        while (g_main_context_iteration(nullptr, FALSE)) {
        }
        if (pred()) {
            return true;
        }
        g_usleep(2000);
    }
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    return pred();
}

srb::util::GObjectSPtr<GdkPixbuf> makeTestPixbuf() {
    GdkPixbuf* raw = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 32, 24);
    if (raw) {
        gdk_pixbuf_fill(raw, 0x38BDF8FFu);
    }
    return srb::util::GObjectSPtr<GdkPixbuf>(raw, srb::util::adopt);
}

}  // namespace

class RegionTransferOverlayTest: public GtkTest {
protected:
    void runTest(GtkApplication* app) override {
        // 1. Always verify unmapped-overlay synchronous fallback
        {
            GtkWidget* hiddenWin = gtk_application_window_new(app);
            GtkWidget* unmappedOverlay = gtk_overlay_new();
            GtkWidget* baseArea = gtk_drawing_area_new();
            gtk_container_add(GTK_CONTAINER(unmappedOverlay), baseArea);
            gtk_container_add(GTK_CONTAINER(hiddenWin), unmappedOverlay);

            ASSERT_FALSE(gtk_widget_get_mapped(unmappedOverlay));

            RegionTransferAnimator animator;
            int commitCount = 0;
            TransferFlightSpec spec;
            spec.pixbuf = makeTestPixbuf();
            spec.srcOverlayRect = {10.0, 10.0, 60.0, 40.0};
            spec.dstOverlayRect = {120.0, 80.0, 80.0, 60.0};
            spec.flightDurationMs = 40.0;
            spec.settleDurationMs = 20.0;
            spec.onLandCommit = [&commitCount]() { ++commitCount; };

            const bool started = animator.startFlight(unmappedOverlay, std::move(spec));
            EXPECT_FALSE(started);
            EXPECT_EQ(commitCount, 1);
            EXPECT_EQ(animator.activeFlightCount(), 0u);
            EXPECT_EQ(countOverlayChildren(unmappedOverlay), 1);

            gtk_widget_destroy(hiddenWin);
        }

        // 2. Realized & shown window + mapped GtkOverlay tests
        GtkWidget* window = gtk_application_window_new(app);
        gtk_window_set_default_size(GTK_WINDOW(window), 420, 320);

        GtkWidget* overlay = gtk_overlay_new();
        GtkWidget* canvasArea = gtk_drawing_area_new();
        gtk_widget_set_size_request(canvasArea, 420, 320);
        gtk_container_add(GTK_CONTAINER(overlay), canvasArea);
        gtk_container_add(GTK_CONTAINER(window), overlay);

        gtk_widget_show_all(window);
        pumpMainLoopMs(30);

        if (gtk_widget_get_mapped(overlay)) {
            RegionTransferAnimator animator;
            auto pixbuf = makeTestPixbuf();

            // 2a. Normal tick-driven flight completion & zero stale overlay children
            {
                int commitCount = 0;
                TransferFlightSpec spec;
                spec.pixbuf = pixbuf;
                spec.srcOverlayRect = {20.0, 30.0, 80.0, 50.0};
                spec.dstOverlayRect = {220.0, 160.0, 120.0, 80.0};
                spec.direction = TransferDirection::PdfToBoard;
                spec.flightDurationMs = 40.0;
                spec.settleDurationMs = 20.0;
                spec.onLandCommit = [&commitCount]() { ++commitCount; };

                ASSERT_TRUE(animator.startFlight(overlay, std::move(spec)));
                EXPECT_EQ(animator.activeFlightCount(), 1u);
                EXPECT_EQ(countOverlayChildren(overlay), 2);

                GtkWidget* overlayChild = findAddedOverlayChild(overlay, canvasArea);
                ASSERT_NE(overlayChild, nullptr);
                EXPECT_TRUE(gtk_overlay_get_overlay_pass_through(GTK_OVERLAY(overlay), overlayChild) == TRUE);
                EXPECT_TRUE(gtk_widget_get_can_focus(overlayChild) == FALSE);
                EXPECT_TRUE(gtk_widget_get_sensitive(overlayChild) == FALSE);
                EXPECT_TRUE(gtk_widget_get_visible(overlayChild) == TRUE);

                const bool completed = pumpUntil(
                        [&]() { return commitCount == 1 && animator.activeFlightCount() == 0u; }, 2500);
                EXPECT_TRUE(completed);
                EXPECT_EQ(commitCount, 1);
                EXPECT_EQ(animator.activeFlightCount(), 0u);
                EXPECT_EQ(countOverlayChildren(overlay), 1);
            }

            // 2b. cancelAll(true) commits pending paste once and cleans up overlay child
            {
                int commitCount = 0;
                TransferFlightSpec spec;
                spec.pixbuf = pixbuf;
                spec.srcOverlayRect = {25.0, 25.0, 70.0, 50.0};
                spec.dstOverlayRect = {200.0, 140.0, 100.0, 70.0};
                spec.direction = TransferDirection::BoardToPdf;
                spec.flightDurationMs = 200.0;
                spec.settleDurationMs = 80.0;
                spec.onLandCommit = [&commitCount]() { ++commitCount; };

                ASSERT_TRUE(animator.startFlight(overlay, std::move(spec)));
                EXPECT_EQ(animator.activeFlightCount(), 1u);
                EXPECT_EQ(countOverlayChildren(overlay), 2);

                animator.cancelAll(true);
                EXPECT_EQ(commitCount, 1);
                EXPECT_EQ(animator.activeFlightCount(), 0u);
                EXPECT_EQ(countOverlayChildren(overlay), 1);
            }

            // 2c. cancelAll(false) discards pending paste and cleans up overlay child
            {
                int commitCount = 0;
                TransferFlightSpec spec;
                spec.pixbuf = pixbuf;
                spec.srcOverlayRect = {25.0, 25.0, 70.0, 50.0};
                spec.dstOverlayRect = {200.0, 140.0, 100.0, 70.0};
                spec.direction = TransferDirection::PdfToBoard;
                spec.flightDurationMs = 200.0;
                spec.settleDurationMs = 80.0;
                spec.onLandCommit = [&commitCount]() { ++commitCount; };

                ASSERT_TRUE(animator.startFlight(overlay, std::move(spec)));
                EXPECT_EQ(animator.activeFlightCount(), 1u);
                EXPECT_EQ(countOverlayChildren(overlay), 2);

                animator.cancelAll(false);
                EXPECT_EQ(commitCount, 0);
                EXPECT_EQ(animator.activeFlightCount(), 0u);
                EXPECT_EQ(countOverlayChildren(overlay), 1);
            }
        } else {
            GTEST_LOG_(INFO) << "GtkOverlay did not map under current display; mapped tick-callback checks skipped.";
        }

        gtk_widget_destroy(window);
    }
};

TEST_F(RegionTransferOverlayTest, overlayAnimationLifecycleAndFallback) {}

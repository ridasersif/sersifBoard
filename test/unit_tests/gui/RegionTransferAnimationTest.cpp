/*
 * Sersif Board
 *
 * Unit tests for pure transfer placement geometry & animation frame evaluation.
 */

#include <cmath>
#include <vector>

#include <gtest/gtest.h>

#include "gui/RegionTransferAnimation.h"

namespace {

std::vector<TransferPageLayout> makeTwoPageLayout() {
    TransferPageLayout p0;
    p0.pageNr = 0;
    p0.pixelX = 20.0;
    p0.pixelY = 20.0;
    p0.displayW = 600.0;
    p0.displayH = 800.0;
    p0.docW = 600.0;
    p0.docH = 800.0;

    TransferPageLayout p1;
    p1.pageNr = 1;
    p1.pixelX = 20.0;
    p1.pixelY = 840.0;
    p1.displayW = 600.0;
    p1.displayH = 800.0;
    p1.docW = 600.0;
    p1.docH = 800.0;

    return {p0, p1};
}

}  // namespace

TEST(RegionTransferAnimationTest, OppositeCanvasPlacementCentersInViewportForBothDirections) {
    const auto pages = makeTwoPageLayout();

    // PdfToBoard-style: viewport centered on page 0 at 1.0x zoom
    TransferViewport boardVp;
    boardVp.scrollX = 0.0;
    boardVp.scrollY = 0.0;
    boardVp.width = 800.0;
    boardVp.height = 600.0;
    boardVp.zoom = 1.0;
    boardVp.maxPageCoverage = 0.85;
    boardVp.minDocDim = 16.0;

    const auto toBoard = computeOppositeCanvasPlacement(boardVp, pages, 0, 120.0, 80.0);
    EXPECT_EQ(toBoard.pageNr, 0u);
    EXPECT_NEAR(toBoard.targetW, 120.0, 1e-6);
    EXPECT_NEAR(toBoard.targetH, 80.0, 1e-6);
    // viewCenter = (400, 300), desiredLeft = 340, desiredTop = 260, page origin = (20, 20)
    EXPECT_NEAR(toBoard.docX, 320.0, 1e-6);
    EXPECT_NEAR(toBoard.docY, 240.0, 1e-6);
    EXPECT_NEAR(toBoard.dstWidgetRect.x, 340.0, 1e-6);
    EXPECT_NEAR(toBoard.dstWidgetRect.y, 260.0, 1e-6);
    EXPECT_NEAR(toBoard.dstWidgetRect.w, 120.0, 1e-6);
    EXPECT_NEAR(toBoard.dstWidgetRect.h, 80.0, 1e-6);

    // BoardToPdf-style: viewport scrolled down onto page 1
    TransferViewport pdfVp = boardVp;
    pdfVp.scrollY = 900.0;
    pdfVp.width = 500.0;
    pdfVp.height = 400.0;

    const auto toPdf = computeOppositeCanvasPlacement(pdfVp, pages, 0, 100.0, 60.0);
    EXPECT_EQ(toPdf.pageNr, 1u);
    EXPECT_NEAR(toPdf.targetW, 100.0, 1e-6);
    EXPECT_NEAR(toPdf.targetH, 60.0, 1e-6);
    // viewCenter = (250, 1100), desiredLeft = 200, desiredTop = 1070, page1 origin = (20, 840)
    EXPECT_NEAR(toPdf.docX, 180.0, 1e-6);
    EXPECT_NEAR(toPdf.docY, 230.0, 1e-6);
    EXPECT_NEAR(toPdf.dstWidgetRect.x, 200.0, 1e-6);
    EXPECT_NEAR(toPdf.dstWidgetRect.y, 170.0, 1e-6);
}

TEST(RegionTransferAnimationTest, OppositeCanvasPlacementZoomScalingAndProportionalClamp) {
    TransferPageLayout page;
    page.pageNr = 0;
    page.pixelX = 0.0;
    page.pixelY = 0.0;
    page.docW = 500.0;
    page.docH = 400.0;

    for (double zoom: {0.5, 1.0, 2.0}) {
        page.displayW = page.docW * zoom;
        page.displayH = page.docH * zoom;

        TransferViewport vp;
        vp.scrollX = 0.0;
        vp.scrollY = 0.0;
        vp.width = 400.0;
        vp.height = 300.0;
        vp.zoom = zoom;
        vp.maxPageCoverage = 0.85;
        vp.minDocDim = 16.0;

        // Moderate cutout scales inversely with zoom
        const auto normal = computeOppositeCanvasPlacement(vp, {page}, 0, 100.0, 50.0);
        EXPECT_NEAR(normal.targetW, 100.0 / zoom, 1e-6);
        EXPECT_NEAR(normal.targetH, 50.0 / zoom, 1e-6);
        EXPECT_NEAR(normal.dstWidgetRect.w, 100.0, 1e-6);
        EXPECT_NEAR(normal.dstWidgetRect.h, 50.0, 1e-6);

        // Oversized cutout is clamped proportionally to 0.85 * pageSize
        const auto clamped = computeOppositeCanvasPlacement(vp, {page}, 0, 2000.0 * zoom, 1000.0 * zoom);
        EXPECT_LE(clamped.targetW, page.docW * 0.85 + 1e-6);
        EXPECT_LE(clamped.targetH, page.docH * 0.85 + 1e-6);
        // Aspect ratio 2:1 preserved -> height hits 0.85 * 400 = 340 or width hits 0.85 * 500 = 425
        // 425 x 212.5 fits within 425 x 340
        EXPECT_NEAR(clamped.targetW, 425.0, 1e-6);
        EXPECT_NEAR(clamped.targetH, 212.5, 1e-6);
    }
}

TEST(RegionTransferAnimationTest, OppositeCanvasPlacementEmptyPagesFallback) {
    TransferViewport vp;
    vp.scrollX = 0.0;
    vp.scrollY = 0.0;
    vp.width = 600.0;
    vp.height = 800.0;
    vp.zoom = 1.0;

    const auto res = computeOppositeCanvasPlacement(vp, {}, 3, 120.0, 80.0);
    EXPECT_EQ(res.pageNr, 3u);
    EXPECT_NEAR(res.targetW, 120.0, 1e-6);
    EXPECT_NEAR(res.targetH, 80.0, 1e-6);
    EXPECT_NEAR(res.docX, 240.0, 1e-6);
    EXPECT_NEAR(res.docY, 360.0, 1e-6);
    EXPECT_NEAR(res.dstWidgetRect.x, 240.0, 1e-6);
    EXPECT_NEAR(res.dstWidgetRect.y, 360.0, 1e-6);
}

TEST(RegionTransferAnimationTest, DropCanvasPlacementClampsToPageEdgesAndMaxCoverage) {
    TransferPageLayout page;
    page.pageNr = 2;
    page.pixelX = 50.0;
    page.pixelY = 100.0;
    page.docW = 500.0;
    page.docH = 700.0;
    page.displayW = 500.0;
    page.displayH = 700.0;

    TransferViewport vp;
    vp.scrollX = 10.0;
    vp.scrollY = 20.0;
    vp.width = 600.0;
    vp.height = 800.0;
    vp.zoom = 1.0;
    vp.maxPageCoverage = 0.96;
    vp.minDocDim = 12.0;

    // Drop past top-left edge -> clamped to (0, 0) on page
    const auto topLeft = computeDropCanvasPlacement(vp, {page}, 0, -200.0, -200.0, 100.0, 60.0);
    EXPECT_EQ(topLeft.pageNr, 2u);
    EXPECT_NEAR(topLeft.docX, 0.0, 1e-6);
    EXPECT_NEAR(topLeft.docY, 0.0, 1e-6);
    EXPECT_NEAR(topLeft.dstWidgetRect.x, page.pixelX - vp.scrollX, 1e-6);
    EXPECT_NEAR(topLeft.dstWidgetRect.y, page.pixelY - vp.scrollY, 1e-6);

    // Drop past bottom-right edge -> clamped to (docW - targetW, docH - targetH)
    const auto bottomRight = computeDropCanvasPlacement(vp, {page}, 0, 900.0, 1200.0, 100.0, 60.0);
    EXPECT_EQ(bottomRight.pageNr, 2u);
    EXPECT_NEAR(bottomRight.docX, 400.0, 1e-6);
    EXPECT_NEAR(bottomRight.docY, 640.0, 1e-6);

    // Oversized drop clamped proportionally to 0.96 * pageSize
    const auto oversized = computeDropCanvasPlacement(vp, {page}, 0, 50.0, 100.0, 1000.0, 1400.0);
    EXPECT_LE(oversized.targetW, page.docW * 0.96 + 1e-6);
    EXPECT_LE(oversized.targetH, page.docH * 0.96 + 1e-6);
    // Aspect 500:700 matches 5:7, so both hit 0.96 exactly
    EXPECT_NEAR(oversized.targetW, 500.0 * 0.96, 1e-6);
    EXPECT_NEAR(oversized.targetH, 700.0 * 0.96, 1e-6);
}

TEST(RegionTransferAnimationTest, MapWidgetRectToOverlayPreservesSubPixelOffsetsBothDirections) {
    const TransferRect widgetRect{12.25, 45.75, 180.5, 92.25};

    // Board -> Overlay
    const auto mappedA = mapWidgetRectToOverlay(widgetRect, 310.5, 48.25);
    EXPECT_NEAR(mappedA.x, 322.75, 1e-9);
    EXPECT_NEAR(mappedA.y, 94.0, 1e-9);
    EXPECT_NEAR(mappedA.w, 180.5, 1e-9);
    EXPECT_NEAR(mappedA.h, 92.25, 1e-9);

    // Pdf Dock -> Overlay (and inverse offset)
    const auto mappedB = mapWidgetRectToOverlay(widgetRect, -12.25, 14.5);
    EXPECT_NEAR(mappedB.x, 0.0, 1e-9);
    EXPECT_NEAR(mappedB.y, 60.25, 1e-9);
    EXPECT_NEAR(mappedB.w, 180.5, 1e-9);
    EXPECT_NEAR(mappedB.h, 92.25, 1e-9);
}

TEST(RegionTransferAnimationTest, EvaluateTransferAnimationProgressionAndBoundaries) {
    const TransferRect src{100.0, 200.0, 120.0, 80.0};
    const TransferRect dst{500.0, 240.0, 240.0, 160.0};
    constexpr double kFlightMs = 260.0;
    constexpr double kSettleMs = 110.0;

    // t = 0: starts cleanly at src
    const auto f0 = evaluateTransferAnimation(src, dst, 0.0, kFlightMs, kSettleMs);
    EXPECT_FALSE(f0.commitPasteNow);
    EXPECT_FALSE(f0.finished);
    EXPECT_NEAR(f0.rect.x, src.x, 1e-6);
    EXPECT_NEAR(f0.rect.y, src.y, 1e-6);
    EXPECT_NEAR(f0.rect.w, src.w, 1e-6);
    EXPECT_NEAR(f0.rect.h, src.h, 1e-6);
    EXPECT_NEAR(f0.arrivalPulseAlpha, 0.0, 1e-9);
    EXPECT_GT(f0.pixbufOpacity, 0.9);
    EXPECT_GT(f0.borderAlpha, 0.5);

    // Mid-flight: interpolated center with upward arc, active shadow, not yet committed
    const auto fMid = evaluateTransferAnimation(src, dst, kFlightMs * 0.5, kFlightMs, kSettleMs);
    EXPECT_FALSE(fMid.commitPasteNow);
    EXPECT_FALSE(fMid.finished);
    const double midCx = fMid.rect.x + fMid.rect.w * 0.5;
    const double midCy = fMid.rect.y + fMid.rect.h * 0.5;
    const double srcCx = src.x + src.w * 0.5;
    const double dstCx = dst.x + dst.w * 0.5;
    const double srcCy = src.y + src.h * 0.5;
    const double dstCy = dst.y + dst.h * 0.5;
    EXPECT_GT(midCx, srcCx);
    EXPECT_LT(midCx, dstCx);
    // easeOutCubic(0.5) = 0.875; linear y would be srcCy + 0.875*(dstCy - srcCy), minus upward arc
    const double linearEasedCy = srcCy + easeOutCubic(0.5) * (dstCy - srcCy);
    EXPECT_LT(midCy, linearEasedCy);
    EXPECT_GT(fMid.shadowAlpha, 0.1);
    EXPECT_GT(fMid.pixbufOpacity, 0.95);

    // t = flightDurationMs: commitPasteNow becomes true, pixbufOpacity drops to 0, arrival pulse begins
    const auto fLand = evaluateTransferAnimation(src, dst, kFlightMs, kFlightMs, kSettleMs);
    EXPECT_TRUE(fLand.commitPasteNow);
    EXPECT_FALSE(fLand.finished);
    EXPECT_DOUBLE_EQ(fLand.pixbufOpacity, 0.0);
    EXPECT_DOUBLE_EQ(fLand.shadowAlpha, 0.0);
    EXPECT_DOUBLE_EQ(fLand.borderAlpha, 0.0);
    EXPECT_NEAR(fLand.rect.x, dst.x, 1e-9);
    EXPECT_NEAR(fLand.rect.y, dst.y, 1e-9);
    EXPECT_NEAR(fLand.rect.w, dst.w, 1e-9);
    EXPECT_NEAR(fLand.rect.h, dst.h, 1e-9);
    EXPECT_NEAR(fLand.arrivalPulseAlpha, 0.55, 1e-6);
    EXPECT_NEAR(fLand.arrivalPulseExpand, 0.0, 1e-6);

    // Mid-settle: arrival pulse decays and expands
    const auto fSettle = evaluateTransferAnimation(src, dst, kFlightMs + kSettleMs * 0.5, kFlightMs, kSettleMs);
    EXPECT_TRUE(fSettle.commitPasteNow);
    EXPECT_FALSE(fSettle.finished);
    EXPECT_DOUBLE_EQ(fSettle.pixbufOpacity, 0.0);
    EXPECT_GT(fSettle.arrivalPulseAlpha, 0.0);
    EXPECT_LT(fSettle.arrivalPulseAlpha, fLand.arrivalPulseAlpha);
    EXPECT_GT(fSettle.arrivalPulseExpand, 0.0);
    EXPECT_LT(fSettle.arrivalPulseExpand, 10.0);

    // t >= total: finished
    const auto fDone = evaluateTransferAnimation(src, dst, kFlightMs + kSettleMs, kFlightMs, kSettleMs);
    EXPECT_TRUE(fDone.commitPasteNow);
    EXPECT_TRUE(fDone.finished);
    EXPECT_DOUBLE_EQ(fDone.pixbufOpacity, 0.0);
    EXPECT_DOUBLE_EQ(fDone.arrivalPulseAlpha, 0.0);
    EXPECT_NEAR(fDone.rect.x, dst.x, 1e-9);
    EXPECT_NEAR(fDone.rect.y, dst.y, 1e-9);

    const auto fOver = evaluateTransferAnimation(src, dst, kFlightMs + kSettleMs + 500.0, kFlightMs, kSettleMs);
    EXPECT_TRUE(fOver.commitPasteNow);
    EXPECT_TRUE(fOver.finished);
}

TEST(RegionTransferAnimationTest, EvaluateTransferAnimationEdgeCases) {
    const TransferRect same{200.0, 150.0, 90.0, 70.0};

    // Degenerate src == dst: finite coordinates, no NaN, zero arc displacement
    const auto fSameMid = evaluateTransferAnimation(same, same, 130.0, 260.0, 110.0);
    EXPECT_FALSE(fSameMid.commitPasteNow);
    EXPECT_FALSE(fSameMid.finished);
    EXPECT_TRUE(std::isfinite(fSameMid.rect.x));
    EXPECT_TRUE(std::isfinite(fSameMid.rect.y));
    EXPECT_NEAR(fSameMid.rect.x + fSameMid.rect.w * 0.5, same.x + same.w * 0.5, 1e-6);
    EXPECT_NEAR(fSameMid.rect.y + fSameMid.rect.h * 0.5, same.y + same.h * 0.5, 1e-6);

    // Zero flight + zero settle: commits and finishes immediately
    const TransferRect dst{400.0, 300.0, 100.0, 80.0};
    const auto fZeroBoth = evaluateTransferAnimation(same, dst, 0.0, 0.0, 0.0);
    EXPECT_TRUE(fZeroBoth.commitPasteNow);
    EXPECT_TRUE(fZeroBoth.finished);
    EXPECT_NEAR(fZeroBoth.rect.x, dst.x, 1e-9);
    EXPECT_NEAR(fZeroBoth.rect.y, dst.y, 1e-9);

    // Zero flight + non-zero settle: commits immediately and enters settle
    const auto fZeroFlight = evaluateTransferAnimation(same, dst, 0.0, 0.0, 100.0);
    EXPECT_TRUE(fZeroFlight.commitPasteNow);
    EXPECT_FALSE(fZeroFlight.finished);
    EXPECT_DOUBLE_EQ(fZeroFlight.pixbufOpacity, 0.0);
    EXPECT_GT(fZeroFlight.arrivalPulseAlpha, 0.0);

    // Negative elapsedMs clamps cleanly to 0
    const auto fNeg = evaluateTransferAnimation(same, dst, -25.0, 200.0, 100.0);
    EXPECT_FALSE(fNeg.commitPasteNow);
    EXPECT_FALSE(fNeg.finished);
    EXPECT_NEAR(fNeg.rect.x, same.x, 1e-9);
    EXPECT_NEAR(fNeg.rect.y, same.y, 1e-9);

    // Easing helpers stay bounded
    EXPECT_DOUBLE_EQ(easeOutCubic(-0.5), 0.0);
    EXPECT_DOUBLE_EQ(easeOutCubic(1.5), 1.0);
    EXPECT_DOUBLE_EQ(easeInOutCubic(-0.5), 0.0);
    EXPECT_DOUBLE_EQ(easeInOutCubic(1.5), 1.0);
}

/*
 * Sersif Board
 *
 * Performance and regression unit tests for the real-time ink hot path:
 * StrokeHandler + StrokeStabilizer + StrokeToolView + PlainBackgroundView
 * cache bounds, vector surface bypass, and SplineSegment::toPointVector.
 *
 * @license GNU GPLv2 or later
 */

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

#include <cairo-pdf.h>
#include <cairo-svg.h>
#include <cairo.h>
#include <config-test.h>
#include <gtest/gtest.h>

#include "control/Control.h"
#include "control/ToolEnums.h"
#include "control/ToolHandler.h"
#include "control/settings/Settings.h"
#include "control/tools/StrokeHandler.h"
#include "control/tools/StrokeStabilizer.h"
#include "gui/GladeSearchpath.h"
#include "gui/inputdevices/PositionInputData.h"
#include "model/Document.h"
#include "model/Layer.h"
#include "model/LineStyle.h"
#include "model/PageType.h"
#include "model/Point.h"
#include "model/SplineSegment.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/Range.h"
#include "util/Rectangle.h"
#include "util/raii/CairoWrappers.h"
#include "view/Repaintable.h"
#include "view/background/PlainBackgroundView.h"
#include "view/overlays/OverlayView.h"

using srb::util::CairoSPtr;
using srb::util::CairoSurfaceSPtr;

namespace {

constexpr Color CHALK_GREEN_COLOR{0x074b38U};
constexpr Color CHALK_BLACK_COLOR{0x13161cU};
constexpr Color CHALK_SLATE_COLOR{0x1c1e22U};
constexpr Color CHALK_NAVY_COLOR{0x193347U};
constexpr Color CHALK_GRAPHITE_COLOR{0x2e3334U};
constexpr Color CRUMPLED_PAPER_COLOR{0xf4f5f7U};

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tmpDir = Util::getTmpDirSubfolder("ink_hotpath_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        gladePath.addSearchDirectory(tmpDir);
    }
    return gladePath;
}

class MockRepaintable final: public srb::view::Repaintable {
public:
    MockRepaintable(double zoom, double width, double height, ZoomControl* zoomCtrl):
            zoom(zoom), width(width), height(height), zoomCtrl(zoomCtrl) {}

    Range getVisiblePart() const override { return Range(0.0, 0.0, this->width, this->height); }
    double getZoom() const override { return this->zoom; }
    ZoomControl* getZoomControl() const override { return this->zoomCtrl; }
    double getWidth() const override { return this->width; }
    double getHeight() const override { return this->height; }

    srb::util::Point<double> toWidgetCoordinates(const srb::util::Point<double>& p) const override {
        return {p.x * this->zoom, p.y * this->zoom};
    }
    srb::util::Rectangle<double> toWidgetCoordinates(const srb::util::Rectangle<double>& r) const override {
        return {r.x * this->zoom, r.y * this->zoom, r.width * this->zoom, r.height * this->zoom};
    }

    void flagDirtyRegion(const Range& rg) const override {
        this->lastDirtyRange = rg;
        ++this->dirtyCount;
    }

    void drawAndDeleteToolView(srb::view::ToolView*, const Range&) override { this->ownedOverlay.reset(); }
    void deleteOverlayView(srb::view::OverlayView*, const Range&) override { this->ownedOverlay.reset(); }
    cairo_operator_t getHighlighterOperator() const override { return CAIRO_OPERATOR_MULTIPLY; }

    void setOwnedOverlay(std::unique_ptr<srb::view::OverlayView> ov) { this->ownedOverlay = std::move(ov); }
    srb::view::OverlayView* getOwnedOverlay() const { return this->ownedOverlay.get(); }

    double zoom = 1.0;
    double width = 595.0;
    double height = 842.0;
    ZoomControl* zoomCtrl = nullptr;
    mutable Range lastDirtyRange;
    mutable size_t dirtyCount = 0;
    std::unique_ptr<srb::view::OverlayView> ownedOverlay;
};

struct LatencyStats {
    double avgMs = 0.0;
    double p99Ms = 0.0;
    double maxMs = 0.0;
};

LatencyStats runSyntheticStrokeBenchmark(Color bgColor, bool useClippedBgRedraw) {
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.getSettings()->setStabilizerAveragingMethod(StrokeStabilizer::AveragingMethod::NONE);
    control.getSettings()->setStabilizerPreprocessor(StrokeStabilizer::Preprocessor::NONE);
    control.getToolHandler()->selectTool(TOOL_PEN);
    control.getToolHandler()->setDrawingType(DRAWING_TYPE_DEFAULT);
    control.getToolHandler()->setPenFillEnabled(false);
    control.getToolHandler()->setLineStyle(LineStyle());
    control.getToolHandler()->setPenSize(TOOL_SIZE_MEDIUM);

    constexpr double pageW = 595.0;
    constexpr double pageH = 842.0;
    constexpr double zoom = 1.5;

    auto page = std::make_shared<SrbPage>(pageW, pageH);
    page->setBackgroundType(PageType(PageTypeFormat::Plain));
    page->setBackgroundColor(bgColor);
    control.getDocument()->lock();
    control.getDocument()->addPage(page);
    control.getDocument()->unlock();

    MockRepaintable repaintable(zoom, pageW, pageH, control.getZoomControl());

    const int bufW = static_cast<int>(std::ceil(pageW * zoom));
    const int bufH = static_cast<int>(std::ceil(pageH * zoom));
    CairoSurfaceSPtr pageSurf(cairo_image_surface_create(CAIRO_FORMAT_RGB24, bufW, bufH), srb::util::adopt);
    CairoSPtr cr(cairo_create(pageSurf.get()), srb::util::adopt);
    cairo_scale(cr.get(), zoom, zoom);

    srb::view::PlainBackgroundView bgView(pageW, pageH, bgColor);
    // Initial full-page background render (warm cache, just like PageView::rerenderPage)
    bgView.draw(cr.get());
    const size_t cacheBytesAfterWarmup = srb::view::PlainBackgroundView::getScaledCacheBytes();

    StrokeHandler handler(&control, page);
    PositionInputData down{};
    down.x = 40.0 * zoom;
    down.y = 120.0 * zoom;
    down.pressure = 0.5;
    down.timestamp = 1;
    down.state = static_cast<GdkModifierType>(0);
    handler.onButtonPressEvent(down, zoom);

    repaintable.setOwnedOverlay(handler.createView(&repaintable));
    EXPECT_NE(repaintable.getOwnedOverlay(), nullptr);
    if (!repaintable.getOwnedOverlay()) {
        return {};
    }
    repaintable.getOwnedOverlay()->draw(cr.get());

    constexpr int NUM_EVENTS = 1000;
    std::vector<double> samplesMs;
    samplesMs.reserve(NUM_EVENTS);
    double motionSumMs = 0.0;
    double overlaySumMs = 0.0;
    double bgSumMs = 0.0;

    for (int i = 1; i <= NUM_EVENTS; ++i) {
        const double t = static_cast<double>(i) * 0.05;
        PositionInputData ev{};
        ev.x = (40.0 + static_cast<double>(i) * 0.45) * zoom;
        ev.y = (120.0 + std::sin(t) * 35.0 + static_cast<double>(i) * 0.25) * zoom;
        ev.pressure = 0.35 + 0.45 * std::abs(std::sin(t * 0.7));
        ev.timestamp = static_cast<guint32>(1 + i * 4);
        ev.state = static_cast<GdkModifierType>(0);

        repaintable.lastDirtyRange = Range();
        const auto t0 = std::chrono::steady_clock::now();
        handler.onMotionNotifyEvent(ev, zoom);
        const auto t1 = std::chrono::steady_clock::now();
        if (repaintable.lastDirtyRange.isValid()) {
            if (auto* ov = repaintable.getOwnedOverlay()) {
                cairo_save(cr.get());
                const Range& rg = repaintable.lastDirtyRange;
                cairo_rectangle(cr.get(), rg.getX(), rg.getY(), rg.getWidth(), rg.getHeight());
                cairo_clip(cr.get());
                if (useClippedBgRedraw) {
                    const auto tb0 = std::chrono::steady_clock::now();
                    bgView.draw(cr.get());
                    const auto tb1 = std::chrono::steady_clock::now();
                    bgSumMs += std::chrono::duration<double, std::milli>(tb1 - tb0).count();
                }
                const auto to0 = std::chrono::steady_clock::now();
                ov->draw(cr.get());
                const auto to1 = std::chrono::steady_clock::now();
                overlaySumMs += std::chrono::duration<double, std::milli>(to1 - to0).count();
                cairo_restore(cr.get());
            }
        }
        const auto t2 = std::chrono::steady_clock::now();
        const double dtMs = std::chrono::duration<double, std::milli>(t2 - t0).count();
        motionSumMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
        samplesMs.push_back(dtMs);
    }
    std::cout << "[PerfBreakdown bg=" << (useClippedBgRedraw ? "chalk" : "plain")
              << "] motionAvg=" << (motionSumMs / NUM_EVENTS)
              << "ms overlayAvg=" << (overlaySumMs / NUM_EVENTS)
              << "ms bgAvg=" << (bgSumMs / NUM_EVENTS) << "ms\n";

    EXPECT_EQ(srb::view::PlainBackgroundView::getScaledCacheBytes(), cacheBytesAfterWarmup);

    PositionInputData up{};
    up.x = (40.0 + NUM_EVENTS * 0.45) * zoom;
    up.y = (120.0 + NUM_EVENTS * 0.25) * zoom;
    up.pressure = 0.5;
    up.timestamp = 5000;
    up.state = static_cast<GdkModifierType>(0);
    handler.onButtonReleaseEvent(up, zoom);

    EXPECT_GT(page->getSelectedLayer()->getElementsView().size(), 0U);

    std::sort(samplesMs.begin(), samplesMs.end());
    const double sumMs = std::accumulate(samplesMs.begin(), samplesMs.end(), 0.0);
    LatencyStats stats;
    stats.avgMs = sumMs / static_cast<double>(samplesMs.size());
    stats.p99Ms = samplesMs[static_cast<size_t>(samplesMs.size() * 99 / 100)];
    stats.maxMs = samplesMs.back();
    return stats;
}

}  // namespace

TEST(InkHotPathPerfTest, syntheticStrokeLatencyPlainAndHdChalkboard) {
    srb::view::PlainBackgroundView::clearCaches();

    const LatencyStats plainStats = runSyntheticStrokeBenchmark(Color{0xffffffU}, false);
    EXPECT_LT(plainStats.avgMs, 0.25) << "Plain page avg latency=" << plainStats.avgMs << "ms, p99=" << plainStats.p99Ms
                                      << "ms, max=" << plainStats.maxMs << "ms";
    EXPECT_LT(plainStats.p99Ms, 1.0) << "Plain page p99 latency=" << plainStats.p99Ms << "ms";

    const LatencyStats chalkStats = runSyntheticStrokeBenchmark(CHALK_GREEN_COLOR, true);
    EXPECT_LT(chalkStats.avgMs, 0.25) << "HD chalkboard avg latency=" << chalkStats.avgMs
                                      << "ms, p99=" << chalkStats.p99Ms << "ms, max=" << chalkStats.maxMs << "ms";
    EXPECT_LT(chalkStats.p99Ms, 1.0) << "HD chalkboard p99 latency=" << chalkStats.p99Ms << "ms";

    srb::view::PlainBackgroundView::clearCaches();
}

TEST(InkHotPathPerfTest, plainBackgroundScaledCacheBoundedAndVectorBypass) {
    srb::view::PlainBackgroundView::clearCaches();
    EXPECT_EQ(srb::view::PlainBackgroundView::getScaledCacheBytes(), 0U);

    const std::array<Color, 6> studioColors = {
            CHALK_GREEN_COLOR, CHALK_BLACK_COLOR, CHALK_SLATE_COLOR,
            CHALK_NAVY_COLOR,  CHALK_GRAPHITE_COLOR, CRUMPLED_PAPER_COLOR,
    };
    const std::array<double, 5> scales = {1.0, 1.5, 2.0, 3.0, 4.0};

    for (size_t i = 0; i < studioColors.size(); ++i) {
        const double scale = scales[i % scales.size()];
        const int w = static_cast<int>(std::ceil(595.0 * scale));
        const int h = static_cast<int>(std::ceil(842.0 * scale));
        CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h), srb::util::adopt);
        CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);
        cairo_scale(cr.get(), scale, scale);

        srb::view::PlainBackgroundView bg(595.0, 842.0, studioColors[i]);
        bg.draw(cr.get());

        EXPECT_LE(srb::view::PlainBackgroundView::getScaledCacheBytes(),
                  srb::view::PlainBackgroundView::MAX_SCALED_CACHE_BYTES);
    }
    EXPECT_GT(srb::view::PlainBackgroundView::getScaledCacheBytes(), 0U);

    srb::view::PlainBackgroundView::clearCaches();
    EXPECT_EQ(srb::view::PlainBackgroundView::getScaledCacheBytes(), 0U);

    // Vector PDF surface must bypass the scaled interactive screen cache
    {
        std::string pdfBytes;
        cairo_surface_t* pdfSurf = cairo_pdf_surface_create_for_stream(
                [](void* closure, const unsigned char* data, unsigned int len) -> cairo_status_t {
                    static_cast<std::string*>(closure)->append(reinterpret_cast<const char*>(data), len);
                    return CAIRO_STATUS_SUCCESS;
                },
                &pdfBytes, 595.0, 842.0);
        ASSERT_NE(pdfSurf, nullptr);
        CairoSPtr pdfCr(cairo_create(pdfSurf), srb::util::adopt);
        srb::view::PlainBackgroundView chalkBg(595.0, 842.0, CHALK_GREEN_COLOR);
        chalkBg.draw(pdfCr.get());
        cairo_surface_finish(pdfSurf);
        cairo_surface_destroy(pdfSurf);

        EXPECT_FALSE(pdfBytes.empty());
        EXPECT_EQ(srb::view::PlainBackgroundView::getScaledCacheBytes(), 0U);
    }

    // Vector SVG surface must also bypass the scaled interactive screen cache
    {
        std::string svgBytes;
        cairo_surface_t* svgSurf = cairo_svg_surface_create_for_stream(
                [](void* closure, const unsigned char* data, unsigned int len) -> cairo_status_t {
                    static_cast<std::string*>(closure)->append(reinterpret_cast<const char*>(data), len);
                    return CAIRO_STATUS_SUCCESS;
                },
                &svgBytes, 595.0, 842.0);
        ASSERT_NE(svgSurf, nullptr);
        CairoSPtr svgCr(cairo_create(svgSurf), srb::util::adopt);
        srb::view::PlainBackgroundView chalkBg(595.0, 842.0, CHALK_NAVY_COLOR);
        chalkBg.draw(svgCr.get());
        cairo_surface_finish(svgSurf);
        cairo_surface_destroy(svgSurf);

        EXPECT_FALSE(svgBytes.empty());
        EXPECT_EQ(srb::view::PlainBackgroundView::getScaledCacheBytes(), 0U);
    }

    srb::view::PlainBackgroundView::clearCaches();
}

TEST(InkHotPathPerfTest, splineSegmentToPointVectorMatchesListAndStabilizersRunCleanly) {
    const SplineSegment seg(Point(0.0, 0.0, 0.2), Point(35.0, 90.0, 0.45), Point(75.0, -55.0, 0.75),
                            Point(120.0, 30.0, 0.95));

    for (bool usePressure: {false, true}) {
        const auto listPts = seg.toPointSequence(usePressure);
        const auto vecPts = seg.toPointVector(usePressure);
        ASSERT_EQ(vecPts.size(), listPts.size());
        auto listIt = listPts.begin();
        for (size_t i = 0; i < vecPts.size(); ++i, ++listIt) {
            EXPECT_DOUBLE_EQ(vecPts[i].x, listIt->x);
            EXPECT_DOUBLE_EQ(vecPts[i].y, listIt->y);
            EXPECT_DOUBLE_EQ(vecPts[i].z, listIt->z);
        }
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    Settings* settings = control.getSettings();
    settings->setStabilizerFinalizeStroke(true);
    settings->setStabilizerBuffersize(4);
    settings->setStabilizerDeadzoneRadius(1.5);
    settings->setStabilizerCuspDetection(true);
    settings->setStabilizerDrag(0.4);
    settings->setStabilizerMass(5.0);
    settings->setStabilizerSigma(1.2);

    const std::array<std::pair<StrokeStabilizer::AveragingMethod, StrokeStabilizer::Preprocessor>, 5> combos = {{
            {StrokeStabilizer::AveragingMethod::ARITHMETIC, StrokeStabilizer::Preprocessor::NONE},
            {StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN, StrokeStabilizer::Preprocessor::NONE},
            {StrokeStabilizer::AveragingMethod::NONE, StrokeStabilizer::Preprocessor::DEADZONE},
            {StrokeStabilizer::AveragingMethod::NONE, StrokeStabilizer::Preprocessor::INERTIA},
            {StrokeStabilizer::AveragingMethod::ARITHMETIC, StrokeStabilizer::Preprocessor::DEADZONE},
    }};

    for (const auto& [avg, prep]: combos) {
        settings->setStabilizerAveragingMethod(avg);
        settings->setStabilizerPreprocessor(prep);

        auto page = std::make_shared<SrbPage>(595.0, 842.0);
        StrokeHandler handler(&control, page);

        PositionInputData down{};
        down.x = 20.0;
        down.y = 20.0;
        down.pressure = 0.6;
        down.timestamp = 10;
        down.state = static_cast<GdkModifierType>(0);
        handler.onButtonPressEvent(down, 1.0);

        for (int i = 1; i <= 200; ++i) {
            PositionInputData ev{};
            ev.x = 20.0 + static_cast<double>(i) * 1.5;
            ev.y = 20.0 + std::sin(static_cast<double>(i) * 0.1) * 20.0;
            ev.pressure = 0.5;
            ev.timestamp = static_cast<guint32>(10 + i * 5);
            ev.state = static_cast<GdkModifierType>(0);
            handler.onMotionNotifyEvent(ev, 1.0);
        }

        PositionInputData up{};
        up.x = 320.0;
        up.y = 20.0;
        up.pressure = 0.5;
        up.timestamp = 1500;
        up.state = static_cast<GdkModifierType>(0);
        handler.onButtonReleaseEvent(up, 1.0);

        const auto& elems = page->getSelectedLayer()->getElementsView();
        ASSERT_EQ(elems.size(), 1U);
        const auto* stroke = dynamic_cast<const Stroke*>(elems.front());
        ASSERT_NE(stroke, nullptr);
        EXPECT_GE(stroke->getPointCount(), 2U);
    }
}

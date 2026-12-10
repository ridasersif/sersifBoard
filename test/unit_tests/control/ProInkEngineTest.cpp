/*
 * Sersif Board
 *
 * Unit tests for Pro Ink Engine (R2):
 * - One-Euro adaptive smoothing + endpoint flush
 * - Non-destructive predictive ink tail
 * - Calligraphy entry/exit tapering + ShapeRecognizer precedence
 * - Stylus tilt propagation & width modulation + Point layout & .srb/.xopp round-trip
 *
 * @license GNU GPLv2 or later
 */

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <system_error>
#include <vector>

#include <cairo.h>
#include <config-test.h>
#include <gtest/gtest.h>

#include "control/Control.h"
#include "control/ToolEnums.h"
#include "control/ToolHandler.h"
#include "control/settings/Settings.h"
#include "control/srbfile/LoadHandler.h"
#include "control/srbfile/SaveHandler.h"
#include "control/tools/ProInkEngine.h"
#include "control/tools/StrokeHandler.h"
#include "control/tools/StrokeStabilizerEnum.h"
#include "gui/GladeSearchpath.h"
#include "gui/inputdevices/PositionInputData.h"
#include "model/Document.h"
#include "model/Layer.h"
#include "model/LineStyle.h"
#include "model/Point.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/Range.h"
#include "util/Rectangle.h"
#include "util/raii/CairoWrappers.h"
#include "view/Repaintable.h"
#include "view/overlays/OverlayView.h"
#include "view/overlays/StrokeToolView.h"

#include "filesystem.h"

namespace {

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tmpDir = Util::getTmpDirSubfolder("pro_ink_engine_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        gladePath.addSearchDirectory(tmpDir);
    }
    return gladePath;
}

class MockInkRepaintable final: public srb::view::Repaintable {
public:
    MockInkRepaintable(double zoom, double width, double height, ZoomControl* zoomCtrl):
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
        if (rg.isValid()) {
            this->dirtyUnion = this->dirtyUnion.isValid() ? this->dirtyUnion.unite(rg) : rg;
            this->lastDirtyRange = rg;
            ++this->dirtyCount;
        }
    }

    void drawAndDeleteToolView(srb::view::ToolView* view, const Range& rg) override {
        if (view && this->finalSurface) {
            srb::util::CairoSPtr cr(cairo_create(this->finalSurface.get()), srb::util::adopt);
            cairo_scale(cr.get(), this->zoom, this->zoom);
            view->drawWithoutDrawingAids(cr.get());
        }
        if (rg.isValid()) {
            this->finalDirtyRange = rg;
        }
        this->ownedOverlay.reset();
    }

    void deleteOverlayView(srb::view::OverlayView*, const Range&) override { this->ownedOverlay.reset(); }
    cairo_operator_t getHighlighterOperator() const override { return CAIRO_OPERATOR_MULTIPLY; }

    void setOwnedOverlay(std::unique_ptr<srb::view::OverlayView> ov) { this->ownedOverlay = std::move(ov); }
    srb::view::OverlayView* getOwnedOverlay() const { return this->ownedOverlay.get(); }

    double zoom = 1.0;
    double width = 595.0;
    double height = 842.0;
    ZoomControl* zoomCtrl = nullptr;
    mutable Range lastDirtyRange;
    mutable Range dirtyUnion;
    mutable Range finalDirtyRange;
    mutable size_t dirtyCount = 0;
    srb::util::CairoSurfaceSPtr finalSurface{
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 850), srb::util::adopt};
    std::unique_ptr<srb::view::OverlayView> ownedOverlay;
};

struct TempFileGuard {
    fs::path path;
    ~TempFileGuard() {
        std::error_code ec;
        fs::remove(this->path, ec);
    }
};

void configureCleanPen(Control& control) {
    Settings* settings = control.getSettings();
    settings->setStabilizerAveragingMethod(StrokeStabilizer::AveragingMethod::NONE);
    settings->setStabilizerPreprocessor(StrokeStabilizer::Preprocessor::NONE);
    settings->setProInkSmoothingEnabled(true);
    settings->setPredictiveInkEnabled(false);
    settings->setCalligraphyTaperEnabled(false);
    settings->setTiltSensitivityEnabled(false);

    ToolHandler* th = control.getToolHandler();
    th->selectTool(TOOL_PEN);
    th->setDrawingType(DRAWING_TYPE_DEFAULT);
    th->setPenFillEnabled(false);
    th->setLineStyle(LineStyle());
    th->setPenSize(TOOL_SIZE_MEDIUM);
}

class SpyStrokeToolView final: public srb::view::StrokeToolView {
public:
    using StrokeToolView::StrokeToolView;

    void on(PredictedPathRequest req, const PredictedTail& tail) override {
        this->lastPredictedCount = tail.count;
        ++this->predictedCalls;
        StrokeToolView::on(req, tail);
    }

    size_t lastPredictedCount = 0;
    size_t predictedCalls = 0;
};

}  // namespace

TEST(ProInkEngineTest, OneEuroSmoothingReducesJitterAndPreservesEndpoints) {
    // 1. Direct OneEuroFilter test on jittered horizontal line (high-frequency jitter around y = 100)
    ProInkEngine::OneEuroFilter filter;
    filter.reset(10.0, 100.0, 0.5, 0);

    double rawDeviationSum = 0.0;
    double smoothDeviationSum = 0.0;
    constexpr int steps = 80;
    for (int i = 1; i <= steps; ++i) {
        const double x = 10.0 + static_cast<double>(i) * 1.0;
        const double jitter = (i % 2 == 0 ? 3.5 : -3.5);
        const double yRaw = 100.0 + jitter;
        const Point smoothed = filter.filter(x, yRaw, 0.5, static_cast<uint32_t>(i * 8));
        rawDeviationSum += std::abs(yRaw - 100.0);
        smoothDeviationSum += std::abs(smoothed.y - 100.0);
    }
    EXPECT_LT(smoothDeviationSum, rawDeviationSum * 0.45);

    // 2. End-to-end StrokeHandler test with Pro Ink smoothing enabled: endpoint reaches target on finalizeStroke
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    control.getSettings()->setProInkSmoothingEnabled(true);

    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    StrokeHandler handler(&control, page);

    constexpr double targetX = 240.0;
    constexpr double targetY = 180.0;

    PositionInputData down{};
    down.x = 20.0;
    down.y = 180.0;
    down.pressure = 0.6;
    down.timestamp = 10;
    handler.onButtonPressEvent(down, 1.0);

    for (int i = 1; i < 40; ++i) {
        PositionInputData ev{};
        ev.x = 20.0 + (targetX - 20.0) * (static_cast<double>(i) / 40.0);
        ev.y = 180.0 + ((i % 2 == 0) ? 2.5 : -2.5);
        ev.pressure = 0.6;
        ev.timestamp = static_cast<guint32>(10 + i * 8);
        handler.onMotionNotifyEvent(ev, 1.0);
    }

    PositionInputData finalMotion{};
    finalMotion.x = targetX;
    finalMotion.y = targetY;
    finalMotion.pressure = 0.6;
    finalMotion.timestamp = 10 + 40 * 8;
    handler.onMotionNotifyEvent(finalMotion, 1.0);

    PositionInputData up{};
    up.x = targetX;
    up.y = targetY;
    up.pressure = 0.6;
    up.timestamp = 10 + 41 * 8;
    handler.onButtonReleaseEvent(up, 1.0);

    const auto& elems = page->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elems.size(), 1U);
    const auto* committed = dynamic_cast<const Stroke*>(elems.front());
    ASSERT_NE(committed, nullptr);
    ASSERT_GE(committed->getPointCount(), 3U);

    const auto& pts = committed->getPointVector();
    EXPECT_NEAR(pts.front().x, 20.0, 0.5);
    EXPECT_NEAR(pts.front().y, 180.0, 0.5);
    EXPECT_NEAR(pts.back().x, targetX, 0.5);
    EXPECT_NEAR(pts.back().y, targetY, 0.5);
}

TEST(ProInkEngineTest, PredictiveTailIsBoundedAndNonDestructive) {
    // 1. Direct predictTail contract
    const Point pPrev(100.0, 100.0, 1.2);
    const Point pCurr(140.0, 100.0, 1.2);  // very fast motion (40 units in 4 ms) -> must clamp to 16.0 / zoom
    constexpr double zoom = 2.0;
    const auto tail = ProInkEngine::predictTail(pPrev, pCurr, 0.004, zoom, true);
    EXPECT_GE(tail.count, 2U);
    EXPECT_LE(tail.count, 3U);

    const double maxLookahead = 16.0 / zoom;
    for (size_t i = 0; i < tail.count; ++i) {
        EXPECT_GT(tail.pts[i].x, pCurr.x);
        EXPECT_NEAR(tail.pts[i].y, pCurr.y, 1e-6);
        EXPECT_GT(tail.pts[i].z, 0.0);
        EXPECT_LE(tail.pts[i].z, pCurr.z);
        EXPECT_LE(pCurr.lineLengthTo(tail.pts[i]), maxLookahead + 1e-6);
    }

    // Stationary input produces empty tail
    const auto emptyTail = ProInkEngine::predictTail(pCurr, pCurr, 0.004, zoom, true);
    EXPECT_EQ(emptyTail.count, 0U);

    // 2. Full StrokeHandler + StrokeToolView test: predicted points are NEVER committed to Stroke::points
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    control.getSettings()->setProInkSmoothingEnabled(false);
    control.getSettings()->setPredictiveInkEnabled(true);

    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    MockInkRepaintable repaintable(1.0, 595.0, 842.0, control.getZoomControl());
    srb::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 850), srb::util::adopt);
    srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);

    StrokeHandler handler(&control, page);

    PositionInputData down{};
    down.x = 50.0;
    down.y = 100.0;
    down.pressure = 0.7;
    down.timestamp = 100;
    handler.onButtonPressEvent(down, 1.0);

    repaintable.setOwnedOverlay(handler.createView(&repaintable));
    ASSERT_NE(repaintable.getOwnedOverlay(), nullptr);
    repaintable.getOwnedOverlay()->draw(cr.get());

    constexpr double finalRawX = 170.0;
    for (int i = 1; i <= 10; ++i) {
        PositionInputData ev{};
        ev.x = 50.0 + static_cast<double>(i) * 12.0;
        ev.y = 100.0;
        ev.pressure = 0.7;
        ev.timestamp = static_cast<guint32>(100 + i * 8);
        handler.onMotionNotifyEvent(ev, 1.0);
        if (auto* ov = repaintable.getOwnedOverlay()) {
            ov->draw(cr.get());
        }
    }

    PositionInputData up{};
    up.x = finalRawX;
    up.y = 100.0;
    up.pressure = 0.7;
    up.timestamp = 190;
    handler.onButtonReleaseEvent(up, 1.0);

    EXPECT_EQ(repaintable.getOwnedOverlay(), nullptr);
    const auto& elems = page->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elems.size(), 1U);
    const auto* committed = dynamic_cast<const Stroke*>(elems.front());
    ASSERT_NE(committed, nullptr);

    const auto& pts = committed->getPointVector();
    ASSERT_EQ(pts.size(), 11U);
    EXPECT_DOUBLE_EQ(pts.back().x, finalRawX);
    for (const auto& pt: pts) {
        EXPECT_LE(pt.x, finalRawX + 1e-6);
    }
}

TEST(ProInkEngineTest, CalligraphyTaperEntryAndExitStayPositive) {
    // 1. Non-pressure pen stroke gets tapered smoothly with positive z everywhere
    Stroke penStroke;
    penStroke.setToolType(StrokeTool::PEN);
    constexpr double baseWidth = 2.5;
    penStroke.setWidth(baseWidth);
    for (int i = 0; i <= 30; ++i) {
        penStroke.addPoint(Point(10.0 + static_cast<double>(i) * 4.0, 80.0));
    }
    EXPECT_FALSE(penStroke.hasPressure());
    ASSERT_TRUE(ProInkEngine::applyCalligraphyTaper(penStroke, baseWidth));
    EXPECT_TRUE(penStroke.hasPressure());

    const auto& pts = penStroke.getPointVector();
    const double minAllowedZ = std::max(0.15, 0.12 * baseWidth);
    for (const auto& p: pts) {
        EXPECT_GT(p.z, 0.0);
        EXPECT_GE(p.z, minAllowedZ - 1e-9);
    }
    const double midZ = pts[pts.size() / 2].z;
    EXPECT_LT(pts.front().z, midZ);
    EXPECT_LT(pts.back().z, midZ);
    EXPECT_NEAR(midZ, baseWidth, 1e-6);

    // 2. Single-dot and short Arabic-letter strokes are skipped cleanly (never cut off)
    Stroke dotStroke;
    dotStroke.setToolType(StrokeTool::PEN);
    dotStroke.setWidth(baseWidth);
    dotStroke.addPoint(Point(10.0, 10.0, baseWidth));
    dotStroke.addPoint(Point(10.0, 10.0, baseWidth));
    EXPECT_FALSE(ProInkEngine::applyCalligraphyTaper(dotStroke, baseWidth));

    Stroke shortLetterStroke;
    shortLetterStroke.setToolType(StrokeTool::PEN);
    shortLetterStroke.setWidth(1.41);
    for (int i = 0; i < 8; ++i) {
        const double angle = (static_cast<double>(i) / 7.0) * 6.2831853;
        shortLetterStroke.addPoint(Point(50.0 + 3.0 * std::cos(angle), 50.0 + 3.0 * std::sin(angle)));
    }
    EXPECT_FALSE(ProInkEngine::applyCalligraphyTaper(shortLetterStroke, 1.41));
    EXPECT_FALSE(shortLetterStroke.hasPressure());

    // 3. Non-pen tools (Highlighter / Eraser) are skipped cleanly
    Stroke highlighterStroke;
    highlighterStroke.setToolType(StrokeTool::HIGHLIGHTER);
    highlighterStroke.setWidth(10.0);
    for (int i = 0; i <= 10; ++i) {
        highlighterStroke.addPoint(Point(10.0 + static_cast<double>(i) * 5.0, 40.0));
    }
    EXPECT_FALSE(ProInkEngine::applyCalligraphyTaper(highlighterStroke, 10.0));
    EXPECT_FALSE(highlighterStroke.hasPressure());

    // 4. ShapeRecognizer precedence: recognized rectangle must NOT be calligraphy-tapered
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    control.getSettings()->setProInkSmoothingEnabled(false);
    control.getSettings()->setCalligraphyTaperEnabled(true);
    control.getSettings()->setStrokeRecognizerMinSize(50.0);
    control.getToolHandler()->setDrawingType(DRAWING_TYPE_SHAPE_RECOGNIZER);

    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    StrokeHandler handler(&control, page);

    // Draw a crisp closed square (recognized by ShapeRecognizer)
    const std::array<std::pair<double, double>, 5> squareCorners = {{
            {100.0, 100.0},
            {220.0, 100.0},
            {220.0, 220.0},
            {100.0, 220.0},
            {100.0, 100.0},
    }};
    PositionInputData down{};
    down.x = squareCorners[0].first;
    down.y = squareCorners[0].second;
    down.pressure = Point::NO_PRESSURE;
    down.timestamp = 1;
    handler.onButtonPressEvent(down, 1.0);

    uint32_t ts = 10;
    for (size_t seg = 0; seg < 4; ++seg) {
        const auto [x0, y0] = squareCorners[seg];
        const auto [x1, y1] = squareCorners[seg + 1];
        for (int k = 1; k <= 12; ++k) {
            const double t = static_cast<double>(k) / 12.0;
            PositionInputData ev{};
            ev.x = x0 + (x1 - x0) * t;
            ev.y = y0 + (y1 - y0) * t;
            ev.pressure = Point::NO_PRESSURE;
            ev.timestamp = ts;
            ts += 10;
            handler.onMotionNotifyEvent(ev, 1.0);
        }
    }

    PositionInputData up{};
    up.x = squareCorners[0].first;
    up.y = squareCorners[0].second;
    up.pressure = Point::NO_PRESSURE;
    up.timestamp = ts;
    handler.onButtonReleaseEvent(up, 1.0);

    const auto& elems = page->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elems.size(), 1U);
    const auto* recognized = dynamic_cast<const Stroke*>(elems.front());
    ASSERT_NE(recognized, nullptr);
    // ShapeRecognizer emits a 5-point crisp polygon without pressure taper when pressure was absent
    EXPECT_EQ(recognized->getPointCount(), 5U);
    EXPECT_FALSE(recognized->hasPressure());
}

TEST(ProInkEngineTest, TiltModulatesWidthAndPreservesPointLayout) {
    static_assert(sizeof(Point) == 24, "Point binary layout must remain {x, y, z} (24 bytes)");

    // 1. Direct computeTiltWidthFactor checks
    EXPECT_DOUBLE_EQ(ProInkEngine::computeTiltWidthFactor(0.8, 0.0, 1.0, 0.0, false), 1.0);
    EXPECT_DOUBLE_EQ(ProInkEngine::computeTiltWidthFactor(0.0, 0.0, 1.0, 0.0, true), 1.0);

    const double lowTilt = ProInkEngine::computeTiltWidthFactor(0.2, 0.0, 0.0, 1.0, true);
    const double midTilt = ProInkEngine::computeTiltWidthFactor(0.5, 0.0, 0.0, 1.0, true);
    const double highTilt = ProInkEngine::computeTiltWidthFactor(0.9, 0.0, 0.0, 1.0, true);
    EXPECT_GT(lowTilt, 1.0);
    EXPECT_LT(lowTilt, midTilt);
    EXPECT_LT(midTilt, highTilt);

    // Directional chisel effect: stroke perpendicular to tilt vector is wider than parallel
    const double parallel = ProInkEngine::computeTiltWidthFactor(0.8, 0.0, 1.0, 0.0, true);
    const double perpendicular = ProInkEngine::computeTiltWidthFactor(0.8, 0.0, 0.0, 1.0, true);
    EXPECT_GT(perpendicular, parallel);

    // 2. StrokeHandler with hasTilt = true modulates point pressures and round-trips cleanly via .srb/.xopp
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    control.getSettings()->setProInkSmoothingEnabled(false);

    auto runStroke = [&](bool enableTilt) -> std::vector<Point> {
        control.getSettings()->setTiltSensitivityEnabled(enableTilt);
        auto page = std::make_shared<SrbPage>(595.0, 842.0);
        StrokeHandler handler(&control, page);

        PositionInputData down{};
        down.x = 50.0;
        down.y = 50.0;
        down.pressure = 0.5;
        down.tiltX = 0.85;
        down.tiltY = 0.0;
        down.hasTilt = true;
        down.timestamp = 1;
        handler.onButtonPressEvent(down, 1.0);

        for (int i = 1; i <= 8; ++i) {
            PositionInputData ev{};
            ev.x = 50.0;
            ev.y = 50.0 + static_cast<double>(i) * 10.0;  // perpendicular to tiltX -> max boost
            ev.pressure = 0.5;
            ev.tiltX = 0.85;
            ev.tiltY = 0.0;
            ev.hasTilt = true;
            ev.timestamp = static_cast<guint32>(1 + i * 10);
            handler.onMotionNotifyEvent(ev, 1.0);
        }

        PositionInputData up{};
        up.x = 50.0;
        up.y = 130.0;
        up.pressure = 0.5;
        up.tiltX = 0.85;
        up.tiltY = 0.0;
        up.hasTilt = true;
        up.timestamp = 100;
        handler.onButtonReleaseEvent(up, 1.0);

        const auto& elems = page->getSelectedLayer()->getElementsView();
        EXPECT_EQ(elems.size(), 1U);
        const auto* stroke = dynamic_cast<const Stroke*>(elems.front());
        EXPECT_NE(stroke, nullptr);
        return stroke ? stroke->getPointVector() : std::vector<Point>{};
    };

    const auto noTiltPts = runStroke(false);
    const auto tiltedPts = runStroke(true);
    ASSERT_EQ(noTiltPts.size(), tiltedPts.size());
    ASSERT_GE(tiltedPts.size(), 5U);
    for (size_t i = 0; i < tiltedPts.size(); ++i) {
        EXPECT_GT(tiltedPts[i].z, noTiltPts[i].z);
    }

    // 3. Round-trip the tilted stroke through .srb and .xopp
    Document doc(nullptr);
    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    auto savedStroke = std::make_unique<Stroke>();
    savedStroke->setToolType(StrokeTool::PEN);
    savedStroke->setWidth(1.5);
    savedStroke->setColor(Color{0x0f172aU});
    savedStroke->setPointVector(tiltedPts);
    page->getSelectedLayer()->addElement(std::move(savedStroke));
    doc.addPage(page);

    const fs::path tmpDir = Util::getTmpDirSubfolder("pro_ink_roundtrip");
    const fs::path srbPath = tmpDir / "tilted_stroke.srb";
    const fs::path xoppPath = tmpDir / "tilted_stroke.xopp";
    TempFileGuard guardSrb{srbPath};
    TempFileGuard guardXopp{xoppPath};

    for (const auto& outPath: {srbPath, xoppPath}) {
        SaveHandler saver;
        saver.prepareSave(&doc, outPath);
        saver.saveTo(outPath);
        ASSERT_TRUE(saver.getErrorMessage().empty()) << saver.getErrorMessage();

        auto reloaded = LoadHandler{}.loadDocument(outPath);
        ASSERT_NE(reloaded, nullptr);
        ASSERT_EQ(reloaded->getPageCount(), 1U);
        const auto& reloadedElems = reloaded->getPage(0)->getLayersView().front()->getElementsView();
        ASSERT_EQ(reloadedElems.size(), 1U);
        const auto* reloadedStroke = dynamic_cast<const Stroke*>(reloadedElems.front());
        ASSERT_NE(reloadedStroke, nullptr);
        ASSERT_EQ(reloadedStroke->getPointCount(), tiltedPts.size());
        for (size_t i = 0; i < tiltedPts.size(); ++i) {
            EXPECT_NEAR(reloadedStroke->getPoint(i).x, tiltedPts[i].x, 1e-4);
            EXPECT_NEAR(reloadedStroke->getPoint(i).y, tiltedPts[i].y, 1e-4);
            if (i + 1 < tiltedPts.size()) {
                EXPECT_NEAR(reloadedStroke->getPoint(i).z, tiltedPts[i].z, 1e-4);
            } else {
                // .srb/.xopp XML stores N-1 segment widths; the terminal point carries NO_PRESSURE on reload
                EXPECT_DOUBLE_EQ(reloadedStroke->getPoint(i).z, Point::NO_PRESSURE);
            }
        }
    }
}

TEST(ProInkEngineTest, HandlesZeroZoomDuplicateTimestampsNaNAndTapStroke) {
    const double nanVal = std::numeric_limits<double>::quiet_NaN();
    const double infVal = std::numeric_limits<double>::infinity();

    // 1. Direct ProInkEngine guards for NaN/Inf, zoom <= 0, dt <= 0, duplicate timestamps, and thin taper
    EXPECT_DOUBLE_EQ(ProInkEngine::computeTiltWidthFactor(nanVal, 0.5, 1.0, 0.0, true), 1.0);
    EXPECT_DOUBLE_EQ(ProInkEngine::computeTiltWidthFactor(0.5, infVal, 1.0, 0.0, true), 1.0);
    EXPECT_GT(ProInkEngine::computeTiltWidthFactor(0.5, 0.0, nanVal, infVal, true), 1.0);

    const Point pPrev(10.0, 20.0, 0.08);
    const Point pCurr(30.0, 20.0, 0.08);
    EXPECT_EQ(ProInkEngine::predictTail(pPrev, pCurr, 0.008, 0.0, true).count, 0U);
    EXPECT_EQ(ProInkEngine::predictTail(pPrev, pCurr, 0.008, -1.5, true).count, 0U);
    EXPECT_EQ(ProInkEngine::predictTail(pPrev, pCurr, 0.0, 1.0, true).count, 0U);
    EXPECT_EQ(ProInkEngine::predictTail(pPrev, pCurr, nanVal, 1.0, true).count, 0U);
    EXPECT_EQ(ProInkEngine::predictTail(Point(nanVal, 20.0), pCurr, 0.008, 1.0, true).count, 0U);

    // Light tip pressure must not widen above pCurr.z
    const auto lightTail = ProInkEngine::predictTail(pPrev, pCurr, 0.008, 1.0, true);
    ASSERT_GE(lightTail.count, 2U);
    for (size_t i = 0; i < lightTail.count; ++i) {
        EXPECT_GT(lightTail.pts[i].z, 0.0);
        EXPECT_LE(lightTail.pts[i].z, pCurr.z + 1e-9);
    }

    // OneEuroFilter handles NaN/Inf and duplicate timestamps without state corruption
    ProInkEngine::OneEuroFilter filter;
    filter.reset(nanVal, 10.0, 0.5, 0);
    EXPECT_FALSE(filter.isInitialized());
    filter.reset(10.0, 10.0, 0.5, 100);
    EXPECT_TRUE(filter.isInitialized());
    const Point nanFiltered = filter.filter(nanVal, 20.0, infVal, 108);
    EXPECT_TRUE(std::isfinite(nanFiltered.x));
    EXPECT_TRUE(std::isfinite(nanFiltered.y));
    const Point dupTs1 = filter.filter(20.0, 15.0, 0.6, 108);
    const Point dupTs2 = filter.filter(30.0, 20.0, 0.6, 108);
    EXPECT_TRUE(std::isfinite(dupTs1.x) && std::isfinite(dupTs2.x));

    // Thin stroke (baseWidth < 1.25) taper must never thicken tips beyond baseWidth
    Stroke thinStroke;
    thinStroke.setToolType(StrokeTool::PEN);
    constexpr double thinWidth = 0.5;
    thinStroke.setWidth(thinWidth);
    for (int i = 0; i < 10; ++i) {
        thinStroke.addPoint(Point(10.0 + static_cast<double>(i) * 5.0, 50.0));
    }
    ASSERT_TRUE(ProInkEngine::applyCalligraphyTaper(thinStroke, thinWidth));
    for (const auto& pt: thinStroke.getPointVector()) {
        EXPECT_GT(pt.z, 0.0);
        EXPECT_LE(pt.z, thinWidth + 1e-9);
    }
    EXPECT_FALSE(ProInkEngine::applyCalligraphyTaper(thinStroke, 0.0));
    EXPECT_FALSE(ProInkEngine::applyCalligraphyTaper(thinStroke, nanVal));

    // 2. Stationary pause clears PREDICTED_PATH_REQUEST instead of freezing stale tail
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    control.getSettings()->setProInkSmoothingEnabled(false);
    control.getSettings()->setPredictiveInkEnabled(true);

    {
        auto page = std::make_shared<SrbPage>(595.0, 842.0);
        MockInkRepaintable repaintable(1.0, 595.0, 842.0, control.getZoomControl());
        StrokeHandler handler(&control, page);

        PositionInputData down{};
        down.x = 50.0;
        down.y = 50.0;
        down.pressure = 0.6;
        down.timestamp = 10;
        handler.onButtonPressEvent(down, 1.0);

        auto spy = std::make_unique<SpyStrokeToolView>(&handler, *handler.getStroke(), &repaintable);
        SpyStrokeToolView* spyPtr = spy.get();
        repaintable.setOwnedOverlay(std::move(spy));

        PositionInputData move1{};
        move1.x = 80.0;
        move1.y = 50.0;
        move1.pressure = 0.6;
        move1.timestamp = 18;
        handler.onMotionNotifyEvent(move1, 1.0);
        EXPECT_GE(spyPtr->lastPredictedCount, 2U);

        // Stationary pause at identical coordinates must clear predictive tail immediately
        PositionInputData pause{};
        pause.x = 80.0;
        pause.y = 50.0;
        pause.pressure = 0.6;
        pause.timestamp = 26;
        handler.onMotionNotifyEvent(pause, 1.0);
        EXPECT_EQ(spyPtr->lastPredictedCount, 0U);

        PositionInputData up{};
        up.x = 80.0;
        up.y = 50.0;
        up.pressure = 0.6;
        up.timestamp = 40;
        handler.onButtonReleaseEvent(up, 1.0);
    }

    // 3. Single-point tap strokes with pressure = 0.0, -0.2, and NO_PRESSURE must not assert or crash
    for (const double tapPressure: {0.0, -0.2, Point::NO_PRESSURE}) {
        auto page = std::make_shared<SrbPage>(595.0, 842.0);
        MockInkRepaintable repaintable(1.0, 595.0, 842.0, control.getZoomControl());
        StrokeHandler handler(&control, page);

        PositionInputData down{};
        down.x = 120.0;
        down.y = 120.0;
        down.pressure = tapPressure;
        down.timestamp = 10;
        handler.onButtonPressEvent(down, 1.0);
        repaintable.setOwnedOverlay(handler.createView(&repaintable));

        PositionInputData up{};
        up.x = 120.0;
        up.y = 120.0;
        up.pressure = tapPressure;
        up.timestamp = 30;
        handler.onButtonReleaseEvent(up, 1.0);

        const auto& elems = page->getSelectedLayer()->getElementsView();
        ASSERT_EQ(elems.size(), 1U);
        const auto* committed = dynamic_cast<const Stroke*>(elems.front());
        ASSERT_NE(committed, nullptr);
        EXPECT_EQ(committed->getPointCount(), 2U);
    }
}

TEST(ProInkEngineTest, HighlighterSkipsPredictiveInkAndTaperAndTilt) {
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    configureCleanPen(control);
    Settings* settings = control.getSettings();
    settings->setProInkSmoothingEnabled(true);
    settings->setPredictiveInkEnabled(true);
    settings->setCalligraphyTaperEnabled(true);
    settings->setTiltSensitivityEnabled(true);

    ToolHandler* th = control.getToolHandler();
    th->selectTool(TOOL_HIGHLIGHTER);
    th->setDrawingType(DRAWING_TYPE_DEFAULT);
    th->setHighlighterFillEnabled(false);

    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    MockInkRepaintable repaintable(1.0, 595.0, 842.0, control.getZoomControl());
    StrokeHandler handler(&control, page);

    PositionInputData down{};
    down.x = 40.0;
    down.y = 120.0;
    down.pressure = 0.6;
    down.tiltX = 0.9;
    down.tiltY = 0.0;
    down.hasTilt = true;
    down.timestamp = 10;
    handler.onButtonPressEvent(down, 1.0);

    auto spy = std::make_unique<SpyStrokeToolView>(&handler, *handler.getStroke(), &repaintable);
    SpyStrokeToolView* spyPtr = spy.get();
    repaintable.setOwnedOverlay(std::move(spy));

    for (int i = 1; i <= 10; ++i) {
        PositionInputData ev{};
        ev.x = 40.0 + static_cast<double>(i) * 15.0;
        ev.y = 120.0;
        ev.pressure = 0.6;
        ev.tiltX = 0.9;
        ev.tiltY = 0.0;
        ev.hasTilt = true;
        ev.timestamp = static_cast<guint32>(10 + i * 8);
        handler.onMotionNotifyEvent(ev, 1.0);
    }

    EXPECT_EQ(spyPtr->predictedCalls, 0U);

    PositionInputData up{};
    up.x = 190.0;
    up.y = 120.0;
    up.pressure = 0.6;
    up.tiltX = 0.9;
    up.tiltY = 0.0;
    up.hasTilt = true;
    up.timestamp = 110;
    handler.onButtonReleaseEvent(up, 1.0);

    const auto& elems = page->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elems.size(), 1U);
    const auto* committed = dynamic_cast<const Stroke*>(elems.front());
    ASSERT_NE(committed, nullptr);
    EXPECT_EQ(committed->getToolType(), StrokeTool::HIGHLIGHTER);
    EXPECT_FALSE(committed->hasPressure());
}

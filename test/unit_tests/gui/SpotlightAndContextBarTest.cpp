/*
 * Sersif Board
 *
 * Unit tests for R4: SpotlightOverlay, FloatingSelectionBar positioning,
 * and EditSelection transform & lock contracts.
 *
 * @license GNU GPLv2 or later
 */

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include <cairo.h>
#include <config-test.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include "control/Control.h"
#include "control/ToolEnums.h"
#include "control/ToolHandler.h"
#include "control/settings/Settings.h"
#include "control/tools/EditSelection.h"
#include "control/tools/EraseHandler.h"
#include "control/tools/Selector.h"
#include "gui/BoardView.h"
#include "gui/FloatingSelectionBar.h"
#include "gui/GladeSearchpath.h"
#include "gui/LegacyRedrawable.h"
#include "gui/PageView.h"
#include "gui/SpotlightOverlay.h"
#include "gui/scroll/ScrollHandling.h"
#include "model/Document.h"
#include "model/DocumentChangeType.h"
#include "model/Layer.h"
#include "model/PageRef.h"
#include "model/Point.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "undo/UndoRedoHandler.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/Rectangle.h"

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

namespace {

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tmpDir = Util::getTmpDirSubfolder("spotlight_test_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        gladePath.addSearchDirectory(tmpDir);
    }
    return gladePath;
}

std::unique_ptr<Stroke> makeAsymmetricStroke() {
    auto s = std::make_unique<Stroke>();
    s->setToolType(StrokeTool::PEN);
    s->setColor(Color{0x0284c7U});
    s->setWidth(2.0);
    s->addPoint(Point(100.0, 100.0));
    s->addPoint(Point(160.0, 100.0));
    s->addPoint(Point(160.0, 140.0));
    return s;
}

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
class MockRedrawable final: public LegacyRedrawable {
public:
    void repaintArea(double, double, double, double) const override {}
    void repaintPage() const override {}
    void rerenderPage(bool = false) override {}
    void rerenderRect(double, double, double, double) override {}
    GdkRGBA getSelectionColor() override { return GdkRGBA{0.0, 0.5, 1.0, 1.0}; }
    void deleteViewBuffer() override {}
};
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

}  // namespace

TEST(SpotlightAndContextBarTest, SpotlightOverlayClampsRadiusAndComputesDirtyUnion) {
    SpotlightOverlay overlay;
    EXPECT_FALSE(overlay.isEnabled());

    overlay.setEnabled(true);
    EXPECT_TRUE(overlay.isEnabled());
    overlay.setEnabled(false);
    EXPECT_FALSE(overlay.isEnabled());
    overlay.setEnabled(true);

    // Clamp radius [60, 360]
    overlay.setRadius(10.0);
    EXPECT_DOUBLE_EQ(overlay.getRadius(), 60.0);
    overlay.setRadius(999.0);
    EXPECT_DOUBLE_EQ(overlay.getRadius(), 360.0);
    overlay.setRadius(180.0);
    EXPECT_DOUBLE_EQ(overlay.getRadius(), 180.0);

    // Clamp dim opacity [0.25, 0.92]
    overlay.setDimOpacity(0.05);
    EXPECT_DOUBLE_EQ(overlay.getDimOpacity(), 0.25);
    overlay.setDimOpacity(0.99);
    EXPECT_DOUBLE_EQ(overlay.getDimOpacity(), 0.92);
    overlay.setDimOpacity(0.80);
    EXPECT_DOUBLE_EQ(overlay.getDimOpacity(), 0.80);

    // Dirty rect covers union of previous and current circles
    const auto firstDirty = overlay.updatePointer(120.0, 120.0);
    EXPECT_GT(firstDirty.width, 0);
    EXPECT_GT(firstDirty.height, 0);

    const auto unionDirty = overlay.updatePointer(260.0, 210.0);
    EXPECT_LE(unionDirty.x, static_cast<int>(std::floor(120.0 - 180.0 - SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_LE(unionDirty.y, static_cast<int>(std::floor(120.0 - 180.0 - SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_GE(unionDirty.x + unionDirty.width,
              static_cast<int>(std::ceil(260.0 + 180.0 + SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_GE(unionDirty.y + unionDirty.height,
              static_cast<int>(std::ceil(210.0 + 180.0 + SpotlightOverlay::DIRTY_MARGIN)));

    // Render onto a Cairo image surface and verify center is transparent while outer corners are dimmed
    constexpr int W = 400;
    constexpr int H = 300;
    overlay.setRadius(80.0);
    overlay.updatePointer(200.0, 150.0);

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
    cairo_t* cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    overlay.draw(cr, W, H);

    cairo_destroy(cr);
    cairo_surface_flush(surf);

    const int stride = cairo_image_surface_get_stride(surf);
    const auto* data = cairo_image_surface_get_data(surf);
    ASSERT_NE(data, nullptr);

    auto pixelAlpha = [&](int x, int y) -> uint8_t {
        uint32_t px = 0;
        std::memcpy(&px, data + y * stride + x * 4, sizeof(px));
        return static_cast<uint8_t>((px >> 24) & 0xFFU);
    };

    EXPECT_EQ(pixelAlpha(200, 150), 0U);
    EXPECT_GT(pixelAlpha(5, 5), 0U);
    EXPECT_GT(pixelAlpha(W - 5, H - 5), 0U);

    // Initial center-circle ghost fix: draw() before any updatePointer() draws centered at (W/2, H/2),
    // and the very first updatePointer() must return the union covering BOTH that initial center circle
    // and the new pointer circle.
    SpotlightOverlay centerOverlay;
    centerOverlay.setEnabled(true);
    centerOverlay.setRadius(80.0);
    cairo_t* centerCr = cairo_create(surf);
    centerOverlay.draw(centerCr, W, H);  // initial center = (200, 150)
    cairo_destroy(centerCr);

    const auto firstMoveAfterDraw = centerOverlay.updatePointer(60.0, 50.0);
    EXPECT_LE(firstMoveAfterDraw.x, static_cast<int>(std::floor(60.0 - 80.0 - SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_LE(firstMoveAfterDraw.y, static_cast<int>(std::floor(50.0 - 80.0 - SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_GE(firstMoveAfterDraw.x + firstMoveAfterDraw.width,
              static_cast<int>(std::ceil(200.0 + 80.0 + SpotlightOverlay::DIRTY_MARGIN)));
    EXPECT_GE(firstMoveAfterDraw.y + firstMoveAfterDraw.height,
              static_cast<int>(std::ceil(150.0 + 80.0 + SpotlightOverlay::DIRTY_MARGIN)));

    cairo_surface_destroy(surf);
}

TEST(SpotlightAndContextBarTest, FloatingBarPositioningFlipsBelowNearTopEdge) {
    constexpr int BAR_W = 220;
    constexpr int BAR_H = 36;
    constexpr int VP_W = 1000;
    constexpr int VP_H = 700;

    // Normal placement: centered horizontally, 12 px above selection
    const auto abovePos =
            computeFloatingBarPosition(srb::util::Rectangle<double>{300.0, 200.0, 120.0, 80.0}, BAR_W, BAR_H, VP_W, VP_H);
    EXPECT_EQ(abovePos.x, 250);
    EXPECT_EQ(abovePos.y, 200 - BAR_H - 12);

    // Near top edge: barY = 16 - 36 - 12 = -32 < 8 -> flips below selection (16 + 80 + 12 = 108)
    const auto flippedPos =
            computeFloatingBarPosition(srb::util::Rectangle<double>{300.0, 16.0, 120.0, 80.0}, BAR_W, BAR_H, VP_W, VP_H);
    EXPECT_EQ(flippedPos.x, 250);
    EXPECT_EQ(flippedPos.y, 16 + 80 + 12);

    // Horizontal clamping near left and right edges
    const auto leftClamped =
            computeFloatingBarPosition(srb::util::Rectangle<double>{-40.0, 200.0, 60.0, 80.0}, BAR_W, BAR_H, VP_W, VP_H);
    EXPECT_EQ(leftClamped.x, 8);

    const auto rightClamped = computeFloatingBarPosition(srb::util::Rectangle<double>{920.0, 200.0, 120.0, 80.0}, BAR_W,
                                                         BAR_H, VP_W, VP_H);
    EXPECT_EQ(rightClamped.x, VP_W - BAR_W - 8);

    // Vertical bottom clamp when selection covers full viewport height
    const auto bottomClamped = computeFloatingBarPosition(srb::util::Rectangle<double>{300.0, 10.0, 120.0, 690.0}, BAR_W,
                                                          BAR_H, VP_W, VP_H);
    EXPECT_EQ(bottomClamped.y, VP_H - BAR_H - 8);
}

TEST(SpotlightAndContextBarTest, EditSelectionTransformAndLockContracts) {
    // 1. Headless lock guards on RectangularSelector::finalize & EraseHandler::erase
    GladeSearchpath gladePath = createTestGladeSearchpath();
    auto control = std::make_unique<Control>(nullptr, &gladePath);
    Document* doc = control->getDocument();
    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    doc->lock();
    doc->addPage(page);
    doc->unlock();

    Layer* layer = page->getSelectedLayer();
    ASSERT_NE(layer, nullptr);

    auto lockedStrokeOwned = makeAsymmetricStroke();
    lockedStrokeOwned->setLocked(true);
    const Stroke* lockedPtr = lockedStrokeOwned.get();

    auto unlockedStrokeOwned = makeAsymmetricStroke();
    unlockedStrokeOwned->move(200.0, 0.0);
    const Stroke* unlockedPtr = unlockedStrokeOwned.get();

    doc->lock();
    layer->addElement(std::move(lockedStrokeOwned));
    layer->addElement(std::move(unlockedStrokeOwned));
    doc->unlock();

    // RectangularSelector::finalize must skip locked elements
    {
        RectangularSelector selector(50.0, 50.0, false);
        selector.currentPos(450.0, 250.0);
        size_t selLayer = selector.finalize(page, false, doc);
        EXPECT_GT(selLayer, 0U);
        auto selectedRefs = selector.releaseElements();
        ASSERT_EQ(selectedRefs.size(), 1U);
        EXPECT_EQ(selectedRefs[0].e, unlockedPtr);
    }

    // EraseHandler::erase must skip locked strokes
    {
        MockRedrawable redrawable;
        control->getToolHandler()->selectTool(TOOL_ERASER);
        control->getToolHandler()->setEraserType(ERASER_TYPE_DELETE_STROKE);
        EraseHandler eraser(control->getUndoRedoHandler(), doc, page, control->getToolHandler(), &redrawable);
        eraser.erase(100.0, 100.0);
        eraser.finalize();
        EXPECT_NE(layer->indexOf(lockedPtr), -1);

        eraser.erase(300.0, 100.0);
        eraser.finalize();
        EXPECT_EQ(layer->indexOf(unlockedPtr), -1);
    }

    // 2. Full BoardView + EditSelection transform, duplicate, color, and lock guards
    if (gtk_init_check(nullptr, nullptr)) {
        GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
        g_object_ref_sink(sw);
        ScrollHandling scrollHandling(GTK_SCROLLED_WINDOW(sw));
        auto boardView = std::make_unique<BoardView>(sw, control.get(), &scrollHandling);
        control->fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);

        SrbPageView* pv = boardView->getViewFor(0);
        ASSERT_NE(pv, nullptr);

        // Unlock lockedPtr so we can select and transform it
        const_cast<Stroke*>(lockedPtr)->setLocked(false);
        auto selOwned = SelectionFactory::createFromElementOnActiveLayer(control.get(), page, pv, lockedPtr);
        boardView->setSelection(selOwned.release());

        EditSelection* sel = boardView->getSelection();
        ASSERT_NE(sel, nullptr);

        const auto initialBounds = sel->getSnappedBounds();
        EXPECT_NEAR(initialBounds.width, 60.0, 1e-6);
        EXPECT_NEAR(initialBounds.height, 40.0, 1e-6);

        // Chained rotate (+90 deg) + flip (horizontal) followed by undo + redo
        const auto p0BeforeChain = lockedPtr->getPoint(0);
        sel->rotateSelectionBy(M_PI_2);
        const auto rotatedBounds = sel->getSnappedBounds();
        EXPECT_NEAR(rotatedBounds.width, 40.0, 1e-4);
        EXPECT_NEAR(rotatedBounds.height, 60.0, 1e-4);

        const auto p0BeforeFlip = lockedPtr->getPoint(0);
        sel->flipSelection(true);
        const auto p0AfterFlipH = lockedPtr->getPoint(0);
        EXPECT_NE(p0BeforeFlip.x, p0AfterFlipH.x);

        // Finalize selection to layer and test Undo -> Redo round-trip of the chained transform
        boardView->clearSelection();
        UndoRedoHandler* undoHandler = control->getUndoRedoHandler();
        ASSERT_TRUE(undoHandler->canUndo());
        undoHandler->undo();  // undo flipSelection(true)
        ASSERT_TRUE(undoHandler->canUndo());
        undoHandler->undo();  // undo rotateSelectionBy(M_PI_2)
        EXPECT_NEAR(lockedPtr->getPoint(0).x, p0BeforeChain.x, 1e-5);
        EXPECT_NEAR(lockedPtr->getPoint(0).y, p0BeforeChain.y, 1e-5);

        ASSERT_TRUE(undoHandler->canRedo());
        undoHandler->redo();  // redo rotateSelectionBy(M_PI_2)
        ASSERT_TRUE(undoHandler->canRedo());
        undoHandler->redo();  // redo flipSelection(true)
        EXPECT_NEAR(lockedPtr->getPoint(0).x, p0AfterFlipH.x, 1e-5);
        EXPECT_NEAR(lockedPtr->getPoint(0).y, p0AfterFlipH.y, 1e-5);

        // Re-select and verify vertical flip, color change, duplicate, and lock guards
        auto reselOwned = SelectionFactory::createFromElementOnActiveLayer(control.get(), page, pv, lockedPtr);
        boardView->setSelection(reselOwned.release());
        sel = boardView->getSelection();
        ASSERT_NE(sel, nullptr);

        sel->flipSelection(false);
        const auto p0AfterFlipV = lockedPtr->getPoint(0);
        EXPECT_NE(p0AfterFlipH.y, p0AfterFlipV.y);

        // Set color
        auto colorUndo = sel->setColor(Color{0xe11d48U});
        ASSERT_NE(colorUndo, nullptr);
        EXPECT_EQ(lockedPtr->getColor(), Color{0xe11d48U});
        undoHandler->addUndoAction(std::move(colorUndo));

        // Duplicate (+18, +18) creates unlocked clones and selects them
        const auto preDupBounds = sel->getSnappedBounds();
        sel->duplicateSelection(18.0, 18.0);
        EditSelection* dupSel = boardView->getSelection();
        ASSERT_NE(dupSel, nullptr);
        EXPECT_NE(dupSel, sel);
        EXPECT_FALSE(dupSel->hasLockedElements());
        EXPECT_NEAR(dupSel->getSnappedBounds().x, preDupBounds.x + 18.0, 1e-4);
        EXPECT_NEAR(dupSel->getSnappedBounds().y, preDupBounds.y + 18.0, 1e-4);

        // Lock blocks moveSelection, deleteSelection, cut, rearrangeInsertionOrder, and copySelection
        dupSel->setElementsLocked(true);
        EXPECT_TRUE(dupSel->hasLockedElements());
        const double lockedX = dupSel->getXOnView();
        const double lockedY = dupSel->getYOnView();
        dupSel->moveSelection(25.0, 25.0, true);
        EXPECT_DOUBLE_EQ(dupSel->getXOnView(), lockedX);
        EXPECT_DOUBLE_EQ(dupSel->getYOnView(), lockedY);

        EXPECT_EQ(dupSel->rearrangeInsertionOrder(EditSelection::OrderChange::BringToFront), nullptr);
        const size_t layerCountBeforeCopy = layer->getElementsView().size();
        dupSel->copySelection();
        EXPECT_EQ(layer->getElementsView().size(), layerCountBeforeCopy);

        boardView->deleteSelection();
        EXPECT_EQ(boardView->getSelection(), dupSel);

        EXPECT_TRUE(boardView->cut());
        EXPECT_EQ(boardView->getSelection(), dupSel);

        // Unlocking restores mutability & deletion
        dupSel->setElementsLocked(false);
        EXPECT_FALSE(dupSel->hasLockedElements());
        dupSel->moveSelection(25.0, 25.0, true);
        EXPECT_DOUBLE_EQ(dupSel->getXOnView(), lockedX + 25.0);
        EXPECT_DOUBLE_EQ(dupSel->getYOnView(), lockedY + 25.0);

        boardView->deleteSelection();
        EXPECT_EQ(boardView->getSelection(), nullptr);

        boardView.reset();
        gtk_widget_destroy(sw);
        g_object_unref(sw);
    }
}

/*
 * Sersif Board
 *
 * GTK3 integration tests for BoardView memory cleanup & active drawing state,
 * SersifPdfDockPanel hide/show buffer freeing while preserving Document & ink,
 * and SersifCursor state caching.
 *
 * @license GNU GPLv2 or later
 */

#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

#include <config-dev.h>
#include <config-test.h>
#include <glib.h>
#include <gtk/gtk.h>

#include "control/Control.h"
#include "control/PdfCache.h"
#include "control/jobs/SersifScheduler.h"
#include "control/settings/Settings.h"
#include "gui/BoardView.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "gui/PageView.h"
#include "gui/SersifCursor.h"
#include "model/Document.h"
#include "model/DocumentChangeType.h"
#include "model/Layer.h"
#include "model/PageRef.h"
#include "model/Point.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"

#include "../dialog/GtkTest.h"

namespace {

class SettingsFileGuard {
public:
    SettingsFileGuard(): settingsPath(Util::getConfigFile(SETTINGS_XML_FILE)) {
        std::error_code ec;
        if (fs::is_regular_file(this->settingsPath, ec)) {
            std::ifstream in(this->settingsPath, std::ios::in | std::ios::binary);
            if (in) {
                this->originalBytes.emplace((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
        }
    }

    ~SettingsFileGuard() {
        std::error_code ec;
        if (this->originalBytes.has_value()) {
            Util::ensureFolderExists(this->settingsPath.parent_path());
            std::ofstream out(this->settingsPath, std::ios::out | std::ios::binary | std::ios::trunc);
            if (out) {
                out.write(this->originalBytes->data(), static_cast<std::streamsize>(this->originalBytes->size()));
            }
        } else {
            fs::remove(this->settingsPath, ec);
        }
    }

private:
    fs::path settingsPath;
    std::optional<std::string> originalBytes;
};

GladeSearchpath createGuiTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);

    const fs::path tmpUiDir = Util::getTmpDirSubfolder("gtk_lifecycle_ui");
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path src = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path dst = tmpUiDir / "pagetemplates.ini";
        if (fs::exists(src) && !fs::exists(dst)) {
            std::error_code ec;
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    if (gladePath.findFile("", "toolbar.ini").empty()) {
        const fs::path src = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "toolbar.ini.in";
        const fs::path dst = tmpUiDir / "toolbar.ini";
        if (fs::exists(src) && !fs::exists(dst)) {
            std::error_code ec;
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    gladePath.addSearchDirectory(tmpUiDir);
    return gladePath;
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

GtkToggleButton* findPdfDockToggleButton(GtkWidget* root) {
    if (!root || !GTK_IS_WIDGET(root)) {
        return nullptr;
    }
    if (GTK_IS_TOGGLE_BUTTON(root)) {
        GtkStyleContext* ctx = gtk_widget_get_style_context(root);
        if (gtk_style_context_has_class(ctx, "sersif-pdf-toggle-btn") &&
            !gtk_style_context_has_class(ctx, "sersif-capture-tool-btn")) {
            const char* lbl = gtk_button_get_label(GTK_BUTTON(root));
            if (lbl && std::strcmp(lbl, "PDF") == 0) {
                return GTK_TOGGLE_BUTTON(root);
            }
        }
    }
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        GtkToggleButton* found = nullptr;
        for (GList* it = children; it != nullptr; it = it->next) {
            found = findPdfDockToggleButton(static_cast<GtkWidget*>(it->data));
            if (found) {
                break;
            }
        }
        g_list_free(children);
        return found;
    }
    return nullptr;
}

std::unique_ptr<Stroke> makeSampleStroke() {
    auto s = std::make_unique<Stroke>();
    s->setToolType(StrokeTool::PEN);
    s->setColor(Color{0x0082feU});
    s->setWidth(2.4);
    s->addPoint(Point(15.0, 20.0));
    s->addPoint(Point(45.0, 55.0));
    s->addPoint(Point(85.0, 95.0));
    return s;
}

}  // namespace

class BoardMemoryAndDockLifecycleTest: public GtkTest {
protected:
    void runTest(GtkApplication* app) override {
        SettingsFileGuard settingsGuard;
        GladeSearchpath gladePath = createGuiTestGladeSearchpath();

        auto control = std::make_unique<Control>(G_APPLICATION(app), &gladePath);
        control->getSettings()->setSersifVscodeAutoSave(false);
        {
            auto page = std::make_shared<SrbPage>(595.0, 842.0);
            control->getDocument()->lock();
            control->getDocument()->addPage(page);
            control->getDocument()->unlock();
        }
        auto win = std::make_unique<MainWindow>(&gladePath, control.get(), app);
        control->initWindow(win.get(), true);
        win->populate(&gladePath);
        control->fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);
        control->getScheduler()->start();
        win->show(nullptr);
        pumpMainLoopMs(40);

        BoardView* mainBoard = win->getMainBoard();
        ASSERT_NE(mainBoard, nullptr);
        SersifCursor* cursor = control->getCursor();
        ASSERT_NE(cursor, nullptr);

        // 1. Active drawing state & SersifCursor state caching
        EXPECT_FALSE(cursor->isMouseDown());
        EXPECT_FALSE(control->isActivelyDrawing());
        EXPECT_FALSE(mainBoard->isActivelyDrawing());

        cursor->setMouseDown(true);
        EXPECT_TRUE(cursor->isMouseDown());
        EXPECT_TRUE(control->isActivelyDrawing());
        EXPECT_TRUE(mainBoard->isActivelyDrawing());

        cursor->setMouseDown(false);
        EXPECT_FALSE(cursor->isMouseDown());
        EXPECT_FALSE(control->isActivelyDrawing());
        EXPECT_FALSE(mainBoard->isActivelyDrawing());

        // Repeated unchanged updateCursor() calls must be safe and cached
        cursor->setInvisible(false);
        cursor->setInsidePage(true);
        cursor->setCursorBusy(false);
        cursor->setRotationAngle(0.0);
        cursor->setMirror(false);
        cursor->activateDrawDirCursor(false);
        for (int i = 0; i < 500; ++i) {
            cursor->updateCursor();
        }
        cursor->activateDrawDirCursor(true, true, false);
        cursor->updateCursor();
        cursor->setCursorBusy(true);
        cursor->updateCursor();
        cursor->setCursorBusy(false);
        cursor->updateCursor();

        // 2. BoardView::releaseAllBuffersAndCaches() and setMemoryCleanupActive()
        ASSERT_GE(control->getDocument()->getPageCount(), 1U);
        control->getDocument()->lock();
        control->getDocument()->getPage(0)->getSelectedLayer()->addElement(makeSampleStroke());
        control->getDocument()->unlock();

        mainBoard->layoutPages();
        if (SrbPageView* pv0 = mainBoard->getViewFor(0)) {
            pv0->rerenderPage();
            pumpUntil([pv0]() { return pv0->hasBuffer(); }, 2500);
        }

        mainBoard->setMemoryCleanupActive(false);
        mainBoard->setMemoryCleanupActive(true);
        mainBoard->releaseAllBuffersAndCaches();

        for (const auto& pv: mainBoard->getViewPages()) {
            EXPECT_FALSE(pv->hasBuffer());
        }
        if (PdfCache* mainCache = mainBoard->getCache()) {
            EXPECT_EQ(mainCache->getEntryCount(), 0U);
            EXPECT_EQ(mainCache->getCurrentMemoryBytes(), 0U);
        }
        pumpMainLoopMs(20);
        EXPECT_GE(control->getDocument()->getPageCount(), 1U);
        EXPECT_EQ(control->getDocument()->getPage(0)->getSelectedLayer()->getElementsView().size(), 1U);

        // 3. SersifPdfDockPanel hide/show buffer freeing while preserving Document & ink annotations
        GtkWidget* titlebar = gtk_window_get_titlebar(GTK_WINDOW(win->getWindow()));
        GtkToggleButton* pdfToggleBtn = findPdfDockToggleButton(titlebar);
        ASSERT_NE(pdfToggleBtn, nullptr);

        const fs::path samplePdfPath = fs::path(GET_TESTFILE(u8"cjk/测试.pdf"));
        ASSERT_TRUE(fs::is_regular_file(samplePdfPath));
        control->getSettings()->setLastPdfDockPath(std::string(char_cast(samplePdfPath.u8string())));
        control->getSettings()->setLastPdfDockPage(0);

        // Open PDF dock
        gtk_toggle_button_set_active(pdfToggleBtn, TRUE);
        pumpMainLoopMs(60);

        ASSERT_TRUE(win->isPdfPanelVisible());
        BoardView* pdfBoard = win->getPdfBoard();
        ASSERT_NE(pdfBoard, nullptr);
        Control* pdfControl = pdfBoard->getControl();
        ASSERT_NE(pdfControl, nullptr);
        ASSERT_EQ(pdfControl->getDocument()->getPdfPageCount(), 2U);
        ASSERT_EQ(pdfControl->getDocument()->getPageCount(), 2U);

        // Ensure page 0 renders a buffer & PdfCache entry before hiding
        if (SrbPageView* pdfPv0 = pdfBoard->getViewFor(0)) {
            pdfPv0->rerenderPage();
            pumpUntil([pdfPv0]() { return pdfPv0->hasBuffer(); }, 2500);
            EXPECT_TRUE(pdfPv0->hasBuffer());
        }
        if (PdfCache* pdfCache = pdfBoard->getCache()) {
            EXPECT_GT(pdfCache->getEntryCount(), 0U);
            EXPECT_GT(pdfCache->getCurrentMemoryBytes(), 0U);
        }

        // Add ink annotation on page 0 of the PDF dock document
        pdfControl->getDocument()->lock();
        pdfControl->getDocument()->getPage(0)->getSelectedLayer()->addElement(makeSampleStroke());
        pdfControl->getDocument()->unlock();
        ASSERT_EQ(pdfControl->getDocument()->getPage(0)->getSelectedLayer()->getElementsView().size(), 1U);

        // Hide PDF dock -> must drain RenderJobs, delete all page buffers & clear PdfCache immediately
        gtk_toggle_button_set_active(pdfToggleBtn, FALSE);
        pumpMainLoopMs(60);

        EXPECT_FALSE(win->isPdfPanelVisible());
        for (const auto& pv: pdfBoard->getViewPages()) {
            EXPECT_FALSE(pv->hasBuffer()) << "PDF dock page buffer should be freed when dock is hidden";
        }
        if (PdfCache* pdfCache = pdfBoard->getCache()) {
            EXPECT_EQ(pdfCache->getEntryCount(), 0U);
            EXPECT_EQ(pdfCache->getCurrentMemoryBytes(), 0U);
        }

        // Document & ink annotation must remain completely intact while hidden
        EXPECT_EQ(pdfControl->getDocument()->getPdfPageCount(), 2U);
        EXPECT_EQ(pdfControl->getDocument()->getPageCount(), 2U);
        const auto& elemsWhileHidden = pdfControl->getDocument()->getPage(0)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(elemsWhileHidden.size(), 1U);
        const auto* preservedStroke = dynamic_cast<const Stroke*>(elemsWhileHidden.front());
        ASSERT_NE(preservedStroke, nullptr);
        EXPECT_EQ(preservedStroke->getPointCount(), 3U);

        // Re-show PDF dock -> cleanup resumes and document + ink remain intact
        gtk_toggle_button_set_active(pdfToggleBtn, TRUE);
        pumpMainLoopMs(50);

        EXPECT_TRUE(win->isPdfPanelVisible());
        EXPECT_EQ(pdfControl->getDocument()->getPdfPageCount(), 2U);
        EXPECT_EQ(pdfControl->getDocument()->getPage(0)->getSelectedLayer()->getElementsView().size(), 1U);

        // Clean teardown matching SersifMain::on_shutdown order
        if (pdfControl->getScheduler()) {
            pdfControl->getScheduler()->stop();
        }
        if (control->getScheduler()) {
            control->getScheduler()->stop();
        }
        pdfBoard->clearSelection();
        mainBoard->clearSelection();
        gtk_widget_hide(win->getWindow());

        win.reset();
        control.reset();
        pumpMainLoopMs(10);
    }
};

TEST_F(BoardMemoryAndDockLifecycleTest, releaseBuffersPdfDockHideShowAndCursorCaching) {}

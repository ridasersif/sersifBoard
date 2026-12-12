/*
 * Sersif Board
 *
 * Unit & regression tests for:
 * - Point 1: Page-anchored 3D overlay projection across zoom, scroll, partial clipping & hiding
 * - Point 3/5/6: Safe construction & teardown of Floating3DInspectorPanel, ExtensionShapesDrawer,
 *                and ExtensionDetailsDialog + Markdown-to-safe-Pango-markup XSS/UTF-8 hardening
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <config-dev.h>
#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <pango/pango.h>

#include "control/Control.h"
#include "control/jobs/SersifScheduler.h"
#include "control/settings/PageTemplateSettings.h"
#include "control/settings/Settings.h"
#include "control/tools/EditSelection.h"
#include "control/zoom/ZoomControl.h"
#include "extensions/ExtensionManifest.h"
#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"
#include "gui/BoardView.h"
#include "gui/ExtensionShapesDrawer.h"
#include "gui/Floating3DInspectorPanel.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/FloatingSelectionBar.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "gui/PageView.h"
#include "gui/scroll/ScrollHandling.h"
#include "gui/sidebar/ExtensionDetailsDialog.h"
#include "model/Document.h"
#include "model/DocumentChangeType.h"
#include "model/Image.h"
#include "model/Layer.h"
#include "model/Point.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "util/Color.h"
#include "util/JsonValue.h"
#include "util/PathUtil.h"

#include "filesystem.h"

namespace {

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);
    const fs::path tmpDir = Util::getTmpDirSubfolder("floating_3d_drawer_test_ui");
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
    }
    if (gladePath.findFile("", "toolbar.ini").empty()) {
        const fs::path tbSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "toolbar.ini.in";
        const fs::path tbDst = tmpDir / "toolbar.ini";
        if (fs::exists(tbSrc) && !fs::exists(tbDst)) {
            std::error_code ec;
            fs::copy_file(tbSrc, tbDst, fs::copy_options::overwrite_existing, ec);
        }
    }
    gladePath.addSearchDirectory(tmpDir);
    return gladePath;
}

class SettingsFileGuard {
public:
    SettingsFileGuard(): settingsPath(Util::getConfigFile(SETTINGS_XML_FILE)) {
        std::error_code ec;
        if (fs::is_regular_file(settingsPath, ec)) {
            std::ifstream in(settingsPath, std::ios::in | std::ios::binary);
            if (in) {
                originalBytes.emplace((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
        }
    }
    ~SettingsFileGuard() {
        std::error_code ec;
        if (originalBytes.has_value()) {
            Util::ensureFolderExists(settingsPath.parent_path());
            std::ofstream out(settingsPath, std::ios::out | std::ios::binary | std::ios::trunc);
            if (out) {
                out.write(originalBytes->data(), static_cast<std::streamsize>(originalBytes->size()));
            }
        } else {
            fs::remove(settingsPath, ec);
        }
    }

private:
    fs::path settingsPath;
    std::optional<std::string> originalBytes;
};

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
        g_usleep(5000);
    }
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    return pred();
}

void assertValidPangoMarkup(const std::string& markup) {
    GError* err = nullptr;
    const gboolean ok = pango_parse_markup(markup.c_str(), static_cast<int>(markup.size()), 0, nullptr, nullptr,
                                           nullptr, &err);
    EXPECT_TRUE(ok) << (err ? err->message : "pango_parse_markup failed") << "\nMarkup:\n" << markup;
    if (err) {
        g_error_free(err);
    }
}

void collectWidgetsWithCssClass(GtkWidget* root, const char* cssClass, std::vector<GtkWidget*>& out) {
    if (!root) {
        return;
    }
    if (gtk_style_context_has_class(gtk_widget_get_style_context(root), cssClass)) {
        out.push_back(root);
    }
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        for (GList* it = children; it != nullptr; it = it->next) {
            collectWidgetsWithCssClass(GTK_WIDGET(it->data), cssClass, out);
        }
        g_list_free(children);
    }
}

GtkStack* findFirstStack(GtkWidget* root) {
    if (!root) {
        return nullptr;
    }
    if (GTK_IS_STACK(root)) {
        return GTK_STACK(root);
    }
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        GtkStack* found = nullptr;
        for (GList* it = children; it != nullptr && !found; it = it->next) {
            found = findFirstStack(GTK_WIDGET(it->data));
        }
        g_list_free(children);
        return found;
    }
    return nullptr;
}

void expectWidgetTreeVisible(GtkWidget* root) {
    EXPECT_NE(root, nullptr);
    if (!root) {
        return;
    }
    EXPECT_TRUE(gtk_widget_get_visible(root));
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        for (GList* it = children; it != nullptr; it = it->next) {
            expectWidgetTreeVisible(GTK_WIDGET(it->data));
        }
        g_list_free(children);
    }
}

template <typename Pred>
void collectWidgetsMatching(GtkWidget* root, Pred&& pred, std::vector<GtkWidget*>& out) {
    if (!root) {
        return;
    }
    if (pred(root)) {
        out.push_back(root);
    }
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        for (GList* it = children; it != nullptr; it = it->next) {
            collectWidgetsMatching(GTK_WIDGET(it->data), pred, out);
        }
        g_list_free(children);
    }
}

GtkWidget* findButtonWithLabel(GtkWidget* root, std::string_view labelText) {
    std::vector<GtkWidget*> matches;
    collectWidgetsMatching(
            root,
            [labelText](GtkWidget* w) {
                if (!GTK_IS_BUTTON(w)) {
                    return false;
                }
                const char* lbl = gtk_button_get_label(GTK_BUTTON(w));
                return lbl && std::string_view(lbl) == labelText;
            },
            matches);
    return matches.empty() ? nullptr : matches.front();
}

std::vector<std::string> collectLabelTexts(GtkWidget* root) {
    std::vector<GtkWidget*> labels;
    collectWidgetsMatching(root, [](GtkWidget* w) { return GTK_IS_LABEL(w); }, labels);
    std::vector<std::string> texts;
    texts.reserve(labels.size());
    for (GtkWidget* w: labels) {
        if (const char* t = gtk_label_get_text(GTK_LABEL(w))) {
            texts.emplace_back(t);
        }
    }
    return texts;
}

struct ScopedTestExtensionGuard {
    srb::ext::SersifExtensionService* svc = nullptr;
    fs::path extDir;
    ScopedTestExtensionGuard(srb::ext::SersifExtensionService* service, std::string_view extId,
                             std::string_view manifestJson):
            svc(service) {
        if (svc) {
            extDir = svc->getExtensionsRoot() / std::string(extId);
            std::error_code ec;
            fs::create_directories(extDir / "web", ec);
            {
                std::ofstream(extDir / "extension.json", std::ios::binary | std::ios::trunc) << manifestJson;
                std::ofstream(extDir / "web" / "viewer.html", std::ios::binary | std::ios::trunc) << "<html></html>";
                std::ofstream(extDir / "web" / "index.html", std::ios::binary | std::ios::trunc) << "<html></html>";
            }
            svc->scanInstalledExtensions();
            svc->setExtensionEnabled(extId, true);
        }
    }
    ~ScopedTestExtensionGuard() {
        std::error_code ec;
        if (!extDir.empty()) {
            fs::remove_all(extDir, ec);
        }
        if (svc) {
            svc->scanInstalledExtensions();
        }
    }
};

}  // namespace

TEST(Floating3DOverlayAndDrawerTest, ProjectPageAnchorZoomScrollClippingAndHide) {
    PageAnchor anchor;
    anchor.pageNo = 0;
    anchor.pageX = 100.0;
    anchor.pageY = 80.0;
    anchor.pageWidth = 400.0;
    anchor.pageHeight = 300.0;
    anchor.valid = true;

    // 1. Zoom scaling (0.25x, 0.5x, 1.0x, 2.0x) with layout + scroll + board offset
    struct ZoomCase {
        double zoom;
        int expX;
        int expY;
        int expW;
        int expH;
    };
    const ZoomCase cases[] = {
            {0.25, 45 - 10 + 12, 40 - 5 + 8, 100, 75},
            {0.50, 70 - 10 + 12, 60 - 5 + 8, 200, 150},
            {1.00, 120 - 10 + 12, 100 - 5 + 8, 400, 300},
            {2.00, 220 - 10 + 12, 180 - 5 + 8, 800, 600},
    };
    for (const auto& c: cases) {
        const auto r = projectPageAnchorToOverlay(anchor, c.zoom, 20.0, 20.0, 10.0, 5.0, 12, 8, 1400, 1000);
        EXPECT_TRUE(r.visibleInViewport);
        EXPECT_EQ(r.overlayX, c.expX);
        EXPECT_EQ(r.overlayY, c.expY);
        EXPECT_EQ(r.overlayW, c.expW);
        EXPECT_EQ(r.overlayH, c.expH);
        EXPECT_EQ(r.clipW, c.expW);
        EXPECT_EQ(r.clipH, c.expH);
    }

    // 2. Partial viewport clipping preserves full overlayW/overlayH while shrinking clipW/clipH
    {
        // Scroll far right/down so top-left of overlay goes negative (-150, -80)
        const auto partialTopLeft =
                projectPageAnchorToOverlay(anchor, 1.0, 0.0, 0.0, 250.0, 160.0, 0, 0, 800, 600);
        EXPECT_TRUE(partialTopLeft.visibleInViewport);
        EXPECT_EQ(partialTopLeft.overlayX, -150);
        EXPECT_EQ(partialTopLeft.overlayY, -80);
        EXPECT_EQ(partialTopLeft.overlayW, 400);
        EXPECT_EQ(partialTopLeft.overlayH, 300);
        EXPECT_EQ(partialTopLeft.clipX, 0);
        EXPECT_EQ(partialTopLeft.clipY, 0);
        EXPECT_EQ(partialTopLeft.clipW, 250);
        EXPECT_EQ(partialTopLeft.clipH, 220);
        EXPECT_LT(partialTopLeft.clipW, partialTopLeft.overlayW);
        EXPECT_LT(partialTopLeft.clipH, partialTopLeft.overlayH);
    }

    // 3. Completely scrolled off-screen -> visibleInViewport == false
    {
        const auto offscreen =
                projectPageAnchorToOverlay(anchor, 1.0, 0.0, 0.0, 900.0, 0.0, 0, 0, 800, 600);
        EXPECT_FALSE(offscreen.visibleInViewport);
        EXPECT_EQ(offscreen.clipW, 0);
    }

    // 4. Tiny zoomed-out shape (< 24 px) -> visibleInViewport == false
    {
        PageAnchor tinyAnchor = anchor;
        tinyAnchor.pageWidth = 80.0;
        tinyAnchor.pageHeight = 80.0;
        const auto tiny = projectPageAnchorToOverlay(tinyAnchor, 0.25, 0.0, 0.0, 0.0, 0.0, 0, 0, 800, 600);
        EXPECT_FALSE(tiny.visibleInViewport);  // 80 * 0.25 = 20 < 24
    }

    // 5. Invalid anchor -> visibleInViewport == false
    {
        PageAnchor invalidAnchor = anchor;
        invalidAnchor.valid = false;
        const auto inv = projectPageAnchorToOverlay(invalidAnchor, 1.0, 0.0, 0.0, 0.0, 0.0, 0, 0, 800, 600);
        EXPECT_FALSE(inv.visibleInViewport);
    }
}

TEST(Floating3DOverlayAndDrawerTest, MarkdownToSafePangoMarkupSanitizesXssAndInvalidUtf8) {
    // 1. Raw XML/XSS injection + invalid UTF-8 bytes must yield valid UTF-8 and valid escaped Pango markup
    std::string hostile = "# Title <script>alert(\"xss\")</script> & >\n";
    hostile.append("\xFF\xFE", 2);
    hostile += " **<img src=x onerror=alert(1)>** `a<b>c&d`";

    const std::string safeMarkup = ExtensionDetailsDialog::markdownToSafePangoMarkup(hostile);
    EXPECT_TRUE(g_utf8_validate(safeMarkup.c_str(), static_cast<gssize>(safeMarkup.size()), nullptr));
    EXPECT_EQ(safeMarkup.find("<script>"), std::string::npos);
    EXPECT_EQ(safeMarkup.find("<img"), std::string::npos);
    EXPECT_NE(safeMarkup.find("&lt;script&gt;"), std::string::npos);
    EXPECT_NE(safeMarkup.find("&amp;"), std::string::npos);
    EXPECT_NE(safeMarkup.find("&quot;"), std::string::npos);
    EXPECT_NE(safeMarkup.find("&gt;"), std::string::npos);
    assertValidPangoMarkup(safeMarkup);

    // 2. Full Markdown feature set: headings, bullets, numbered list, bold, italic, code, fenced code, callout, link, hr
    const std::string richMd =
            "# Heading 1\n"
            "## Heading 2\n"
            "### Heading 3\n"
            "> Callout note with **bold** & <tag>\n"
            "- Bullet one with *italic*\n"
            "  * Nested bullet with `inline <code/>`\n"
            "1. First item with [Docs](https://example.com)\n"
            "---\n"
            "```\n"
            "const x = a < b && c > d;\n"
            "```\n";

    const std::string richMarkup = ExtensionDetailsDialog::markdownToSafePangoMarkup(richMd);
    EXPECT_NE(richMarkup.find("• "), std::string::npos);
    EXPECT_NE(richMarkup.find("▎ "), std::string::npos);
    EXPECT_NE(richMarkup.find("<tt>const x = a &lt; b &amp;&amp; c &gt; d;</tt>"), std::string::npos);
    assertValidPangoMarkup(richMarkup);

    // 3. Formatting helpers
    EXPECT_EQ(ExtensionDetailsDialog::formatDownloadsCount(0), "0");
    EXPECT_EQ(ExtensionDetailsDialog::formatDownloadsCount(850), "850");
    EXPECT_EQ(ExtensionDetailsDialog::formatDownloadsCount(1000), "1K");
    EXPECT_EQ(ExtensionDetailsDialog::formatDownloadsCount(14200), "14.2K");
    EXPECT_EQ(ExtensionDetailsDialog::formatDownloadsCount(2000000), "2M");
    EXPECT_EQ(ExtensionDetailsDialog::formatBytesSize(621064), "606.5 KB");
}

TEST(Floating3DOverlayAndDrawerTest, SafeGtkConstructionAndTeardownForInspectorDrawerAndDetails) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    // 1. ExtensionShapesDrawer construction, theme updates, open/close, and destruction
    {
        ExtensionShapesDrawer drawer(nullptr, &control, nullptr);
        ASSERT_NE(drawer.getWidget(), nullptr);
        EXPECT_FALSE(drawer.isOpen());
        drawer.updateTheme(true);
        drawer.updateTheme(false);
        drawer.openForExtension("sersif.nonexistent");
        EXPECT_TRUE(drawer.isOpen());
        drawer.closeDrawer();
        EXPECT_FALSE(drawer.isOpen());
    }

    // 2. Floating3DInspectorPanel construction, show, WebMessage metadata handling, hide, and destruction
    {
        Floating3DInspectorPanel panel(nullptr, &control, nullptr);
        ASSERT_NE(panel.getWidget(), nullptr);
        panel.updateTheme(true);
        panel.updateTheme(false);
        panel.showForOverlay("3D Function Plotter");
        panel.setSelected(true);

        const auto metaMsg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "ready": true,
            "modelId": "surf-plotter",
            "title": "3D Function Plotter",
            "formula": "sin(x) * cos(y)",
            "params": [
                { "key": "range", "label": "Range", "type": "range", "min": 1, "max": 10, "step": 0.5, "value": 4 }
            ],
            "style": {
                "renderMode": "solid-edges",
                "primaryColor": "#38bdf8",
                "edgeColor": "#e2e8f0",
                "accentColor": "#f59e0b",
                "opacity": 0.85,
                "scale": 1.0,
                "showAxes": true,
                "showLabels": true,
                "autoRotate": false,
                "clipEnabled": true,
                "clipAxis": "y",
                "clipOffset": 0.5
            }
        })json");
        ASSERT_TRUE(metaMsg.ok());
        panel.onWebMessage(*metaMsg.value);
        panel.setSelected(false);
        panel.hidePanel();
    }

    // 3. ExtensionDetailsDialog construction & teardown with XSS-like metadata
    {
        srb::ext::InstalledExtensionRecord rec;
        rec.manifest.id = "sersif.test-details";
        rec.manifest.publisher = "sersif";
        rec.manifest.name = "test-details";
        rec.manifest.version = "2.0.0";
        rec.manifest.license = "MIT";
        rec.manifest.verifiedPublisher = true;
        rec.manifest.displayName.translations["en"] = "Test <Details> & Co";
        rec.manifest.summary.translations["en"] = "Summary with \"quotes\" & <tags>";
        srb::ext::ShapeContribution sh;
        sh.id = "cube3d";
        sh.group = "solids";
        sh.label.translations["en"] = "Cube";
        rec.manifest.contributes.shapesMenu.push_back(sh);

        srb::ext::MarketplaceExtensionEntry catEntry;
        catEntry.id = "sersif.test-details";
        catEntry.publisher = "sersif";
        catEntry.name = "test-details";
        catEntry.version = "2.0.0";
        catEntry.verified = true;
        catEntry.verifiedPublisher = true;
        catEntry.rating = 4.9;
        catEntry.ratingCount = 128;
        catEntry.downloads = 14200;
        catEntry.license = "MIT";

        ExtensionDetailsContext ctx;
        ctx.installed = rec;
        ctx.catalogEntry = catEntry;

        ExtensionDetailsDialog dlg(nullptr, &control, std::move(ctx));
        ASSERT_NE(dlg.getWindow(), nullptr);
        EXPECT_TRUE(GTK_IS_WINDOW(dlg.getWindow()));
        dlg.close();
    }
}

TEST(Floating3DOverlayAndDrawerTest, BoardViewPageDeletedLifecycleOrderingAndOverlayControllerSafety) {
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    control.addDefaultPage(std::nullopt);
    control.addDefaultPage(std::nullopt);
    ASSERT_EQ(control.getDocument()->getPageCount(), 3U);

    // Inactive Floating3DOverlayController safely handles lifecycle/messaging calls
    {
        Floating3DOverlayController ctrl(nullptr, &control, nullptr);
        EXPECT_FALSE(ctrl.isOpen());
        ctrl.onPageDeleted(0);
        ctrl.onDocumentReset();
        ctrl.onOutsideClick();
        ctrl.switchModel("cube3d");
        ctrl.postWebMessage("{}");
        ctrl.syncGeometry();
        ctrl.updateAirspaceVisibility();
    }

    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    g_object_ref_sink(sw);
    ScrollHandling scrollHandling(GTK_SCROLLED_WINDOW(sw));
    auto boardView = std::make_unique<BoardView>(sw, &control, &scrollHandling);
    control.fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);
    ASSERT_EQ(boardView->getViewPages().size(), 3U);

    PageAnchor anchor{2, 50.0, 60.0, 220.0, 180.0, true};
    std::vector<std::string> eventOrder;
    size_t observedViewPagesDuringViewportSync = 0;

    boardView->setPageLifecycleListener([&](BoardView::PageLifecycleEvent ev, size_t deletedIdx) {
        if (ev == BoardView::PageLifecycleEvent::PageDeleted) {
            eventOrder.push_back("pageDeleted:" + std::to_string(deletedIdx));
            if (anchor.valid) {
                if (deletedIdx == anchor.pageNo) {
                    anchor.valid = false;
                } else if (deletedIdx < anchor.pageNo) {
                    --anchor.pageNo;
                }
            }
        }
    });
    boardView->setViewportChangedListener([&]() {
        eventOrder.push_back("viewportChanged");
        observedViewPagesDuringViewportSync = boardView->getViewPages().size();
        if (anchor.valid) {
            EXPECT_LT(anchor.pageNo, observedViewPagesDuringViewportSync);
        }
    });

    // Delete page 0 while anchor is on page 2 -> pageDeleted(0) fires BEFORE layoutPages/viewportChanged,
    // decrementing anchor.pageNo from 2 to 1 and preserving anchor.valid == true.
    eventOrder.clear();
    control.getDocument()->deletePage(0);
    control.firePageDeleted(0);
    ASSERT_EQ(boardView->getViewPages().size(), 2U);
    EXPECT_TRUE(anchor.valid);
    EXPECT_EQ(anchor.pageNo, 1U);
    ASSERT_GE(eventOrder.size(), 2U);
    EXPECT_EQ(eventOrder[0], "pageDeleted:0");
    EXPECT_EQ(eventOrder[1], "viewportChanged");
    EXPECT_EQ(observedViewPagesDuringViewportSync, 2U);

    // Delete page 1 (now matching anchor.pageNo == 1) -> anchor closes cleanly
    eventOrder.clear();
    control.getDocument()->deletePage(1);
    control.firePageDeleted(1);
    ASSERT_EQ(boardView->getViewPages().size(), 1U);
    EXPECT_FALSE(anchor.valid);
    ASSERT_GE(eventOrder.size(), 2U);
    EXPECT_EQ(eventOrder[0], "pageDeleted:1");
    EXPECT_EQ(eventOrder[1], "viewportChanged");

    boardView->setPageLifecycleListener(nullptr);
    boardView->setViewportChangedListener(nullptr);
    boardView.reset();
    gtk_widget_destroy(sw);
    g_object_unref(sw);
}

TEST(Floating3DOverlayAndDrawerTest, UnifiedDrawerDetachDockCategoriesColdStartAndInspectorCallback) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_NE(control.getSettings(), nullptr);
    control.getSettings()->setPreferredLocale("en");

    const std::string extId = "sersif.unit-test-drawer-cats";
    const std::string manifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-drawer-cats",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Test 3D", "ar": "اختبار 3D" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "cube", "label": { "en": "Cube" }, "webviewEntry": "web/viewer.html?model=cube", "group": "solids" },
                { "id": "carnot", "label": { "en": "Carnot" }, "webviewEntry": "web/viewer.html?model=carnot", "group": "thermo" },
                { "id": "venturi", "label": { "en": "Venturi" }, "webviewEntry": "web/viewer.html?model=venturi", "group": "fluids" },
                { "id": "pvt", "label": { "en": "PVT" }, "webviewEntry": "web/viewer.html?model=pvt", "group": "thermodynamics" },
                { "id": "lightcone", "label": { "en": "Light Cone" }, "webviewEntry": "web/viewer.html?model=lightcone", "group": "relativity" },
                { "id": "tokamak", "label": { "en": "Tokamak" }, "webviewEntry": "web/viewer.html?model=tokamak", "group": "nuclear" },
                { "id": "fission", "label": { "en": "Fission" }, "webviewEntry": "web/viewer.html?model=fission", "group": "particle" },
                { "id": "zcustom", "label": { "en": "Z Custom" }, "webviewEntry": "web/viewer.html?model=zcustom", "group": "z-custom" },
                { "id": "custommodel", "label": { "en": "Custom" }, "webviewEntry": "web/viewer.html?model=custommodel", "group": "custom" },
                { "id": "torus", "label": { "en": "Torus" }, "webviewEntry": "web/viewer.html?model=torus", "group": "surfaces" },
                { "id": "atom", "label": { "en": "Atom" }, "webviewEntry": "web/viewer.html?model=atom", "group": "atomic" },
                { "id": "prism", "label": { "en": "Prism" }, "webviewEntry": "web/viewer.html?model=prism", "group": "optics" },
                { "id": "dipole", "label": { "en": "Dipole" }, "webviewEntry": "web/viewer.html?model=dipole", "group": "em" },
                { "id": "pendulum", "label": { "en": "Pendulum" }, "webviewEntry": "web/viewer.html?model=pendulum", "group": "mechanics" },
                { "id": "spherical", "label": { "en": "Spherical" }, "webviewEntry": "web/viewer.html?model=spherical", "group": "coords" },
                { "id": "acustom", "label": { "en": "A Custom" }, "webviewEntry": "web/viewer.html?model=acustom", "group": "a-custom" }
            ]
        }
    })json";
    ScopedTestExtensionGuard extGuard(control.getExtensionService(), extId, manifest);

    // 1. Standalone Floating3DInspectorPanel embedded detach callback forwarding
    {
        Floating3DInspectorPanel standalonePanel(nullptr, &control, nullptr);
        int detachCalls = 0;
        standalonePanel.setEmbeddedCallbacks([]() {}, []() {}, []() {}, [&]() { ++detachCalls; });

        std::vector<GtkWidget*> hdrBtns;
        collectWidgetsWithCssClass(standalonePanel.getWidget(), "sersif-3d-hdr-btn", hdrBtns);
        ASSERT_GE(hdrBtns.size(), 2U);
        GtkWidget* detachBtn = nullptr;
        for (GtkWidget* b: hdrBtns) {
            if (gchar* tip = gtk_widget_get_tooltip_text(b)) {
                const std::string s(tip);
                g_free(tip);
                if (s.find("Detach") != std::string::npos || s.find("Dock") != std::string::npos) {
                    detachBtn = b;
                    break;
                }
            }
        }
        if (!detachBtn) {
            detachBtn = hdrBtns[1];
        }
        gtk_button_clicked(GTK_BUTTON(detachBtn));
        EXPECT_EQ(detachCalls, 1);
        EXPECT_EQ(standalonePanel.getDetachedWindow(), nullptr);
    }

    // 2. Unified ExtensionShapesDrawer + attached Floating3DInspectorPanel
    Floating3DOverlayController overlayCtrl(nullptr, &control, nullptr);
    ExtensionShapesDrawer drawer(nullptr, &control, &overlayCtrl);
    Floating3DInspectorPanel panel(nullptr, &control, &overlayCtrl);
    drawer.attachInspectorPanel(&panel);

    // Cold-start openInspectorForExtension populates activeExtId & switches stack to "inspector"
    drawer.openInspectorForExtension(extId);
    EXPECT_EQ(drawer.getActiveExtensionId(), extId);
    EXPECT_TRUE(drawer.isOpen());
    GtkStack* stack = findFirstStack(drawer.getWidget());
    ASSERT_NE(stack, nullptr);
    EXPECT_STREQ(gtk_stack_get_visible_child_name(stack), "inspector");

    // Verify thermo & relativity localized category labels (EN + AR) and alias deduplication
    auto collectPillLabels = [&]() -> std::vector<std::string> {
        std::vector<GtkWidget*> pills;
        collectWidgetsWithCssClass(drawer.getWidget(), "sersif-drawer-pill", pills);
        std::vector<std::string> labels;
        for (GtkWidget* p: pills) {
            if (const char* lbl = gtk_button_get_label(GTK_BUTTON(p))) {
                labels.emplace_back(lbl);
            }
        }
        return labels;
    };
    {
        const auto enLabels = collectPillLabels();
        EXPECT_NE(std::find(enLabels.begin(), enLabels.end(), "Thermo & Fluids"), enLabels.end());
        EXPECT_NE(std::find(enLabels.begin(), enLabels.end(), "Relativity & Nuclear"), enLabels.end());
        EXPECT_EQ(std::find(enLabels.begin(), enLabels.end(), "fluids"), enLabels.end());
        EXPECT_EQ(std::find(enLabels.begin(), enLabels.end(), "thermodynamics"), enLabels.end());
        EXPECT_EQ(std::find(enLabels.begin(), enLabels.end(), "nuclear"), enLabels.end());
        EXPECT_EQ(std::find(enLabels.begin(), enLabels.end(), "particle"), enLabels.end());
        const std::vector<std::string> expectedEn = {
                "All",
                "Vectors & Coords",
                "Mechanics",
                "Electromagnetism",
                "Optics & Waves",
                "Thermo & Fluids",
                "Relativity & Nuclear",
                "Atomic & Crystals",
                "Math & Surfaces",
                "Solids & Polyhedra",
                "Custom 3D Model",
                "z-custom",
                "a-custom",
        };
        EXPECT_EQ(enLabels, expectedEn);
    }
    control.getSettings()->setPreferredLocale("ar");
    drawer.refreshShapes();
    {
        const auto arLabels = collectPillLabels();
        EXPECT_NE(std::find(arLabels.begin(), arLabels.end(), "الحرارية والمائعة"), arLabels.end());
        EXPECT_NE(std::find(arLabels.begin(), arLabels.end(), "النسبية والنووية"), arLabels.end());
        const std::vector<std::string> expectedAr = {
                "الكل",
                "الإحداثيات والمتجهات",
                "ميكانيكا النقطة والصلب",
                "الكهرومغناطيسية",
                "البصريات والموجات",
                "الحرارية والمائعة",
                "النسبية والنووية",
                "الذرة والبلورات",
                "السطوح والمعادلات",
                "المجسمات ومتعددات الوجوه",
                "استيراد مجسم 3D",
                "z-custom",
                "a-custom",
        };
        EXPECT_EQ(arLabels, expectedAr);
    }
    control.getSettings()->setPreferredLocale("fr");
    drawer.refreshShapes();
    {
        const auto frLabels = collectPillLabels();
        const std::vector<std::string> expectedFr = {
                "Tous",
                "Repères & Vecteurs",
                "Mécanique",
                "Électromagnétisme",
                "Optique & Ondes",
                "Thermo & Fluides",
                "Relativité & Nucléaire",
                "Atome & Cristaux",
                "Surfaces Analytiques",
                "Solides 3D",
                "Modèle 3D",
                "z-custom",
                "a-custom",
        };
        EXPECT_EQ(frLabels, expectedFr);
    }
    control.getSettings()->setPreferredLocale("en");
    drawer.refreshShapes();

    // 3. Unified toggleDetached() -> reparents viewStack into floating GtkWindow, hides revealer, keeps isOpen() true
    drawer.toggleDetached();
    GtkWidget* detachedWin = gtk_widget_get_toplevel(panel.getWidget());
    ASSERT_NE(detachedWin, nullptr);
    EXPECT_TRUE(GTK_IS_WINDOW(detachedWin));
    EXPECT_TRUE(gtk_widget_get_visible(detachedWin));
    EXPECT_FALSE(gtk_widget_get_visible(drawer.getWidget()));
    EXPECT_TRUE(drawer.isOpen());

    // onMainSidebarShown() MUST NOT close the drawer while detached
    drawer.onMainSidebarShown();
    EXPECT_TRUE(drawer.isOpen());
    EXPECT_TRUE(gtk_widget_get_visible(detachedWin));

    // Embedded Floating3DInspectorPanel detach button forwards to unified drawer toggleDetached() -> docks back
    {
        std::vector<GtkWidget*> hdrBtns;
        collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-hdr-btn", hdrBtns);
        ASSERT_GE(hdrBtns.size(), 2U);
        GtkWidget* inspDetachBtn = nullptr;
        for (GtkWidget* b: hdrBtns) {
            if (gchar* tip = gtk_widget_get_tooltip_text(b)) {
                const std::string s(tip);
                g_free(tip);
                if (s.find("Detach") != std::string::npos || s.find("Dock") != std::string::npos) {
                    inspDetachBtn = b;
                    break;
                }
            }
        }
        if (!inspDetachBtn) {
            inspDetachBtn = hdrBtns[1];
        }
        gtk_button_clicked(GTK_BUTTON(inspDetachBtn));
    }
    EXPECT_FALSE(gtk_widget_get_visible(detachedWin));
    EXPECT_TRUE(gtk_widget_get_visible(drawer.getWidget()));
    EXPECT_TRUE(drawer.isOpen());

    // Explicit toggleDetached() + dockBack() + onMainSidebarShown() when docked
    drawer.toggleDetached();
    EXPECT_TRUE(gtk_widget_get_visible(detachedWin));
    EXPECT_TRUE(drawer.isOpen());

    drawer.dockBack();
    EXPECT_FALSE(gtk_widget_get_visible(detachedWin));
    EXPECT_TRUE(gtk_widget_get_visible(drawer.getWidget()));
    EXPECT_TRUE(drawer.isOpen());

    drawer.onMainSidebarShown();
    EXPECT_FALSE(drawer.isOpen());
}

TEST(Floating3DOverlayAndDrawerTest, OverlayControllerOpenWithStateSafety) {
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    Floating3DOverlayController ctrl(nullptr, &control, nullptr);
    srb::ext::WebviewLaunchRequest req;
    req.extensionId = "sersif.physics-3d";
    req.title = "Spherical Coordinates";
    req.entry = "web/viewer.html?model=coord-spherical";
    req.defaultWidth = 420.0;
    req.defaultHeight = 360.0;

    PageAnchor customAnchor{0, 40.0, 60.0, 320.0, 260.0, true};
    std::string err;
    EXPECT_FALSE(ctrl.openWithState(
            req, customAnchor, R"({"extensionId":"sersif.physics-3d","modelId":"coord-spherical"})", &err));
    EXPECT_FALSE(ctrl.isOpen());
}

TEST(Floating3DOverlayAndDrawerTest, FloatingSelectionBarEditIn3DVisibilityGuards) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    Document* doc = control.getDocument();
    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    doc->lock();
    doc->addPage(page);
    doc->unlock();
    Layer* layer = page->getSelectedLayer();
    ASSERT_NE(layer, nullptr);

    const std::string extId = "sersif.unit-test-fsb-3d";
    const std::string manifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-fsb-3d",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "coord-spherical", "label": { "en": "Spherical" }, "webviewEntry": "web/viewer.html?model=coord-spherical", "group": "coords" }
            ]
        }
    })json";
    ScopedTestExtensionGuard extGuard(control.getExtensionService(), extId, manifest);

    GtkWidget* overlay = gtk_overlay_new();
    g_object_ref_sink(overlay);
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(overlay), sw);
    ScrollHandling scrollHandling(GTK_SCROLLED_WINDOW(sw));
    auto boardView = std::make_unique<BoardView>(sw, &control, &scrollHandling);
    control.fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);

    auto bar = std::make_unique<FloatingSelectionBar>(nullptr, GTK_OVERLAY(overlay), boardView.get());

    std::vector<GtkWidget*> edit3dButtons;
    collectWidgetsWithCssClass(overlay, "sersif-fsb-edit3d-btn", edit3dButtons);
    ASSERT_EQ(edit3dButtons.size(), 1U);
    GtkWidget* btnEdit3D = edit3dButtons[0];
    EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));

    static const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    const std::string pngData(reinterpret_cast<const char*>(kPng.data()), kPng.size());

    auto makeImg = [&](double x, std::string meta) -> Image* {
        auto img = std::make_unique<Image>();
        img->setImage(pngData);
        img->setTransformation({100.0, 0.0, 0.0, 100.0, {x, 40.0}});
        if (!meta.empty()) {
            img->setExtensionMetadata(std::move(meta));
        }
        Image* ptr = img.get();
        doc->lock();
        layer->addElement(std::move(img));
        doc->unlock();
        return ptr;
    };

    Image* imgValid = makeImg(40.0, R"({"extensionId":"sersif.unit-test-fsb-3d","modelId":"coord-spherical"})");
    Image* imgPlain = makeImg(160.0, "");
    Image* imgBadJson = makeImg(280.0, "{not-valid-json");
    Image* imgMissingModel = makeImg(400.0, R"({"extensionId":"sersif.unit-test-fsb-3d"})");

    auto strokeOwned = std::make_unique<Stroke>();
    strokeOwned->setToolType(StrokeTool::PEN);
    strokeOwned->setColor(Colors::black);
    strokeOwned->setWidth(2.0);
    strokeOwned->addPoint(Point(20.0, 200.0));
    strokeOwned->addPoint(Point(80.0, 200.0));
    Stroke* strokePtr = strokeOwned.get();
    doc->lock();
    layer->addElement(std::move(strokeOwned));
    doc->unlock();

    SrbPageView* pv = boardView->getViewFor(0);
    ASSERT_NE(pv, nullptr);

    // 1. Single unlocked Image with valid ext_meta & enabled extension -> visible
    {
        auto sel = SelectionFactory::createFromElementOnActiveLayer(&control, page, pv, imgValid);
        boardView->setSelection(sel.release());
        EXPECT_TRUE(gtk_widget_get_visible(btnEdit3D));
    }

    // 2. Locked single Image with valid ext_meta -> hidden
    {
        EditSelection* sel = boardView->getSelection();
        ASSERT_NE(sel, nullptr);
        sel->setElementsLocked(true);
        bar->onSelectionChanged(sel);
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
        sel->setElementsLocked(false);
        bar->onSelectionChanged(sel);
        EXPECT_TRUE(gtk_widget_get_visible(btnEdit3D));
    }

    // 3. Disabled extension -> hidden; re-enabled -> visible
    {
        ASSERT_TRUE(control.getExtensionService()->setExtensionEnabled(extId, false));
        bar->onSelectionChanged(boardView->getSelection());
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
        ASSERT_TRUE(control.getExtensionService()->setExtensionEnabled(extId, true));
        bar->onSelectionChanged(boardView->getSelection());
        EXPECT_TRUE(gtk_widget_get_visible(btnEdit3D));
    }

    // 4. Plain Image (no ext_meta) -> hidden
    {
        auto sel = SelectionFactory::createFromElementOnActiveLayer(&control, page, pv, imgPlain);
        boardView->setSelection(sel.release());
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
    }

    // 5. Malformed JSON ext_meta -> hidden
    {
        auto sel = SelectionFactory::createFromElementOnActiveLayer(&control, page, pv, imgBadJson);
        boardView->setSelection(sel.release());
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
    }

    // 6. Missing modelId -> hidden
    {
        auto sel = SelectionFactory::createFromElementOnActiveLayer(&control, page, pv, imgMissingModel);
        boardView->setSelection(sel.release());
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
    }

    // 7. Multi-selection (valid 3D Image + Stroke) -> hidden
    {
        InsertionOrderRef multi;
        multi.emplace_back(imgValid, layer->indexOf(imgValid));
        multi.emplace_back(strokePtr, layer->indexOf(strokePtr));
        auto sel = SelectionFactory::createFromElementsOnActiveLayer(&control, page, pv, multi);
        boardView->setSelection(sel.release());
        EXPECT_FALSE(gtk_widget_get_visible(btnEdit3D));
    }

    boardView->clearSelection();
    bar.reset();
    boardView.reset();
    gtk_widget_destroy(overlay);
    g_object_unref(overlay);
}

TEST(Floating3DOverlayAndDrawerTest, InspectorPanelShowsDynamicParamsAndModelSectionsWithChildren) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    Floating3DInspectorPanel panel(nullptr, &control, nullptr);
    ASSERT_NE(panel.getWidget(), nullptr);

    std::vector<GtkWidget*> cards;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-card", cards);
    ASSERT_EQ(cards.size(), 9U);
    // dynamicParamsFrame is promoted to the top of the inspector body (cards[0])
    GtkWidget* dynamicParamsFrame = cards[0];
    GtkWidget* formulaSection = cards[6];
    GtkWidget* parametricSection = cards[7];
    GtkWidget* importSection = cards[8];

    // All conditional sections start hidden (no_show_all = TRUE)
    EXPECT_FALSE(gtk_widget_get_visible(dynamicParamsFrame));
    EXPECT_FALSE(gtk_widget_get_visible(formulaSection));
    EXPECT_FALSE(gtk_widget_get_visible(parametricSection));
    EXPECT_FALSE(gtk_widget_get_visible(importSection));

    // 1. coord-spherical with dynamic params -> dynamicParamsFrame & all child widgets visible
    {
        const auto msg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "coord-spherical",
            "title": "Spherical Coordinates",
            "params": [
                { "key": "r", "label": "Radius r", "type": "range", "min": 0.5, "max": 4.0, "step": 0.1, "value": 2.0 },
                { "key": "theta", "label": "Azimuth theta", "type": "range", "min": 0, "max": 360, "step": 5, "value": 45 },
                { "key": "phi", "label": "Polar phi", "type": "range", "min": 0, "max": 180, "step": 5, "value": 60 },
                { "key": "showProjections", "label": "Show Projections", "type": "bool", "value": true }
            ]
        })json");
        ASSERT_TRUE(msg.ok());
        panel.onWebMessage(*msg.value);

        expectWidgetTreeVisible(dynamicParamsFrame);
        GList* frameChildren = gtk_container_get_children(GTK_CONTAINER(dynamicParamsFrame));
        ASSERT_EQ(g_list_length(frameChildren), 2U);
        GtkWidget* dynamicParamsBox = GTK_WIDGET(g_list_nth_data(frameChildren, 1));
        GList* paramRows = gtk_container_get_children(GTK_CONTAINER(dynamicParamsBox));
        EXPECT_EQ(g_list_length(paramRows), 4U);
        g_list_free(paramRows);
        g_list_free(frameChildren);

        EXPECT_FALSE(gtk_widget_get_visible(formulaSection));
        EXPECT_FALSE(gtk_widget_get_visible(parametricSection));
        EXPECT_FALSE(gtk_widget_get_visible(importSection));
    }

    // 2. surf-plotter -> formulaSection & children visible, others hidden
    {
        const auto msg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "surf-plotter",
            "title": "3D Function Plotter",
            "formula": "sin(x) * cos(y)",
            "params": []
        })json");
        ASSERT_TRUE(msg.ok());
        panel.onWebMessage(*msg.value);

        EXPECT_FALSE(gtk_widget_get_visible(dynamicParamsFrame));
        expectWidgetTreeVisible(formulaSection);
        EXPECT_FALSE(gtk_widget_get_visible(parametricSection));
        EXPECT_FALSE(gtk_widget_get_visible(importSection));
    }

    // 3. surf-parametric -> parametricSection & children visible, others hidden
    {
        const auto msg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "surf-parametric",
            "title": "Parametric Surface",
            "parametric": {
                "fx": "(1.5+0.5*cos(v))*cos(u)",
                "fy": "0.5*sin(v)",
                "fz": "(1.5+0.5*cos(v))*sin(u)",
                "uMin": 0, "uMax": 6.2832, "vMin": 0, "vMax": 6.2832
            },
            "params": []
        })json");
        ASSERT_TRUE(msg.ok());
        panel.onWebMessage(*msg.value);

        EXPECT_FALSE(gtk_widget_get_visible(dynamicParamsFrame));
        EXPECT_FALSE(gtk_widget_get_visible(formulaSection));
        expectWidgetTreeVisible(parametricSection);
        EXPECT_FALSE(gtk_widget_get_visible(importSection));
    }

    // 4. custom-model -> importSection & children visible, others hidden
    {
        const auto msg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "custom-model",
            "title": "Custom 3D Model",
            "params": []
        })json");
        ASSERT_TRUE(msg.ok());
        panel.onWebMessage(*msg.value);

        EXPECT_FALSE(gtk_widget_get_visible(dynamicParamsFrame));
        EXPECT_FALSE(gtk_widget_get_visible(formulaSection));
        EXPECT_FALSE(gtk_widget_get_visible(parametricSection));
        expectWidgetTreeVisible(importSection);
    }
}

TEST(Floating3DOverlayAndDrawerTest, GenericControlsInspectorModeRendersReusesAndRestores3D) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    Floating3DOverlayController overlayCtrl(nullptr, &control, nullptr);
    Floating3DInspectorPanel panel(nullptr, &control, &overlayCtrl);
    ASSERT_NE(panel.getWidget(), nullptr);
    panel.showForOverlay("Periodic Studio");

    // Preserve exact .sersif-3d-card count == 9U invariant
    std::vector<GtkWidget*> cards3d;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-card", cards3d);
    ASSERT_EQ(cards3d.size(), 9U);

    // Put panel inside a realized top-level window so focus protection (gtk_widget_has_focus) can be tested
    GtkWidget* hostWin = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_container_add(GTK_CONTAINER(hostWin), panel.getWidget());
    gtk_widget_show(hostWin);
    while (g_main_context_iteration(nullptr, FALSE)) {
    }

    const std::string controlsMeta1 = R"json({
        "type": "modelMetadata",
        "ready": true,
        "extensionId": "sersif.periodic-table",
        "modelId": "periodic-properties",
        "title": "Periodic Studio",
        "inspectorMode": "controls",
        "hint": "Click element • Double-click to isolate atom",
        "activeTab": "properties",
        "tabs": [
            { "id": "properties", "label": "Properties" },
            { "id": "orbitals", "label": "Orbitals" }
        ],
        "sections": [
            {
                "id": "filters",
                "title": "SEARCH & FILTERS",
                "icon": "search",
                "items": [
                    { "key": "isolateElement", "type": "button", "label": "Isolate Element", "action": "isolateElement", "primary": true },
                    { "key": "search", "type": "search", "label": "Search", "placeholder": "Name or symbol", "value": "Hydro" },
                    { "key": "formula", "type": "text", "label": "Formula", "placeholder": "e.g. H2O", "value": "H2O", "live": true },
                    { "key": "filterCategory", "type": "select", "label": "Category", "value": "noble", "options": [
                        { "value": "all", "label": "All" },
                        { "value": "noble", "label": "Noble Gas" }
                    ]},
                    { "key": "wide", "type": "pills", "label": "Layout", "value": "18", "options": [
                        { "value": "18", "label": "18 Cols" },
                        { "value": "32", "label": "32 Cols" }
                    ]},
                    { "key": "tempK", "type": "range", "label": "Temperature", "min": 0, "max": 6000, "step": 1, "unit": "K", "value": 298 },
                    { "key": "showFrame", "type": "bool", "label": "Show Frame", "value": true },
                    { "key": "tempPresets", "type": "presets", "label": "Quick Temp", "targetKey": "tempK", "options": [
                        { "value": 0, "label": "0 K" },
                        { "value": 298, "label": "298 K" },
                        { "value": 1, "label": "Step", "action": "stepElement" }
                    ]},
                    {
                        "key": "selectedElementInfo",
                        "type": "infoCard",
                        "title": "1 H — Hydrogen",
                        "badge": "Gas",
                        "rows": [
                            { "label": "Atomic Mass", "value": "1.008 u" },
                            { "label": "Config", "value": "1s1" },
                            { "label": "Phase", "value": "Gas" }
                        ]
                    }
                ]
            }
        ],
        "stampLabel": "Stamp Atom",
        "stampTargetKey": "stampTarget",
        "stampTarget": "elementCard",
        "stampTargets": [
            { "value": "fullTable", "label": "Full Table" },
            { "value": "elementCard", "label": "Element Card" }
        ],
        "resetLabel": "Reset Filters",
        "resetAction": "resetFilters"
    })json";

    const auto parsed1 = srb::json::parse(controlsMeta1);
    ASSERT_TRUE(parsed1.ok());
    panel.onWebMessage(*parsed1.value);

    // 1. All 9 .sersif-3d-card cards must be hidden; .sersif-ext-card & hintLbl must be visible
    for (GtkWidget* c: cards3d) {
        EXPECT_FALSE(gtk_widget_get_visible(c));
    }

    std::vector<GtkWidget*> extCards;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-ext-card", extCards);
    ASSERT_EQ(extCards.size(), 1U);
    expectWidgetTreeVisible(extCards[0]);

    std::vector<GtkWidget*> hints;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-hint", hints);
    ASSERT_EQ(hints.size(), 1U);
    EXPECT_TRUE(gtk_widget_get_visible(hints[0]));
    EXPECT_STREQ(gtk_label_get_text(GTK_LABEL(hints[0])), "Click element • Double-click to isolate atom");

    // 2. Verify rendered widgets across all control types
    GtkWidget* isolateBtn = findButtonWithLabel(panel.getWidget(), "Isolate Element");
    ASSERT_NE(isolateBtn, nullptr);
    EXPECT_TRUE(gtk_style_context_has_class(gtk_widget_get_style_context(isolateBtn), "sersif-3d-primary-btn"));

    GtkWidget* propTab = findButtonWithLabel(panel.getWidget(), "Properties");
    GtkWidget* orbTab = findButtonWithLabel(panel.getWidget(), "Orbitals");
    ASSERT_NE(propTab, nullptr);
    ASSERT_NE(orbTab, nullptr);
    EXPECT_TRUE(GTK_IS_TOGGLE_BUTTON(propTab));
    EXPECT_TRUE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(propTab)));
    EXPECT_FALSE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(orbTab)));

    GtkWidget* pill18 = findButtonWithLabel(extCards[0], "18 Cols");
    GtkWidget* pill32 = findButtonWithLabel(extCards[0], "32 Cols");
    ASSERT_NE(pill18, nullptr);
    ASSERT_NE(pill32, nullptr);
    EXPECT_TRUE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pill18)));
    EXPECT_FALSE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pill32)));

    std::vector<GtkWidget*> searchEntries;
    collectWidgetsMatching(extCards[0], [](GtkWidget* w) { return GTK_IS_SEARCH_ENTRY(w); }, searchEntries);
    ASSERT_EQ(searchEntries.size(), 1U);
    GtkWidget* searchEntry = searchEntries[0];
    EXPECT_STREQ(gtk_entry_get_text(GTK_ENTRY(searchEntry)), "Hydro");

    std::vector<GtkWidget*> textEntries;
    collectWidgetsMatching(
            extCards[0], [](GtkWidget* w) { return GTK_IS_ENTRY(w) && !GTK_IS_SEARCH_ENTRY(w); }, textEntries);
    ASSERT_EQ(textEntries.size(), 1U);
    GtkWidget* textEntry = textEntries[0];
    EXPECT_STREQ(gtk_entry_get_text(GTK_ENTRY(textEntry)), "H2O");

    std::vector<GtkWidget*> combos;
    collectWidgetsMatching(panel.getWidget(), [](GtkWidget* w) { return GTK_IS_COMBO_BOX_TEXT(w); }, combos);
    ASSERT_EQ(combos.size(), 2U);  // section select + footer stampTargetCombo
    GtkWidget* catCombo = combos[0];
    GtkWidget* stampCombo = combos[1];
    EXPECT_STREQ(gtk_combo_box_get_active_id(GTK_COMBO_BOX(catCombo)), "noble");
    EXPECT_STREQ(gtk_combo_box_get_active_id(GTK_COMBO_BOX(stampCombo)), "elementCard");
    EXPECT_TRUE(gtk_widget_get_visible(gtk_widget_get_parent(stampCombo)));

    std::vector<GtkWidget*> scales;
    collectWidgetsMatching(extCards[0], [](GtkWidget* w) { return GTK_IS_SCALE(w); }, scales);
    ASSERT_EQ(scales.size(), 1U);
    GtkWidget* tempScale = scales[0];
    EXPECT_NEAR(gtk_range_get_value(GTK_RANGE(tempScale)), 298.0, 1e-6);

    std::vector<GtkWidget*> switches;
    collectWidgetsMatching(extCards[0], [](GtkWidget* w) { return GTK_IS_SWITCH(w); }, switches);
    ASSERT_EQ(switches.size(), 1U);
    GtkWidget* frameSwitch = switches[0];
    EXPECT_TRUE(gtk_switch_get_active(GTK_SWITCH(frameSwitch)));

    std::vector<GtkWidget*> infoCards;
    collectWidgetsWithCssClass(extCards[0], "sersif-ext-info-card", infoCards);
    ASSERT_EQ(infoCards.size(), 1U);
    GtkWidget* infoCard = infoCards[0];
    {
        const auto infoTexts = collectLabelTexts(infoCard);
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "1 H — Hydrogen"), infoTexts.end());
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "Gas"), infoTexts.end());
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "Atomic Mass"), infoTexts.end());
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "1.008 u"), infoTexts.end());
    }

    std::vector<GtkWidget*> presets;
    collectWidgetsWithCssClass(extCards[0], "sersif-3d-preset", presets);
    ASSERT_EQ(presets.size(), 3U);

    GtkWidget* stampBtn = findButtonWithLabel(panel.getWidget(), "Stamp Atom");
    GtkWidget* resetBtn = findButtonWithLabel(panel.getWidget(), "Reset Filters");
    ASSERT_NE(stampBtn, nullptr);
    ASSERT_NE(resetBtn, nullptr);

    // 3. Keyed widget reuse + focus protection while typing ("studio" mode alias, empty hint hides hintLbl)
    gtk_widget_grab_focus(textEntry);
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    gtk_entry_set_text(GTK_ENTRY(textEntry), "H2SO4");

    const std::string controlsMeta2 = R"json({
        "type": "modelMetadata",
        "ready": true,
        "extensionId": "sersif.periodic-table",
        "modelId": "periodic-orbitals",
        "title": "Atom Explorer",
        "inspectorMode": "studio",
        "hint": "",
        "activeTab": "orbitals",
        "tabs": [
            { "id": "properties", "label": "Properties" },
            { "id": "orbitals", "label": "Orbitals" }
        ],
        "sections": [
            {
                "id": "filters",
                "title": "SEARCH & FILTERS",
                "icon": "search",
                "items": [
                    { "key": "isolateElement", "type": "button", "label": "Isolate Element", "action": "isolateElement", "primary": true },
                    { "key": "search", "type": "search", "label": "Search", "placeholder": "Name or symbol", "value": "Carbon" },
                    { "key": "formula", "type": "text", "label": "Formula", "placeholder": "e.g. H2O", "value": "CO2", "live": true },
                    { "key": "filterCategory", "type": "select", "label": "Category", "value": "all", "options": [
                        { "value": "all", "label": "All" },
                        { "value": "noble", "label": "Noble Gas" }
                    ]},
                    { "key": "wide", "type": "pills", "label": "Layout", "value": "32", "options": [
                        { "value": "18", "label": "18 Cols" },
                        { "value": "32", "label": "32 Cols" }
                    ]},
                    { "key": "tempK", "type": "range", "label": "Temperature", "min": 0, "max": 6000, "step": 1, "unit": "K", "value": 1200 },
                    { "key": "showFrame", "type": "bool", "label": "Show Frame", "value": false },
                    { "key": "tempPresets", "type": "presets", "label": "Quick Temp", "targetKey": "tempK", "options": [
                        { "value": 0, "label": "0 K" },
                        { "value": 298, "label": "298 K" },
                        { "value": 1, "label": "Step", "action": "stepElement" }
                    ]},
                    {
                        "key": "selectedElementInfo",
                        "type": "infoCard",
                        "title": "6 C — Carbon",
                        "badge": "Solid",
                        "rows": [
                            { "label": "Atomic Mass", "value": "12.011 u" },
                            { "label": "Config", "value": "[He] 2s2 2p2" }
                        ]
                    }
                ]
            }
        ],
        "stampLabel": "Stamp Atom",
        "stampTargetKey": "stampTarget",
        "stampTarget": "fullTable",
        "stampTargets": [
            { "value": "fullTable", "label": "Full Table" },
            { "value": "elementCard", "label": "Element Card" }
        ],
        "resetLabel": "Reset Filters",
        "resetAction": "resetFilters"
    })json";

    const auto parsed2 = srb::json::parse(controlsMeta2);
    ASSERT_TRUE(parsed2.ok());
    panel.onWebMessage(*parsed2.value);

    EXPECT_FALSE(gtk_widget_get_visible(hints[0]));

    // Verify exact widget instances were reused (not destroyed/rebuilt)
    std::vector<GtkWidget*> extCardsAfter;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-ext-card", extCardsAfter);
    ASSERT_EQ(extCardsAfter.size(), 1U);
    EXPECT_EQ(extCardsAfter[0], extCards[0]);

    std::vector<GtkWidget*> infoCardsAfter;
    collectWidgetsWithCssClass(extCardsAfter[0], "sersif-ext-info-card", infoCardsAfter);
    ASSERT_EQ(infoCardsAfter.size(), 1U);
    EXPECT_EQ(infoCardsAfter[0], infoCard);

    if (gtk_widget_has_focus(textEntry)) {
        EXPECT_STREQ(gtk_entry_get_text(GTK_ENTRY(textEntry)), "H2SO4");
    }
    EXPECT_STREQ(gtk_entry_get_text(GTK_ENTRY(searchEntry)), "Carbon");
    EXPECT_STREQ(gtk_combo_box_get_active_id(GTK_COMBO_BOX(catCombo)), "all");
    EXPECT_STREQ(gtk_combo_box_get_active_id(GTK_COMBO_BOX(stampCombo)), "fullTable");
    EXPECT_TRUE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(orbTab)));
    EXPECT_TRUE(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pill32)));
    EXPECT_NEAR(gtk_range_get_value(GTK_RANGE(tempScale)), 1200.0, 1e-6);
    EXPECT_FALSE(gtk_switch_get_active(GTK_SWITCH(frameSwitch)));

    {
        const auto infoTexts = collectLabelTexts(infoCard);
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "6 C — Carbon"), infoTexts.end());
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "Solid"), infoTexts.end());
        EXPECT_NE(std::find(infoTexts.begin(), infoTexts.end(), "12.011 u"), infoTexts.end());
        EXPECT_EQ(std::find(infoTexts.begin(), infoTexts.end(), "Phase"), infoTexts.end());
    }

    // Exercise interactive signals safely
    gtk_button_clicked(GTK_BUTTON(isolateBtn));
    gtk_button_clicked(GTK_BUTTON(presets[0]));
    gtk_button_clicked(GTK_BUTTON(presets[2]));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(propTab), TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pill18), TRUE);
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(catCombo), "noble");
    gtk_range_set_value(GTK_RANGE(tempScale), 500.0);
    gtk_switch_set_active(GTK_SWITCH(frameSwitch), TRUE);
    gtk_button_clicked(GTK_BUTTON(resetBtn));
    gtk_button_clicked(GTK_BUTTON(stampBtn));

    // 4. Switching back to "3d" mode restores 3D cards, default 3D hint, and 3D footer labels
    const auto parsed3d = srb::json::parse(R"json({
        "type": "modelMetadata",
        "modelId": "surf-plotter",
        "title": "3D Function Plotter",
        "inspectorMode": "3d",
        "formula": "x^2 - y^2",
        "params": []
    })json");
    ASSERT_TRUE(parsed3d.ok());
    panel.onWebMessage(*parsed3d.value);

    EXPECT_TRUE(gtk_widget_get_visible(hints[0]));
    EXPECT_STREQ(gtk_label_get_text(GTK_LABEL(hints[0])), "Drag 3D shape on board to rotate 360° • Scroll to zoom");
    for (size_t i = 1; i <= 5; ++i) {
        expectWidgetTreeVisible(cards3d[i]);
    }
    expectWidgetTreeVisible(cards3d[6]);  // formulaSection
    EXPECT_FALSE(gtk_widget_get_visible(cards3d[0]));
    EXPECT_FALSE(gtk_widget_get_visible(cards3d[7]));
    EXPECT_FALSE(gtk_widget_get_visible(cards3d[8]));
    EXPECT_FALSE(gtk_widget_get_visible(gtk_widget_get_parent(stampCombo)));
    EXPECT_NE(findButtonWithLabel(panel.getWidget(), "Reset View"), nullptr);
    EXPECT_NE(findButtonWithLabel(panel.getWidget(), "Stamp 2D Image"), nullptr);

    // Detach panel.getWidget() before destroying hostWin so ~Floating3DInspectorPanel() owns rootHost teardown
    gtk_container_remove(GTK_CONTAINER(hostWin), panel.getWidget());
    gtk_widget_destroy(hostWin);
}

TEST(Floating3DOverlayAndDrawerTest, SingleEntryStudioDrawerBackButtonCloseAndMultiShapePreserved) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_NE(control.getSettings(), nullptr);
    control.getSettings()->setPreferredLocale("en");

    const std::string singleExtId = "sersif.unit-test-single-studio";
    const std::string singleManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-single-studio",
        "version": "1.1.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Periodic Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "periodic-table-studio",
                    "label": { "en": "Periodic Table Studio" },
                    "command": "openPeriodicTable",
                    "webviewEntry": "web/index.html",
                    "defaultWidth": 900,
                    "defaultHeight": 520
                }
            ]
        }
    })json";

    const std::string multiExtId = "sersif.unit-test-multi-3d";
    const std::string multiManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-multi-3d",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Multi 3D" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "cube", "label": { "en": "Cube" }, "webviewEntry": "web/viewer.html?model=cube", "group": "solids" },
                { "id": "sphere", "label": { "en": "Sphere" }, "webviewEntry": "web/viewer.html?model=sphere", "group": "solids" }
            ]
        }
    })json";

    ScopedTestExtensionGuard singleGuard(control.getExtensionService(), singleExtId, singleManifest);
    ScopedTestExtensionGuard multiGuard(control.getExtensionService(), multiExtId, multiManifest);

    Floating3DOverlayController overlayCtrl(nullptr, &control, nullptr);
    ExtensionShapesDrawer drawer(nullptr, &control, &overlayCtrl);
    Floating3DInspectorPanel panel(nullptr, &control, &overlayCtrl);
    drawer.attachInspectorPanel(&panel);

    std::vector<GtkWidget*> backBtns;
    collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-back-btn", backBtns);
    ASSERT_EQ(backBtns.size(), 1U);
    GtkWidget* backBtn = backBtns[0];

    GtkStack* stack = findFirstStack(drawer.getWidget());
    ASSERT_NE(stack, nullptr);

    // Capture overlay launch requests from SersifExtensionService::openShapeWebview
    std::vector<srb::ext::WebviewLaunchRequest> launchRequests;
    control.getExtensionService()->setOverlayLaunchCallback(
            [&](const srb::ext::WebviewLaunchRequest& req, std::string*) {
                launchRequests.push_back(req);
                panel.showForOverlay(req.title);
                return true;
            });

    // 1. Single-entry studio toggleForExtension: hides backBtn, launches studio directly without 1-tile shapes page
    drawer.toggleForExtension(singleExtId);
    ASSERT_EQ(launchRequests.size(), 1U);
    EXPECT_EQ(launchRequests[0].extensionId, singleExtId);
    EXPECT_EQ(launchRequests[0].entry, "web/index.html");
    EXPECT_DOUBLE_EQ(launchRequests[0].defaultWidth, 900.0);
    EXPECT_DOUBLE_EQ(launchRequests[0].defaultHeight, 520.0);
    EXPECT_EQ(drawer.getActiveExtensionId(), singleExtId);
    EXPECT_TRUE(drawer.isOpen());
    EXPECT_STREQ(gtk_stack_get_visible_child_name(stack), "inspector");
    EXPECT_FALSE(gtk_widget_get_visible(backBtn));

    // 2. Single-entry hidePanel() (onHideCb) closes drawer completely instead of showing 1-tile "shapes" view
    panel.hidePanel();
    EXPECT_FALSE(drawer.isOpen());

    // 3. Multi-shape extension keeps backBtn visible and switches back to "shapes" on hidePanel()
    drawer.syncForOverlayExtension(multiExtId);
    panel.showForOverlay("Multi 3D");
    EXPECT_TRUE(drawer.isOpen());
    EXPECT_STREQ(gtk_stack_get_visible_child_name(stack), "inspector");
    EXPECT_TRUE(gtk_widget_get_visible(backBtn));

    panel.hidePanel();
    EXPECT_TRUE(drawer.isOpen());
    EXPECT_STREQ(gtk_stack_get_visible_child_name(stack), "shapes");

    // 4. Explicit setShowBackButton & modelMetadata showBackButton overrides
    panel.showForOverlay("Multi 3D");
    EXPECT_TRUE(gtk_widget_get_visible(backBtn));
    panel.setShowBackButton(false);
    EXPECT_FALSE(gtk_widget_get_visible(backBtn));
    panel.setShowBackButton(true);
    EXPECT_TRUE(gtk_widget_get_visible(backBtn));

    const auto hideBackMsg = srb::json::parse(R"json({
        "type": "modelMetadata",
        "modelId": "cube",
        "showBackButton": false
    })json");
    ASSERT_TRUE(hideBackMsg.ok());
    panel.onWebMessage(*hideBackMsg.value);
    EXPECT_FALSE(gtk_widget_get_visible(backBtn));

    control.getExtensionService()->setOverlayLaunchCallback(nullptr);
}

TEST(Floating3DOverlayAndDrawerTest, ViewportClampedProjectionAppContextAndCommandPaletteSizeInheritance) {
    // 1. Viewport-clamped 150% DPI / post-drawer projection check (1280x720 logical, 272px docked drawer -> 1008px avail)
    {
        const double ovAllocW = 1280.0 - 272.0;  // 1008 px after drawer docks
        const double ovAllocH = 660.0;
        const double zoom = 1.0;
        const double pageW = 842.0;
        const double pageH = 595.0;
        const double targetW = std::min(900.0, ovAllocW * 0.94);
        const double targetH = std::min(520.0, ovAllocH * 0.92);

        PageAnchor anchor;
        anchor.pageNo = 0;
        anchor.pageWidth = std::min(targetW / zoom, pageW * 0.94);
        anchor.pageHeight = std::min(targetH / zoom, pageH * 0.92);
        anchor.pageX = std::clamp((pageW - anchor.pageWidth) * 0.5, 0.0, pageW - anchor.pageWidth);
        anchor.pageY = std::clamp((pageH - anchor.pageHeight) * 0.5, 0.0, pageH - anchor.pageHeight);
        anchor.valid = true;

        const auto r = projectPageAnchorToOverlay(anchor, zoom, 80.0, 20.0, 0.0, 0.0, 0, 0,
                                                  static_cast<int>(ovAllocW), static_cast<int>(ovAllocH));
        EXPECT_TRUE(r.visibleInViewport);
        EXPECT_GE(r.overlayX, 0);
        EXPECT_LE(r.overlayX + r.overlayW, static_cast<int>(ovAllocW));
        EXPECT_EQ(r.clipW, r.overlayW);
        EXPECT_EQ(r.clipH, r.overlayH);
    }

    // 2. Floating3DOverlayController DocumentListener + theme + locale airspace updates
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_NE(control.getSettings(), nullptr);
    {
        Floating3DOverlayController ctrl(nullptr, &control, nullptr);
        ctrl.documentChanged(DOCUMENT_CHANGE_COMPLETE);
        ctrl.pageChanged(0);
        ctrl.pageSelected(0);
        srb::webview::WebViewThemeVars tv;
        tv.isLight = true;
        ctrl.updateTheme(tv);
        control.getSettings()->setPreferredLocale("ar");
        ctrl.updateAirspaceVisibility();
        control.getSettings()->setPreferredLocale("en");
        ctrl.updateAirspaceVisibility();
    }

    // 3. SersifExtensionService commandPalette webviewEntry inheriting shapesMenu[0] defaultWidth/defaultHeight
    const std::string singleExtId = "sersif.unit-test-cmd-inherit";
    const std::string singleManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-cmd-inherit",
        "version": "1.1.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Periodic Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "periodic-table-studio",
                    "label": { "en": "Periodic Studio" },
                    "command": "openPeriodicTable",
                    "webviewEntry": "web/index.html",
                    "defaultWidth": 900,
                    "defaultHeight": 520
                }
            ],
            "commandPalette": [
                {
                    "command": "openPeriodicTable",
                    "title": { "en": "Open Periodic Studio" },
                    "action": "shapesDrawer"
                },
                {
                    "command": "openSpectraTab",
                    "title": { "en": "Periodic Spectra" },
                    "webviewEntry": "web/index.html?tab=spectra"
                }
            ]
        }
    })json";

    const std::string multiExtId = "sersif.unit-test-cmd-multi";
    const std::string multiManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-cmd-multi",
        "version": "1.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Multi Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "wave",
                    "label": { "en": "Wave" },
                    "webviewEntry": "web/viewer.html?model=wave",
                    "defaultWidth": 640,
                    "defaultHeight": 480
                },
                {
                    "id": "cube",
                    "label": { "en": "Cube" },
                    "webviewEntry": "web/viewer.html?model=cube",
                    "defaultWidth": 420,
                    "defaultHeight": 360
                }
            ],
            "commandPalette": [
                {
                    "command": "openWaveCmd",
                    "title": { "en": "Open Wave" },
                    "webviewEntry": "web/viewer.html?model=wave"
                },
                {
                    "command": "openUnmatchedCmd",
                    "title": { "en": "Open Other" },
                    "webviewEntry": "web/other.html"
                }
            ]
        }
    })json";

    ScopedTestExtensionGuard singleGuard(control.getExtensionService(), singleExtId, singleManifest);
    ScopedTestExtensionGuard multiGuard(control.getExtensionService(), multiExtId, multiManifest);

    std::vector<srb::ext::WebviewLaunchRequest> captured;
    std::vector<std::string> drawerToggled;
    control.getExtensionService()->setOverlayLaunchCallback(
            [&](const srb::ext::WebviewLaunchRequest& req, std::string*) {
                captured.push_back(req);
                return true;
            });
    control.getExtensionService()->setShapesDrawerToggleCallback(
            [&](std::string_view extId) { drawerToggled.emplace_back(extId); });

    std::string err;
    EXPECT_TRUE(control.getExtensionService()->executeCommand(singleExtId, "openPeriodicTable",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_EQ(drawerToggled.size(), 1U);
    EXPECT_EQ(drawerToggled[0], singleExtId);

    // Single-entry studio commandPalette webviewEntry inherits shapesMenu[0] 900x520
    EXPECT_TRUE(control.getExtensionService()->executeCommand(singleExtId, "openSpectraTab",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_EQ(captured.size(), 1U);
    EXPECT_EQ(captured[0].entry, "web/index.html?tab=spectra");
    EXPECT_DOUBLE_EQ(captured[0].defaultWidth, 900.0);
    EXPECT_DOUBLE_EQ(captured[0].defaultHeight, 520.0);

    // Multi-entry matching webviewEntry inherits matched shape dimensions (640x480)
    EXPECT_TRUE(control.getExtensionService()->executeCommand(multiExtId, "openWaveCmd",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_EQ(captured.size(), 2U);
    EXPECT_DOUBLE_EQ(captured[1].defaultWidth, 640.0);
    EXPECT_DOUBLE_EQ(captured[1].defaultHeight, 480.0);

    // Multi-entry unmatched webviewEntry falls back to default 460x380
    EXPECT_TRUE(control.getExtensionService()->executeCommand(multiExtId, "openUnmatchedCmd",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_EQ(captured.size(), 3U);
    EXPECT_DOUBLE_EQ(captured[2].defaultWidth, 460.0);
    EXPECT_DOUBLE_EQ(captured[2].defaultHeight, 380.0);

    control.getExtensionService()->setOverlayLaunchCallback(nullptr);
    control.getExtensionService()->setShapesDrawerToggleCallback(nullptr);
}

TEST(Floating3DOverlayAndDrawerTest, FloatingSelectionBarSingleEntryStudioEditIn3DFallback) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    Document* doc = control.getDocument();
    auto page = std::make_shared<SrbPage>(595.0, 842.0);
    doc->lock();
    doc->addPage(page);
    doc->unlock();
    Layer* layer = page->getSelectedLayer();
    ASSERT_NE(layer, nullptr);

    const std::string extId = "sersif.unit-test-periodic-fsb";
    const std::string manifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-periodic-fsb",
        "version": "1.1.0",
        "targetPlatform": "universal",
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "periodic-table-studio",
                    "label": { "en": "Periodic Studio" },
                    "webviewEntry": "web/index.html",
                    "defaultWidth": 900,
                    "defaultHeight": 520
                }
            ]
        }
    })json";
    ScopedTestExtensionGuard extGuard(control.getExtensionService(), extId, manifest);

    GtkWidget* overlay = gtk_overlay_new();
    g_object_ref_sink(overlay);
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(overlay), sw);
    ScrollHandling scrollHandling(GTK_SCROLLED_WINDOW(sw));
    auto boardView = std::make_unique<BoardView>(sw, &control, &scrollHandling);
    control.fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);

    auto bar = std::make_unique<FloatingSelectionBar>(nullptr, GTK_OVERLAY(overlay), boardView.get());
    std::vector<GtkWidget*> edit3dButtons;
    collectWidgetsWithCssClass(overlay, "sersif-fsb-edit3d-btn", edit3dButtons);
    ASSERT_EQ(edit3dButtons.size(), 1U);
    GtkWidget* btnEdit3D = edit3dButtons[0];

    static const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    auto img = std::make_unique<Image>();
    img->setImage(std::string(reinterpret_cast<const char*>(kPng.data()), kPng.size()));
    img->setTransformation({120.0, 0.0, 0.0, 120.0, {40.0, 40.0}});
    // modelId ("periodic-properties") intentionally differs from shapesMenu[0].id ("periodic-table-studio")
    img->setExtensionMetadata(
            R"({"extensionId":"sersif.unit-test-periodic-fsb","modelId":"periodic-properties","tab":"properties","z":6})");
    Image* imgPtr = img.get();
    doc->lock();
    layer->addElement(std::move(img));
    doc->unlock();

    SrbPageView* pv = boardView->getViewFor(0);
    ASSERT_NE(pv, nullptr);
    auto sel = SelectionFactory::createFromElementOnActiveLayer(&control, page, pv, imgPtr);
    boardView->setSelection(sel.release());
    EXPECT_TRUE(gtk_widget_get_visible(btnEdit3D));

    // Safe click guard when MainWindow is absent
    gtk_button_clicked(GTK_BUTTON(btnEdit3D));

    boardView->clearSelection();
    bar.reset();
    boardView.reset();
    gtk_widget_destroy(overlay);
    g_object_unref(overlay);
}

TEST(Floating3DOverlayAndDrawerTest, ExtensionManifestAndServiceInspectorModePropagation) {
    // 1. Parse all valid inspectorMode values + unknown fallback to "" on shapesMenu & commandPalette
    const std::string manifestJson = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-insp-modes",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Inspector Modes Test" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "m-3d", "label": { "en": "3D" }, "webviewEntry": "web/index.html?m=3d", "inspectorMode": "3d", "defaultWidth": 420, "defaultHeight": 360 },
                { "id": "m-controls", "label": { "en": "Controls" }, "webviewEntry": "web/index.html?m=controls", "inspectorMode": "controls", "defaultWidth": 640, "defaultHeight": 480 },
                { "id": "m-studio", "label": { "en": "Studio" }, "webviewEntry": "web/index.html?m=studio", "inspectorMode": "studio" },
                { "id": "m-none", "label": { "en": "None" }, "webviewEntry": "web/index.html?m=none", "inspectorMode": "none", "command": "openNoneShape", "defaultWidth": 1180, "defaultHeight": 640 },
                { "id": "m-unknown", "label": { "en": "Unknown" }, "webviewEntry": "web/index.html?m=unk", "inspectorMode": "floating-custom-unknown" },
                { "id": "m-omitted", "label": { "en": "Omitted" }, "webviewEntry": "web/index.html?m=omit" }
            ],
            "commandPalette": [
                { "command": "cmd3d", "title": { "en": "Cmd 3D" }, "webviewEntry": "web/index.html?c=3d", "inspectorMode": "3d" },
                { "command": "cmdControls", "title": { "en": "Cmd Controls" }, "webviewEntry": "web/index.html?c=controls", "inspectorMode": "controls" },
                { "command": "cmdStudio", "title": { "en": "Cmd Studio" }, "webviewEntry": "web/index.html?c=studio", "inspectorMode": "studio" },
                { "command": "cmdNone", "title": { "en": "Cmd None" }, "webviewEntry": "web/index.html?c=none", "inspectorMode": "none" },
                { "command": "cmdUnknown", "title": { "en": "Cmd Unknown" }, "webviewEntry": "web/index.html?c=unk", "inspectorMode": "sidebar-invalid" },
                { "command": "cmdMatchNone", "title": { "en": "Match None" }, "webviewEntry": "web/index.html?m=none" }
            ]
        }
    })json";

    const auto parsed = srb::ext::parseExtensionManifest(manifestJson);
    ASSERT_TRUE(parsed.ok()) << parsed.error;
    ASSERT_EQ(parsed.manifest->contributes.shapesMenu.size(), 6U);
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[0].inspectorMode, "3d");
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[1].inspectorMode, "controls");
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[2].inspectorMode, "studio");
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[3].inspectorMode, "none");
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[4].inspectorMode, "");
    EXPECT_EQ(parsed.manifest->contributes.shapesMenu[5].inspectorMode, "");

    ASSERT_EQ(parsed.manifest->contributes.commandPalette.size(), 6U);
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[0].inspectorMode, "3d");
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[1].inspectorMode, "controls");
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[2].inspectorMode, "studio");
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[3].inspectorMode, "none");
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[4].inspectorMode, "");
    EXPECT_EQ(parsed.manifest->contributes.commandPalette[5].inspectorMode, "");

    // 2. SersifExtensionService propagation in openShapeWebview & inheritance in executeCommand
    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_NE(control.getExtensionService(), nullptr);

    const std::string singleNoneExtId = "sersif.unit-test-single-none";
    const std::string singleNoneManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-single-none",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Periodic Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "periodic-table-studio",
                    "label": { "en": "Periodic Studio" },
                    "command": "openPeriodicTable",
                    "webviewEntry": "web/index.html",
                    "inspectorMode": "none",
                    "defaultWidth": 1180,
                    "defaultHeight": 640
                }
            ],
            "commandPalette": [
                {
                    "command": "openElectronsTab",
                    "title": { "en": "Electrons" },
                    "webviewEntry": "web/index.html?tab=orbitals"
                },
                {
                    "command": "openWithControlsOverride",
                    "title": { "en": "Controls Override" },
                    "webviewEntry": "web/index.html?tab=controls",
                    "inspectorMode": "controls"
                }
            ]
        }
    })json";

    ScopedTestExtensionGuard multiGuard(control.getExtensionService(), parsed.manifest->id, manifestJson);
    ScopedTestExtensionGuard singleNoneGuard(control.getExtensionService(), singleNoneExtId, singleNoneManifest);

    std::vector<srb::ext::WebviewLaunchRequest> captured;
    control.getExtensionService()->setOverlayLaunchCallback(
            [&](const srb::ext::WebviewLaunchRequest& req, std::string*) {
                captured.push_back(req);
                return true;
            });

    std::string err;
    for (const auto& sh: parsed.manifest->contributes.shapesMenu) {
        ASSERT_TRUE(control.getExtensionService()->openShapeWebview(parsed.manifest->id, sh, &err)) << err;
    }
    ASSERT_EQ(captured.size(), 6U);
    EXPECT_EQ(captured[0].inspectorMode, "3d");
    EXPECT_EQ(captured[1].inspectorMode, "controls");
    EXPECT_EQ(captured[2].inspectorMode, "studio");
    EXPECT_EQ(captured[3].inspectorMode, "none");
    EXPECT_EQ(captured[4].inspectorMode, "");
    EXPECT_EQ(captured[5].inspectorMode, "");

    captured.clear();
    // Multi-entry commandPalette matching webviewEntry inherits "none" + dimensions
    EXPECT_TRUE(control.getExtensionService()->executeCommand(parsed.manifest->id, "cmdMatchNone",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    // Multi-entry commandPalette unmatched webviewEntry falls back to ""
    EXPECT_TRUE(control.getExtensionService()->executeCommand(parsed.manifest->id, "cmdUnknown",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    // Shape command on single-entry "none" extension
    EXPECT_TRUE(control.getExtensionService()->executeCommand(singleNoneExtId, "openPeriodicTable",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    // Single-entry commandPalette entry omitting inspectorMode inherits "none" + 1180x640
    EXPECT_TRUE(control.getExtensionService()->executeCommand(singleNoneExtId, "openElectronsTab",
                                                              srb::json::JsonValue::object(), &err))
            << err;
    // Explicit commandPalette inspectorMode overrides shapesMenu[0]
    EXPECT_TRUE(control.getExtensionService()->executeCommand(singleNoneExtId, "openWithControlsOverride",
                                                              srb::json::JsonValue::object(), &err))
            << err;

    ASSERT_EQ(captured.size(), 5U);
    EXPECT_EQ(captured[0].inspectorMode, "none");
    EXPECT_DOUBLE_EQ(captured[0].defaultWidth, 1180.0);
    EXPECT_DOUBLE_EQ(captured[0].defaultHeight, 640.0);
    EXPECT_EQ(captured[1].inspectorMode, "");
    EXPECT_EQ(captured[2].inspectorMode, "none");
    EXPECT_DOUBLE_EQ(captured[2].defaultWidth, 1180.0);
    EXPECT_EQ(captured[3].inspectorMode, "none");
    EXPECT_DOUBLE_EQ(captured[3].defaultWidth, 1180.0);
    EXPECT_DOUBLE_EQ(captured[3].defaultHeight, 640.0);
    EXPECT_EQ(captured[4].inspectorMode, "controls");
    EXPECT_DOUBLE_EQ(captured[4].defaultWidth, 1180.0);

    control.getExtensionService()->setOverlayLaunchCallback(nullptr);
}

TEST(Floating3DOverlayAndDrawerTest, InspectorPanelNoInspectorModeHidesPanelAndPreserves3DCards) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    // 1. Standalone panel: "none" calls hidePanel() and hides rootHost while preserving 9U .sersif-3d-card
    {
        Floating3DInspectorPanel panel(nullptr, &control, nullptr);
        ASSERT_NE(panel.getWidget(), nullptr);

        std::vector<GtkWidget*> cards3d;
        collectWidgetsWithCssClass(panel.getWidget(), "sersif-3d-card", cards3d);
        ASSERT_EQ(cards3d.size(), 9U);

        panel.showForOverlay("Periodic Studio");
        EXPECT_TRUE(gtk_widget_get_visible(panel.getWidget()));

        const auto ctrlMsg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "periodic-controls",
            "title": "Periodic Controls",
            "inspectorMode": "controls",
            "sections": [
                { "id": "s1", "title": "S1", "items": [ { "key": "k1", "type": "bool", "label": "Flag", "value": true } ] }
            ]
        })json");
        ASSERT_TRUE(ctrlMsg.ok());
        panel.onWebMessage(*ctrlMsg.value);

        std::vector<GtkWidget*> extCards;
        collectWidgetsWithCssClass(panel.getWidget(), "sersif-ext-card", extCards);
        ASSERT_EQ(extCards.size(), 1U);
        EXPECT_TRUE(gtk_widget_get_visible(extCards[0]));
        for (GtkWidget* c: cards3d) {
            EXPECT_FALSE(gtk_widget_get_visible(c));
        }

        // Transition to "none" -> hides standalone panel, neither 3D nor ext cards remain visible
        const auto noneMsg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "periodic-table-studio",
            "title": "Periodic Studio",
            "inspectorMode": "none"
        })json");
        ASSERT_TRUE(noneMsg.ok());
        panel.onWebMessage(*noneMsg.value);
        EXPECT_FALSE(gtk_widget_get_visible(panel.getWidget()));
        for (GtkWidget* c: cards3d) {
            EXPECT_FALSE(gtk_widget_get_visible(c));
        }

        // Transition back to "3d" preserves 9U .sersif-3d-card invariant & shows 3D sections
        panel.showForOverlay("3D Function Plotter");
        const auto msg3d = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "surf-plotter",
            "title": "3D Function Plotter",
            "inspectorMode": "3d",
            "formula": "sin(x) * cos(y)",
            "params": []
        })json");
        ASSERT_TRUE(msg3d.ok());
        panel.onWebMessage(*msg3d.value);

        EXPECT_TRUE(gtk_widget_get_visible(panel.getWidget()));
        GtkWidget* sectionsBox = gtk_widget_get_parent(extCards[0]);
        ASSERT_NE(sectionsBox, nullptr);
        GtkWidget* controlsRootBox = gtk_widget_get_parent(sectionsBox);
        ASSERT_NE(controlsRootBox, nullptr);
        EXPECT_FALSE(gtk_widget_get_visible(controlsRootBox));
        for (size_t i = 1; i <= 6; ++i) {
            expectWidgetTreeVisible(cards3d[i]);
        }
    }

    // 2. Embedded panel inside drawer: "inspectorMode": "none" invokes onHideCb
    {
        Floating3DInspectorPanel embeddedPanel(nullptr, &control, nullptr);
        int hideCalls = 0;
        embeddedPanel.setEmbeddedCallbacks([]() {}, []() {}, [&]() { ++hideCalls; }, []() {});
        embeddedPanel.showForOverlay("Studio");
        const auto noneMsg = srb::json::parse(R"json({
            "type": "modelMetadata",
            "modelId": "periodic-table-studio",
            "inspectorMode": "none"
        })json");
        ASSERT_TRUE(noneMsg.ok());
        embeddedPanel.onWebMessage(*noneMsg.value);
        EXPECT_EQ(hideCalls, 1);
    }
}

TEST(Floating3DOverlayAndDrawerTest, NoInspectorDrawerToggleFullBoardAnchorStampAndEscapeLifecycle) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }
    if (GtkIconTheme* theme = gtk_icon_theme_get_default()) {
        if (GdkPixbuf* pb = gtk_icon_theme_load_icon(theme, "image-missing", 16, GTK_ICON_LOOKUP_USE_BUILTIN, nullptr)) {
            g_object_unref(pb);
        } else {
            GTEST_SKIP() << "GTK icon theme cannot decode 'image-missing' in this environment";
        }
    } else {
        GTEST_SKIP() << "GTK icon theme unavailable in headless environment";
    }

    SettingsFileGuard settingsGuard;
    GladeSearchpath gladePath = createTestGladeSearchpath();

    GtkApplication* app = gtk_application_new("ma.sersifacademie.sersifboard.unit.noinspector", G_APPLICATION_NON_UNIQUE);
    ASSERT_NE(app, nullptr);
    g_application_register(G_APPLICATION(app), nullptr, nullptr);

    auto control = std::make_unique<Control>(G_APPLICATION(app), &gladePath);
    control->getSettings()->setMainWndMaximized(false);
    control->getSettings()->setMainWndSize(1280, 720);
    control->getSettings()->setSidebarVisible(false);
    control->getSettings()->setSersifVscodeAutoSave(false);
    control->getSettings()->setPreferredLocale("en");

    // Start with A4 Portrait (595.28 x 841.89)
    {
        auto portraitPage = std::make_shared<SrbPage>(595.28, 841.89);
        control->getDocument()->lock();
        control->getDocument()->addPage(portraitPage);
        control->getDocument()->unlock();
    }

    auto win = std::make_unique<MainWindow>(&gladePath, control.get(), app);
    control->initWindow(win.get(), true);
    win->populate(&gladePath);
    control->fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);
    control->getScheduler()->start();

    win->hideNewBoardHub();
    control->setShowSidebar(false);
    gtk_window_unmaximize(GTK_WINDOW(win->getWindow()));
    gtk_window_resize(GTK_WINDOW(win->getWindow()), 1280, 720);
    win->show(nullptr);
    pumpMainLoopMs(120);

    // Ensure exact 1.0x zoom for deterministic 1280x720 (150% DPI logical) geometry verification
    if (auto* zc = control->getZoomControl()) {
        zc->setZoomFitMode(false);
        zc->setZoom100Value(1.0);
        zc->setZoom(1.0);
    }
    BoardView* mainBoard = win->getMainBoard();
    ASSERT_NE(mainBoard, nullptr);
    mainBoard->layoutPages();
    pumpMainLoopMs(60);

    auto* overlayCtrl = win->getFloating3DOverlay();
    auto* drawer = win->getExtensionShapesDrawer();
    GtkWidget* canvasOverlay = win->getSersifCanvasOverlay();
    ASSERT_NE(overlayCtrl, nullptr);
    ASSERT_NE(drawer, nullptr);
    ASSERT_NE(canvasOverlay, nullptr);

    // Register test extensions:
    // 1) Single-entry "none" extension (1180x640) with interactive bridge test HTML
    const std::string noneExtId = "sersif.unit-test-none-studio";
    const std::string noneManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-none-studio",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Periodic Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "periodic-table-studio",
                    "label": { "en": "Periodic Studio" },
                    "webviewEntry": "web/index.html?mode=none",
                    "inspectorMode": "none",
                    "defaultWidth": 1180,
                    "defaultHeight": 640
                }
            ]
        }
    })json";

    // 2) Single-entry "3d" extension (1180x640) to verify zero regression & live 3d->none transition
    const std::string threeDExtId = "sersif.unit-test-single-3d";
    const std::string threeDManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-single-3d",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Single 3D" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "coord-spherical",
                    "label": { "en": "Spherical" },
                    "webviewEntry": "web/index.html?mode=3d",
                    "inspectorMode": "3d",
                    "defaultWidth": 1180,
                    "defaultHeight": 640
                }
            ]
        }
    })json";

    // 3) Multi-entry "3d" extension to test pre-opened drawer suppression
    const std::string multi3DExtId = "sersif.unit-test-multi-3d-nav";
    const std::string multi3DManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-multi-3d-nav",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Physics 3D" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "cube", "label": { "en": "Cube" }, "webviewEntry": "web/viewer.html?model=cube", "group": "solids" },
                { "id": "sphere", "label": { "en": "Sphere" }, "webviewEntry": "web/viewer.html?model=sphere", "group": "solids" }
            ]
        }
    })json";

    const std::string bridgeHtml = R"html(<!DOCTYPE html><html><body><script>
const PNG_1X1 = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAACklEQVR4nGMAAQAABQABDQottAAAAABJRU5ErkJggg==';
const qp = new URLSearchParams(location.search);
const initMode = qp.get('mode') || 'none';
let innerOpen = false;
function setup() {
  if (!window.sersifBridge) { setTimeout(setup, 15); return; }
  window.sersifBridge.onMessage((msg) => {
    if (!msg) return;
    if (msg.cmd === 'emitMeta') {
      window.sersifBridge.postMessage({
        type: 'modelMetadata',
        ready: true,
        modelId: msg.modelId || 'periodic-table-studio',
        inspectorMode: msg.mode || 'none'
      });
    } else if (msg.cmd === 'stamp') {
      try {
        window.sersifBridge.insertToBoard({
          kind: 'png',
          data: PNG_1X1,
          width: msg.w,
          height: msg.h,
          metadata: JSON.stringify({ extensionId: msg.extId, modelId: msg.modelId || 'periodic-table-studio' })
        });
        window.sersifBridge.postMessage({
          type: 'modelMetadata',
          ready: true,
          modelId: 'stamped-' + (msg.modelId || 'none')
        });
      } catch (e) {
        window.sersifBridge.postMessage({
          type: 'modelMetadata',
          ready: true,
          modelId: 'err-' + String(e)
        });
      }
    } else if (msg.cmd === 'openInner') {
      innerOpen = true;
    } else if (msg.type === 'escape') {
      if (innerOpen) {
        innerOpen = false;
      } else {
        window.sersifBridge.close();
      }
    }
  });
  window.sersifBridge.postMessage({
    type: 'modelMetadata',
    ready: true,
    modelId: initMode === '3d' ? 'coord-spherical' : 'periodic-table-studio',
    inspectorMode: initMode
  });
}
setup();
</script></body></html>)html";

    auto teardown = [&]() {
        if (overlayCtrl->isOpen()) {
            overlayCtrl->close();
        }
        drawer->closeDrawer();
        if (control->getScheduler()) {
            control->getScheduler()->stop();
        }
        mainBoard->clearSelection();
        gtk_widget_hide(win->getWindow());
        win.reset();
        control.reset();
        pumpMainLoopMs(10);
        g_object_unref(app);
    };
    struct ScopeGuard {
        decltype(teardown)& fn;
        bool dismissed = false;
        ~ScopeGuard() {
            if (!dismissed) {
                fn();
            }
        }
    } teardownGuard{teardown};

    ScopedTestExtensionGuard noneGuard(control->getExtensionService(), noneExtId, noneManifest);
    ScopedTestExtensionGuard threeDGuard(control->getExtensionService(), threeDExtId, threeDManifest);
    ScopedTestExtensionGuard multi3DGuard(control->getExtensionService(), multi3DExtId, multi3DManifest);
    {
        std::ofstream(noneGuard.extDir / "web" / "index.html", std::ios::binary | std::ios::trunc) << bridgeHtml;
        std::ofstream(threeDGuard.extDir / "web" / "index.html", std::ios::binary | std::ios::trunc) << bridgeHtml;
    }

    // 1. ExtensionShapesDrawer::toggleForExtension: "none" closes/suppresses Left Drawer and toggles off on 2nd click
    drawer->openForExtension(multi3DExtId);
    pumpMainLoopMs(80);
    ASSERT_TRUE(drawer->isOpen());

    drawer->toggleForExtension(noneExtId);
    if (!overlayCtrl->isOpen()) {
        GTEST_SKIP() << "WebView2 overlay failed to open in this environment";
    }
    pumpMainLoopMs(80);
    EXPECT_TRUE(overlayCtrl->isOpen());
    EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
    EXPECT_EQ(overlayCtrl->getActiveInspectorMode(), "none");
    EXPECT_FALSE(drawer->isOpen()) << "Left Drawer must stay closed for inspectorMode=='none'";

    // Second click on toolbar icon toggles closed cleanly
    drawer->toggleForExtension(noneExtId);
    pumpMainLoopMs(40);
    EXPECT_FALSE(overlayCtrl->isOpen());
    EXPECT_FALSE(drawer->isOpen());

    // 2. Zero regression on "3d" mode: toggleForExtension opens both overlay and Left Drawer
    drawer->toggleForExtension(threeDExtId);
    pumpMainLoopMs(80);
    EXPECT_TRUE(overlayCtrl->isOpen());
    EXPECT_FALSE(overlayCtrl->isNoInspectorMode());
    EXPECT_TRUE(drawer->isOpen()) << "Left Drawer must still open for inspectorMode=='3d'";

    const PageAnchor anchor3dPortrait = overlayCtrl->getAnchor();

    drawer->toggleForExtension(threeDExtId);
    pumpMainLoopMs(40);
    EXPECT_FALSE(overlayCtrl->isOpen());
    EXPECT_FALSE(drawer->isOpen());

    // 3. computeCenteredAnchor() at 1280x720 on A4 Portrait (595.28 x 841.89):
    //    "none" has ZERO 272px sidebar offset & NO 559px Portrait crushing, unlike "3d"
    GtkAllocation ovFullAlloc{};
    gtk_widget_get_allocation(canvasOverlay, &ovFullAlloc);
    const double zoom = mainBoard->getZoom();

    drawer->toggleForExtension(noneExtId);
    pumpMainLoopMs(80);
    ASSERT_TRUE(overlayCtrl->isOpen());
    const PageAnchor anchorNonePortrait = overlayCtrl->getAnchor();

    const double expectedFullScreenW = std::min(1180.0, static_cast<double>(ovFullAlloc.width) * 0.94);
    EXPECT_NEAR(anchorNonePortrait.pageWidth * zoom, expectedFullScreenW, 2.0);
    EXPECT_GT(anchorNonePortrait.pageWidth * zoom, 595.28 * 0.94 + 250.0) << "Must NOT be crushed to A4 Portrait 559px";
    EXPECT_LE(anchor3dPortrait.pageWidth, 595.28 * 0.94 + 1.0);
    EXPECT_GT(anchorNonePortrait.pageWidth, anchor3dPortrait.pageWidth + 300.0);
    // Centered in full canvasOverlay around narrower 595.28pt Portrait page -> pageX extends symmetrically < 0
    if (ovFullAlloc.width > 800) {
        EXPECT_LT(anchorNonePortrait.pageX, 0.0);
    }

    // 4. Live reclaimedDrawerW verification:
    //    Open "3d" so docked 272px drawer shrinks sersifCanvasOverlay, then transition via open() AND live modelMetadata
    auto expectOverlayCenteredInFullViewport = [&](const char* label) {
        ASSERT_TRUE(pumpUntil(
                [&]() {
                    GtkAllocation a{};
                    gtk_widget_get_allocation(canvasOverlay, &a);
                    return a.width >= ovFullAlloc.width - 10;
                },
                1500))
                << label << ": canvasOverlay did not reclaim full width";
        pumpMainLoopMs(80);
        GtkAllocation postAlloc{};
        gtk_widget_get_allocation(canvasOverlay, &postAlloc);
        SrbPageView* pv0 = mainBoard->getViewFor(0);
        ASSERT_NE(pv0, nullptr);
        const auto pPos = pv0->getPixelPosition();
        const auto sPos = mainBoard->getScrollHandling() ? mainBoard->getScrollHandling()->getPosition()
                                                         : srb::util::Point<double>{0.0, 0.0};
        gint bOffX = 0;
        gint bOffY = 0;
        if (GtkWidget* bWidget = mainBoard->getWidget();
            bWidget && gtk_widget_get_realized(bWidget) && gtk_widget_get_realized(canvasOverlay)) {
            gtk_widget_translate_coordinates(bWidget, canvasOverlay, 0, 0, &bOffX, &bOffY);
        }
        const auto proj = projectPageAnchorToOverlay(
                overlayCtrl->getAnchor(), zoom, static_cast<double>(pPos.x), static_cast<double>(pPos.y), sPos.x, sPos.y,
                bOffX, bOffY, postAlloc.width, postAlloc.height);
        EXPECT_TRUE(proj.visibleInViewport) << label;
        EXPECT_NEAR(overlayCtrl->getAnchor().pageWidth * zoom, expectedFullScreenW, 2.0) << label;
        EXPECT_NEAR(proj.overlayX + proj.overlayW * 0.5, ovFullAlloc.width * 0.5, 4.0) << label;
        EXPECT_GE(proj.overlayX, 0) << label;
        EXPECT_LE(proj.overlayX + proj.overlayW, ovFullAlloc.width) << label;
    };

    overlayCtrl->close();
    drawer->toggleForExtension(threeDExtId);
    pumpMainLoopMs(220);  // allow revealer slide + layout
    ASSERT_TRUE(overlayCtrl->isOpen());
    ASSERT_TRUE(drawer->isOpen());
    ASSERT_FALSE(drawer->isDetached());
    GtkAllocation ovWithDrawerAlloc{};
    gtk_widget_get_allocation(canvasOverlay, &ovWithDrawerAlloc);
    const double expReclaimedFloorW =
            std::min(1180.0, (static_cast<double>(ovWithDrawerAlloc.width) + 272.0) * 0.94);

    // Cold/re-open transition from docked drawer to "none" via open() reclaims drawer + recenters post-relayout
    {
        srb::ext::WebviewLaunchRequest noneReq;
        noneReq.extensionId = noneExtId;
        noneReq.installDir = noneGuard.extDir;
        noneReq.title = "Periodic Studio";
        noneReq.entry = "web/index.html?mode=none";
        noneReq.inspectorMode = "none";
        noneReq.defaultWidth = 1180.0;
        noneReq.defaultHeight = 640.0;
        std::string openErr;
        ASSERT_TRUE(overlayCtrl->open(noneReq, &openErr)) << openErr;
        pumpMainLoopMs(180);
        EXPECT_TRUE(overlayCtrl->isOpen());
        EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
        EXPECT_FALSE(drawer->isOpen());
        EXPECT_GE(overlayCtrl->getAnchor().pageWidth * zoom, expReclaimedFloorW - 2.0);
        EXPECT_LE(overlayCtrl->getAnchor().pageWidth * zoom, expectedFullScreenW + 2.0);
        expectOverlayCenteredInFullViewport("open(noneReq) from docked 3d");
    }

    // Transition via toolbar toggleForExtension from docked drawer to "none" must also reclaim drawer + recenter post-relayout
    overlayCtrl->close();
    drawer->toggleForExtension(threeDExtId);
    pumpMainLoopMs(220);
    ASSERT_TRUE(overlayCtrl->isOpen());
    ASSERT_TRUE(drawer->isOpen());
    drawer->toggleForExtension(noneExtId);
    pumpMainLoopMs(180);
    EXPECT_TRUE(overlayCtrl->isOpen());
    EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
    EXPECT_FALSE(drawer->isOpen());
    const PageAnchor anchorReclaimedOpen = overlayCtrl->getAnchor();
    EXPECT_GE(anchorReclaimedOpen.pageWidth * zoom, expReclaimedFloorW - 2.0);
    EXPECT_LE(anchorReclaimedOpen.pageWidth * zoom, expectedFullScreenW + 2.0);
    expectOverlayCenteredInFullViewport("toggleForExtension(none) from docked 3d");

    // Also test live JS modelMetadata "inspectorMode": "none" transition from docked "3d" + post-relayout centering
    overlayCtrl->close();
    drawer->toggleForExtension(threeDExtId);
    pumpMainLoopMs(220);
    ASSERT_TRUE(overlayCtrl->isOpen());
    ASSERT_TRUE(drawer->isOpen());
    overlayCtrl->postWebMessage(R"({"cmd":"emitMeta","mode":"none","modelId":"dynamic-none"})");
    const bool transitionedToNone = pumpUntil([&]() { return overlayCtrl->isNoInspectorMode(); }, 6000);
    if (transitionedToNone) {
        pumpMainLoopMs(60);
        EXPECT_FALSE(drawer->isOpen());
        EXPECT_GE(overlayCtrl->getAnchor().pageWidth * zoom, expReclaimedFloorW - 2.0);
        EXPECT_LE(overlayCtrl->getAnchor().pageWidth * zoom, expectedFullScreenW + 2.0);
        expectOverlayCenteredInFullViewport("modelMetadata(none) from docked 3d");
    }
    overlayCtrl->close();
    drawer->closeDrawer();
    pumpMainLoopMs(80);

    // 5. handleInsertToBoard aspect-safe sizing in "none" mode vs "3d" mode (on A4 Portrait)
    {
        drawer->toggleForExtension(noneExtId);
        ASSERT_TRUE(overlayCtrl->isOpen());
        // Wait for test HTML to load and post ready metadata
        const bool ready = pumpUntil([&]() { return !overlayCtrl->getActiveModelId().empty(); }, 8000);
        EXPECT_TRUE(ready) << "activeExtensionId=" << overlayCtrl->getActiveExtensionId();
        if (ready) {
            // Give WebView2 one extra main-loop turn after initial modelMetadata before posting stamp
            pumpMainLoopMs(100);
            Layer* layer = control->getDocument()->getPage(0)->getSelectedLayer();
            ASSERT_NE(layer, nullptr);
            const size_t beforeCount = layer->getElementsView().size();

            // Sanity check: PNG_1X1 is accepted by dispatchBoardRpc on page 0
            {
                srb::json::JsonValue p = srb::json::JsonValue::object();
                p["pageIndex"] = int64_t{0};
                p["dataBase64"] = std::string("data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAACklEQVR4nGMAAQAABQABDQottAAAAABJRU5ErkJggg==");
                p["width"] = 100.0;
                p["height"] = 100.0;
                bool h = false;
                int ec = 0;
                std::string em;
                (void)control->getExtensionService()->dispatchBoardRpc(noneExtId, "board/insertImage", p, h, ec, em);
                EXPECT_TRUE(h) << "direct dispatchBoardRpc failed: " << em;
                mainBoard->clearSelection();
                EXPECT_EQ(layer->getElementsView().size(), beforeCount + 1);
            }
            const size_t afterDirectCount = layer->getElementsView().size();

            // 5a. Small card stamp (260x340): keeps 260x340 aspect & size (NOT stretched to 1180px)
            mainBoard->clearSelection();
            overlayCtrl->postWebMessage(
                    R"({"cmd":"stamp","w":260,"h":340,"extId":"sersif.unit-test-none-studio","modelId":"hero-card"})");
            ASSERT_TRUE(pumpUntil([&]() { return mainBoard->getSelection() != nullptr; }, 5000));
            mainBoard->clearSelection();
            ASSERT_EQ(layer->getElementsView().size(), afterDirectCount + 1);
            const auto* cardImg = dynamic_cast<const Image*>(layer->getElementsView().back());
            ASSERT_NE(cardImg, nullptr);
            const auto cardBox = cardImg->getBoundingBox();
            EXPECT_NEAR(cardBox.width, 260.0, 1.0);
            EXPECT_NEAR(cardBox.height, 340.0, 1.0);
            EXPECT_NEAR(cardBox.width / cardBox.height, 260.0 / 340.0, 0.01);

            // 5b. Oversized stamp (1200x800) on A4 Portrait: uniformly scaled to <= 88% W / 84% H, aspect 1.5 preserved
            overlayCtrl->postWebMessage(
                    R"({"cmd":"stamp","w":1200,"h":800,"extId":"sersif.unit-test-none-studio","modelId":"periodic-table-studio"})");
            ASSERT_TRUE(pumpUntil([&]() { return mainBoard->getSelection() != nullptr; }, 5000));
            mainBoard->clearSelection();
            ASSERT_EQ(layer->getElementsView().size(), afterDirectCount + 2);
            const auto* fullImg = dynamic_cast<const Image*>(layer->getElementsView().back());
            ASSERT_NE(fullImg, nullptr);
            const auto fullBox = fullImg->getBoundingBox();
            EXPECT_LE(fullBox.width, 595.28 * 0.88 + 0.5);
            EXPECT_LE(fullBox.height, 841.89 * 0.84 + 0.5);
            EXPECT_NEAR(fullBox.width / fullBox.height, 1200.0 / 800.0, 0.01);

            // 5c. Hierarchical escape message: 1st escape keeps overlay open (closes inner state), 2nd closes overlay
            overlayCtrl->postWebMessage(R"({"cmd":"openInner"})");
            pumpMainLoopMs(60);
            overlayCtrl->postWebMessage(R"({"type":"escape"})");
            pumpMainLoopMs(120);
            EXPECT_TRUE(overlayCtrl->isOpen());
            overlayCtrl->postWebMessage(R"({"type":"escape"})");
            EXPECT_TRUE(pumpUntil([&]() { return !overlayCtrl->isOpen(); }, 4000));

            // 5d. FloatingSelectionBar::handleEditIn3D() on "none" stamped Image opens in "none" mode without drawer
            auto* selBar = win->getFloatingSelectionBar();
            ASSERT_NE(selBar, nullptr);
            SrbPageView* pv0 = mainBoard->getViewFor(0);
            ASSERT_NE(pv0, nullptr);
            auto sel = SelectionFactory::createFromElementOnActiveLayer(
                    control.get(), control->getDocument()->getPage(0), pv0, const_cast<Image*>(cardImg));
            mainBoard->setSelection(sel.release());
            pumpMainLoopMs(40);
            std::vector<GtkWidget*> editBtns;
            collectWidgetsWithCssClass(canvasOverlay, "sersif-fsb-edit3d-btn", editBtns);
            ASSERT_EQ(editBtns.size(), 1U);
            ASSERT_TRUE(gtk_widget_get_visible(editBtns[0]));
            gtk_button_clicked(GTK_BUTTON(editBtns[0]));
            pumpMainLoopMs(80);
            EXPECT_TRUE(overlayCtrl->isOpen());
            EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
            EXPECT_FALSE(drawer->isOpen());
            overlayCtrl->close();
            pumpMainLoopMs(40);

            // 5e. "3d" mode stamp uses anchor.pageWidth x anchor.pageHeight (not 260x340)
            mainBoard->clearSelection();
            drawer->toggleForExtension(threeDExtId);
            ASSERT_TRUE(overlayCtrl->isOpen());
            const PageAnchor a3d = overlayCtrl->getAnchor();
            ASSERT_TRUE(pumpUntil([&]() { return overlayCtrl->getActiveModelId() == "coord-spherical"; }, 6000));
            const size_t before3d = layer->getElementsView().size();
            overlayCtrl->postWebMessage(
                    R"({"cmd":"stamp","w":260,"h":340,"extId":"sersif.unit-test-single-3d","modelId":"coord-spherical"})");
            ASSERT_TRUE(pumpUntil([&]() { return mainBoard->getSelection() != nullptr; }, 5000));
            mainBoard->clearSelection();
            ASSERT_EQ(layer->getElementsView().size(), before3d + 1);
            const auto* img3d = dynamic_cast<const Image*>(layer->getElementsView().back());
            ASSERT_NE(img3d, nullptr);
            EXPECT_NEAR(img3d->getBoundingBox().width, a3d.pageWidth, 1.0);
            EXPECT_NEAR(img3d->getBoundingBox().height, a3d.pageHeight, 1.0);
            overlayCtrl->close();
            drawer->closeDrawer();
            pumpMainLoopMs(40);
        }
    }

    // 6. computeCenteredAnchor() on A4 Landscape (841.89 x 595.28):
    //    No pageW*0.94 / pageH*0.92 clamping and NO pageY = 0 pinning
    {
        auto landPage = std::make_shared<SrbPage>(841.89, 595.28);
        control->insertPage(landPage, 1, true);
        mainBoard->layoutPages();
        pumpMainLoopMs(80);

        drawer->toggleForExtension(noneExtId);
        pumpMainLoopMs(80);
        ASSERT_TRUE(overlayCtrl->isOpen());
        const PageAnchor landAnchor = overlayCtrl->getAnchor();
        ASSERT_EQ(landAnchor.pageNo, 1U);

        GtkAllocation ovAlloc{};
        gtk_widget_get_allocation(canvasOverlay, &ovAlloc);
        const double expW = std::min(1180.0, static_cast<double>(ovAlloc.width) * 0.94);
        const double expH = std::min(640.0, static_cast<double>(ovAlloc.height) * 0.92);
        EXPECT_NEAR(landAnchor.pageWidth * zoom, expW, 2.0);
        EXPECT_NEAR(landAnchor.pageHeight * zoom, expH, 2.0);
        EXPECT_GT(landAnchor.pageWidth * zoom, 841.89 * 0.94 + 100.0) << "Must NOT clamp to A4 Landscape 841.89 * 0.94";

        // Verify true vertical & horizontal centering in #sersifCanvasOverlay (no pageY = 0 pinning)
        SrbPageView* pv1 = mainBoard->getViewFor(1);
        ASSERT_NE(pv1, nullptr);
        const auto pPos = pv1->getPixelPosition();
        const auto sPos = mainBoard->getScrollHandling() ? mainBoard->getScrollHandling()->getPosition()
                                                         : srb::util::Point<double>{0.0, 0.0};
        gint bOffX = 0;
        gint bOffY = 0;
        if (GtkWidget* bWidget = mainBoard->getWidget();
            bWidget && gtk_widget_get_realized(bWidget) && gtk_widget_get_realized(canvasOverlay)) {
            gtk_widget_translate_coordinates(bWidget, canvasOverlay, 0, 0, &bOffX, &bOffY);
        }
        const auto proj = projectPageAnchorToOverlay(
                landAnchor, zoom, static_cast<double>(pPos.x), static_cast<double>(pPos.y), sPos.x, sPos.y, bOffX,
                bOffY, ovAlloc.width, ovAlloc.height);
        EXPECT_TRUE(proj.visibleInViewport);
        EXPECT_NEAR(proj.overlayX + proj.overlayW * 0.5, ovAlloc.width * 0.5, 2.5);
        EXPECT_NEAR(proj.overlayY + proj.overlayH * 0.5, ovAlloc.height * 0.5, 2.5);
        if (landAnchor.pageHeight > 595.28 * 0.92) {
            EXPECT_NE(landAnchor.pageY, 0.0);
        }
    }

    // Let teardownGuard destroy guards first, then run teardown()
}

TEST(Floating3DOverlayAndDrawerTest, ExtensionManifestAndServiceFillCanvasPropagation) {
    // 1. Parse fillCanvas on shapesMenu & commandPalette (default false when omitted)
    const std::string manifestJson = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-fill-canvas",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Fill Canvas Test" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "mol-studio",
                    "label": { "en": "MolStudio" },
                    "webviewEntry": "web/index.html",
                    "inspectorMode": "none",
                    "fillCanvas": true,
                    "defaultWidth": 1180,
                    "defaultHeight": 640
                },
                {
                    "id": "compact-box",
                    "label": { "en": "Compact Box" },
                    "webviewEntry": "web/compact.html",
                    "inspectorMode": "none"
                }
            ],
            "commandPalette": [
                {
                    "command": "openFillExplicit",
                    "title": { "en": "Open Fill" },
                    "webviewEntry": "web/other.html",
                    "inspectorMode": "none",
                    "fillCanvas": true
                },
                {
                    "command": "openMatchFill",
                    "title": { "en": "Match Fill" },
                    "webviewEntry": "web/index.html"
                },
                {
                    "command": "openCompact",
                    "title": { "en": "Compact" },
                    "webviewEntry": "web/compact.html"
                }
            ]
        }
    })json";

    const auto parsed = srb::ext::parseExtensionManifest(manifestJson);
    ASSERT_TRUE(parsed.ok()) << parsed.error;
    ASSERT_EQ(parsed.manifest->contributes.shapesMenu.size(), 2U);
    EXPECT_TRUE(parsed.manifest->contributes.shapesMenu[0].fillCanvas);
    EXPECT_FALSE(parsed.manifest->contributes.shapesMenu[1].fillCanvas);

    ASSERT_EQ(parsed.manifest->contributes.commandPalette.size(), 3U);
    EXPECT_TRUE(parsed.manifest->contributes.commandPalette[0].fillCanvas);
    EXPECT_FALSE(parsed.manifest->contributes.commandPalette[1].fillCanvas);
    EXPECT_FALSE(parsed.manifest->contributes.commandPalette[2].fillCanvas);

    // Single-shape fillCanvas inheritance + ui/openWebview RPC propagation
    const std::string singleFillExtId = "sersif.unit-test-single-fill";
    const std::string singleFillManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-single-fill",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Single Fill Studio" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "molstudio",
                    "label": { "en": "MolStudio" },
                    "command": "openMolStudio",
                    "webviewEntry": "web/index.html",
                    "inspectorMode": "none",
                    "fillCanvas": true
                }
            ],
            "commandPalette": [
                {
                    "command": "openMolStudio2D",
                    "title": { "en": "2D" },
                    "webviewEntry": "web/index.html?mode=2d"
                }
            ]
        }
    })json";

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_NE(control.getExtensionService(), nullptr);

    ScopedTestExtensionGuard multiGuard(control.getExtensionService(), parsed.manifest->id, manifestJson);
    ScopedTestExtensionGuard singleGuard(control.getExtensionService(), singleFillExtId, singleFillManifest);

    std::vector<srb::ext::WebviewLaunchRequest> captured;
    control.getExtensionService()->setOverlayLaunchCallback(
            [&](const srb::ext::WebviewLaunchRequest& req, std::string*) {
                captured.push_back(req);
                return true;
            });

    std::string err;
    ASSERT_TRUE(control.getExtensionService()->openShapeWebview(
            parsed.manifest->id, parsed.manifest->contributes.shapesMenu[0], &err))
            << err;
    ASSERT_TRUE(control.getExtensionService()->openShapeWebview(
            parsed.manifest->id, parsed.manifest->contributes.shapesMenu[1], &err))
            << err;
    ASSERT_TRUE(control.getExtensionService()->executeCommand(
            parsed.manifest->id, "openFillExplicit", srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_TRUE(control.getExtensionService()->executeCommand(
            parsed.manifest->id, "openMatchFill", srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_TRUE(control.getExtensionService()->executeCommand(
            parsed.manifest->id, "openCompact", srb::json::JsonValue::object(), &err))
            << err;
    ASSERT_TRUE(control.getExtensionService()->executeCommand(
            singleFillExtId, "openMolStudio2D", srb::json::JsonValue::object(), &err))
            << err;

    // Also verify ui/openWebview RPC forwards fillCanvas
    {
        srb::json::JsonValue rpcParams = srb::json::JsonValue::object();
        rpcParams["entry"] = "web/index.html";
        rpcParams["title"] = "RPC Fill";
        rpcParams["fillCanvas"] = true;
        bool handled = false;
        int errCode = 0;
        std::string errMsg;
        (void)control.getExtensionService()->dispatchBoardRpc(
                singleFillExtId, "ui/openWebview", rpcParams, handled, errCode, errMsg);
        EXPECT_TRUE(handled) << errMsg;
    }

    ASSERT_EQ(captured.size(), 7U);
    EXPECT_TRUE(captured[0].fillCanvas);
    EXPECT_FALSE(captured[1].fillCanvas);
    EXPECT_TRUE(captured[2].fillCanvas);
    EXPECT_TRUE(captured[3].fillCanvas);
    EXPECT_EQ(captured[3].inspectorMode, "none");
    EXPECT_FALSE(captured[4].fillCanvas);
    EXPECT_TRUE(captured[5].fillCanvas);
    EXPECT_EQ(captured[5].inspectorMode, "none");
    EXPECT_TRUE(captured[6].fillCanvas);

    control.getExtensionService()->setOverlayLaunchCallback(nullptr);
}

TEST(Floating3DOverlayAndDrawerTest, ComputeFillCanvasPageAnchorZoomScrollAndProjection) {
    struct Case {
        size_t pageNo;
        double zoom;
        double pageLayoutX;
        double pageLayoutY;
        double scrollX;
        double scrollY;
        int boardOffX;
        int boardOffY;
        int vpW;
        int vpH;
    };
    const Case cases[] = {
            {0, 0.5, 40.0, 20.0, 0.0, 0.0, 0, 0, 1280, 720},
            {1, 1.0, 120.0, 65.0, 45.0, 30.0, 12, 8, 1280, 660},
            {2, 1.5, 310.0, 42.0, 180.0, 95.0, 16, 10, 1440, 810},
    };

    for (const auto& c: cases) {
        FillCanvasAnchorParams params;
        params.pageNo = c.pageNo;
        params.zoom = c.zoom;
        params.pageLayoutX = c.pageLayoutX;
        params.pageLayoutY = c.pageLayoutY;
        params.scrollX = c.scrollX;
        params.scrollY = c.scrollY;
        params.boardOffsetX = c.boardOffX;
        params.boardOffsetY = c.boardOffY;
        params.availVisW = static_cast<double>(c.vpW);
        params.availVisH = static_cast<double>(c.vpH);
        params.marginPx = 4.0;

        const PageAnchor anchor = computeFillCanvasPageAnchor(params);
        EXPECT_TRUE(anchor.valid);
        EXPECT_EQ(anchor.pageNo, c.pageNo);

        const ProjectedOverlayRect proj = projectPageAnchorToOverlay(
                anchor, c.zoom, c.pageLayoutX, c.pageLayoutY, c.scrollX, c.scrollY, c.boardOffX, c.boardOffY, c.vpW,
                c.vpH);
        EXPECT_TRUE(proj.visibleInViewport);
        EXPECT_NEAR(proj.overlayX, 4, 1);
        EXPECT_NEAR(proj.overlayY, 4, 1);
        EXPECT_NEAR(proj.overlayW, c.vpW - 8, 1);
        EXPECT_NEAR(proj.overlayH, c.vpH - 8, 1);
        EXPECT_EQ(proj.clipW, proj.overlayW);
        EXPECT_EQ(proj.clipH, proj.overlayH);
    }

    // Sub-minimum viewport returns invalid anchor
    FillCanvasAnchorParams tinyParams;
    tinyParams.availVisW = 40.0;
    tinyParams.availVisH = 400.0;
    const PageAnchor tinyAnchor = computeFillCanvasPageAnchor(tinyParams);
    EXPECT_FALSE(tinyAnchor.valid);
}

TEST(Floating3DOverlayAndDrawerTest, ComputeFillCanvasPageAnchorInnerPageInsetAndOffset) {
    struct Case {
        size_t pageNo;
        double zoom;
        double pageLayoutX;
        double pageLayoutY;
        double scrollX;
        double scrollY;
        int boardOffX;
        int boardOffY;
        double availVisX;
        double availVisY;
        double availVisW;
        double availVisH;
        int vpW;
        int vpH;
    };
    const Case cases[] = {
            {0, 1.0, 200.0, 24.0, 0.0, 0.0, 0, 0, 200.0, 24.0, 842.0, 595.0, 1280, 720},
            {1, 1.25, 160.0, 60.0, 40.0, 30.0, 12, 8, 132.0, 38.0, 960.0, 620.0, 1440, 810},
    };

    for (const auto& c: cases) {
        FillCanvasAnchorParams params;
        EXPECT_DOUBLE_EQ(params.marginPx, 6.0);
        params.pageNo = c.pageNo;
        params.zoom = c.zoom;
        params.pageLayoutX = c.pageLayoutX;
        params.pageLayoutY = c.pageLayoutY;
        params.scrollX = c.scrollX;
        params.scrollY = c.scrollY;
        params.boardOffsetX = c.boardOffX;
        params.boardOffsetY = c.boardOffY;
        params.availVisX = c.availVisX;
        params.availVisY = c.availVisY;
        params.availVisW = c.availVisW;
        params.availVisH = c.availVisH;

        const PageAnchor anchor = computeFillCanvasPageAnchor(params);
        ASSERT_TRUE(anchor.valid);
        EXPECT_EQ(anchor.pageNo, c.pageNo);

        const ProjectedOverlayRect proj = projectPageAnchorToOverlay(
                anchor, c.zoom, c.pageLayoutX, c.pageLayoutY, c.scrollX, c.scrollY, c.boardOffX, c.boardOffY, c.vpW,
                c.vpH);
        EXPECT_TRUE(proj.visibleInViewport);
        EXPECT_NEAR(proj.overlayX, static_cast<int>(std::lround(c.availVisX + 6.0)), 1);
        EXPECT_NEAR(proj.overlayY, static_cast<int>(std::lround(c.availVisY + 6.0)), 1);
        EXPECT_NEAR(proj.overlayW, static_cast<int>(std::lround(c.availVisW - 12.0)), 1);
        EXPECT_NEAR(proj.overlayH, static_cast<int>(std::lround(c.availVisH - 12.0)), 1);
        EXPECT_EQ(proj.clipW, proj.overlayW);
        EXPECT_EQ(proj.clipH, proj.overlayH);
    }
}

TEST(Floating3DOverlayAndDrawerTest, FillCanvasLiveOverlayDrawerReclaimMoveGuardAndResize) {
    if (!gtk_init_check(nullptr, nullptr)) {
        GTEST_SKIP() << "GTK display unavailable in headless environment";
    }
    if (GtkIconTheme* theme = gtk_icon_theme_get_default()) {
        if (GdkPixbuf* pb = gtk_icon_theme_load_icon(theme, "image-missing", 16, GTK_ICON_LOOKUP_USE_BUILTIN, nullptr)) {
            g_object_unref(pb);
        } else {
            GTEST_SKIP() << "GTK icon theme cannot decode 'image-missing' in this environment";
        }
    } else {
        GTEST_SKIP() << "GTK icon theme unavailable in headless environment";
    }

    SettingsFileGuard settingsGuard;
    GladeSearchpath gladePath = createTestGladeSearchpath();

    GtkApplication* app = gtk_application_new("ma.sersifacademie.sersifboard.unit.fillcanvas", G_APPLICATION_NON_UNIQUE);
    ASSERT_NE(app, nullptr);
    g_application_register(G_APPLICATION(app), nullptr, nullptr);

    auto control = std::make_unique<Control>(G_APPLICATION(app), &gladePath);
    control->getSettings()->setMainWndMaximized(false);
    control->getSettings()->setMainWndSize(1280, 720);
    control->getSettings()->setSidebarVisible(false);
    control->getSettings()->setSersifVscodeAutoSave(false);
    control->getSettings()->setPreferredLocale("en");

    {
        auto p0 = std::make_shared<SrbPage>(595.28, 841.89);
        auto p1 = std::make_shared<SrbPage>(841.89, 595.28);
        control->getDocument()->lock();
        control->getDocument()->addPage(p0);
        control->getDocument()->addPage(p1);
        control->getDocument()->unlock();
    }

    auto win = std::make_unique<MainWindow>(&gladePath, control.get(), app);
    control->initWindow(win.get(), true);
    win->populate(&gladePath);
    control->fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);
    control->getScheduler()->start();

    win->hideNewBoardHub();
    control->setShowSidebar(false);
    gtk_window_unmaximize(GTK_WINDOW(win->getWindow()));
    gtk_window_resize(GTK_WINDOW(win->getWindow()), 1280, 720);
    win->show(nullptr);
    pumpMainLoopMs(120);

    if (auto* zc = control->getZoomControl()) {
        zc->setZoomFitMode(false);
        zc->setZoom100Value(1.0);
        zc->setZoom(1.0);
    }
    BoardView* mainBoard = win->getMainBoard();
    ASSERT_NE(mainBoard, nullptr);
    mainBoard->layoutPages();
    pumpMainLoopMs(60);

    auto* overlayCtrl = win->getFloating3DOverlay();
    auto* drawer = win->getExtensionShapesDrawer();
    GtkWidget* canvasOverlay = win->getSersifCanvasOverlay();
    ASSERT_NE(overlayCtrl, nullptr);
    ASSERT_NE(drawer, nullptr);
    ASSERT_NE(canvasOverlay, nullptr);

    auto teardown = [&]() {
        if (overlayCtrl->isOpen()) {
            overlayCtrl->close();
        }
        drawer->closeDrawer();
        if (control->getScheduler()) {
            control->getScheduler()->stop();
        }
        mainBoard->clearSelection();
        gtk_widget_hide(win->getWindow());
        win.reset();
        control.reset();
        pumpMainLoopMs(10);
        g_object_unref(app);
    };
    struct ScopeGuard {
        decltype(teardown)& fn;
        ~ScopeGuard() { fn(); }
    } teardownGuard{teardown};

    const std::string fillExtId = "sersif.unit-test-live-fill";
    const std::string fillManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-live-fill",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "MolStudio Fill" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "molstudio",
                    "label": { "en": "MolStudio" },
                    "webviewEntry": "web/index.html",
                    "inspectorMode": "none",
                    "fillCanvas": true
                }
            ]
        }
    })json";

    const std::string threeDExtId = "sersif.unit-test-live-3d-ref";
    const std::string threeDManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.unit-test-live-3d-ref",
        "version": "3.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Ref 3D" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "cube",
                    "label": { "en": "Cube" },
                    "webviewEntry": "web/index.html",
                    "inspectorMode": "3d"
                }
            ]
        }
    })json";

    const std::string bridgeHtml = R"html(<!DOCTYPE html><html><body><script>
function setup() {
  if (!window.sersifBridge) { setTimeout(setup, 15); return; }
  window.sersifBridge.onMessage((msg) => {
    if (!msg) return;
    if (msg.cmd === 'tryMoveResize') {
      window.sersifBridge.moveBy(140, 90);
      window.sersifBridge.resizeBy(-240, -180);
      window.sersifBridge.postMessage({
        type: 'modelMetadata',
        ready: true,
        modelId: 'moved-resized-ack',
        inspectorMode: 'none'
      });
    }
  });
  window.sersifBridge.postMessage({
    type: 'modelMetadata',
    ready: true,
    modelId: 'molstudio-ready',
    inspectorMode: 'none'
  });
}
setup();
</script></body></html>)html";

    const std::string threeDBridgeHtml = R"html(<!DOCTYPE html><html><body><script>
function setup() {
  if (!window.sersifBridge) { setTimeout(setup, 15); return; }
  window.sersifBridge.postMessage({
    type: 'modelMetadata',
    ready: true,
    modelId: 'cube-ready',
    inspectorMode: '3d'
  });
}
setup();
</script></body></html>)html";

    ScopedTestExtensionGuard fillGuard(control->getExtensionService(), fillExtId, fillManifest);
    ScopedTestExtensionGuard threeDGuard(control->getExtensionService(), threeDExtId, threeDManifest);
    {
        std::ofstream(fillGuard.extDir / "web" / "index.html", std::ios::binary | std::ios::trunc) << bridgeHtml;
        std::ofstream(threeDGuard.extDir / "web" / "index.html", std::ios::binary | std::ios::trunc) << threeDBridgeHtml;
    }

    GtkAllocation ovFullAlloc{};
    gtk_widget_get_allocation(canvasOverlay, &ovFullAlloc);
    ASSERT_GT(ovFullAlloc.width, 400);
    ASSERT_GT(ovFullAlloc.height, 250);

    auto projectLiveAnchor = [&]() -> std::pair<GtkAllocation, ProjectedOverlayRect> {
        GtkAllocation alloc{};
        gtk_widget_get_allocation(canvasOverlay, &alloc);
        const PageAnchor a = overlayCtrl->getAnchor();
        SrbPageView* pv = mainBoard->getViewFor(a.pageNo);
        EXPECT_NE(pv, nullptr);
        const auto pPos = pv ? pv->getPixelPosition() : srb::util::Point<int>{0, 0};
        const auto sPos = mainBoard->getScrollHandling() ? mainBoard->getScrollHandling()->getPosition()
                                                         : srb::util::Point<double>{0.0, 0.0};
        gint bOffX = 0;
        gint bOffY = 0;
        if (GtkWidget* bWidget = mainBoard->getWidget();
            bWidget && gtk_widget_get_realized(bWidget) && gtk_widget_get_realized(canvasOverlay)) {
            gtk_widget_translate_coordinates(bWidget, canvasOverlay, 0, 0, &bOffX, &bOffY);
        }
        return {alloc, projectPageAnchorToOverlay(a, mainBoard->getZoom(), static_cast<double>(pPos.x),
                                                  static_cast<double>(pPos.y), sPos.x, sPos.y, bOffX, bOffY,
                                                  alloc.width, alloc.height)};
    };

    // 1. Open "3d" so docked drawer shrinks #sersifCanvasOverlay, then switch to fillCanvas -> reclaims full width
    drawer->toggleForExtension(threeDExtId);
    if (!overlayCtrl->isOpen()) {
        GTEST_SKIP() << "WebView2 overlay failed to open in this environment";
    }
    pumpMainLoopMs(220);
    ASSERT_TRUE(drawer->isOpen());

    drawer->toggleForExtension(fillExtId);
    ASSERT_TRUE(overlayCtrl->isOpen());
    EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
    EXPECT_TRUE(overlayCtrl->isFillCanvasMode());
    EXPECT_FALSE(drawer->isOpen());

    ASSERT_TRUE(pumpUntil(
            [&]() {
                GtkAllocation a{};
                gtk_widget_get_allocation(canvasOverlay, &a);
                return a.width >= ovFullAlloc.width - 10;
            },
            1500))
            << "canvasOverlay did not reclaim full width after drawer close";
    pumpMainLoopMs(60);

    {
        const auto [alloc, proj] = projectLiveAnchor();
        EXPECT_TRUE(proj.visibleInViewport);
        EXPECT_NEAR(proj.overlayX, 6, 1);
        EXPECT_NEAR(proj.overlayY, 6, 1);
        EXPECT_NEAR(proj.overlayW, alloc.width - 12, 1);
        EXPECT_NEAR(proj.overlayH, alloc.height - 12, 1);
    }

    // 2. onMoveBy / onResizeBy are ignored when activeFillCanvas && isNoInspectorMode()
    ASSERT_TRUE(pumpUntil([&]() { return overlayCtrl->getActiveModelId() == "molstudio-ready"; }, 8000));
    overlayCtrl->postWebMessage(R"({"cmd":"tryMoveResize"})");
    if (pumpUntil([&]() { return overlayCtrl->getActiveModelId() == "moved-resized-ack"; }, 4000)) {
        pumpMainLoopMs(40);
        const auto [alloc, proj] = projectLiveAnchor();
        EXPECT_NEAR(proj.overlayX, 6, 1);
        EXPECT_NEAR(proj.overlayY, 6, 1);
        EXPECT_NEAR(proj.overlayW, alloc.width - 12, 1);
        EXPECT_NEAR(proj.overlayH, alloc.height - 12, 1);
    }

    // 3. Main window resize dynamically recomputes fill-canvas anchor to new viewport dimensions
    gint curWinW = 0;
    gint curWinH = 0;
    gtk_window_get_size(GTK_WINDOW(win->getWindow()), &curWinW, &curWinH);
    const int shrunkW = std::max(640, curWinW - 240);
    const int shrunkH = std::max(420, curWinH - 160);
    gtk_window_resize(GTK_WINDOW(win->getWindow()), shrunkW, shrunkH);
    ASSERT_TRUE(pumpUntil(
            [&]() {
                GtkAllocation a{};
                gtk_widget_get_allocation(canvasOverlay, &a);
                return std::abs(a.width - ovFullAlloc.width) > 40 || std::abs(a.height - ovFullAlloc.height) > 60;
            },
            1500))
            << "canvasOverlay did not resize with MainWindow";
    pumpMainLoopMs(60);
    {
        const auto [alloc, proj] = projectLiveAnchor();
        EXPECT_TRUE(proj.visibleInViewport);
        EXPECT_NEAR(proj.overlayX, 6, 1);
        EXPECT_NEAR(proj.overlayY, 6, 1);
        EXPECT_NEAR(proj.overlayW, alloc.width - 12, 1);
        EXPECT_NEAR(proj.overlayH, alloc.height - 12, 1);
    }

    // 4. FloatingSelectionBar::handleEditIn3D() preserves pageNo (page 1) and opens in full fillCanvas mode
    overlayCtrl->close();
    gtk_window_resize(GTK_WINDOW(win->getWindow()), 1280, 740);
    ASSERT_TRUE(pumpUntil(
            [&]() {
                GtkAllocation a{};
                gtk_widget_get_allocation(canvasOverlay, &a);
                return a.width >= std::min(1000, ovFullAlloc.width - 20) && a.height >= 420;
            },
            1500));
    mainBoard->layoutPages();
    pumpMainLoopMs(40);
    PageRef page1 = control->getDocument()->getPage(1);
    ASSERT_NE(page1, nullptr);
    Layer* layer1 = page1->getSelectedLayer();
    ASSERT_NE(layer1, nullptr);
    static const std::vector<uint8_t> kPng1x1 = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    auto card = std::make_unique<Image>();
    card->setImage(std::string(reinterpret_cast<const char*>(kPng1x1.data()), kPng1x1.size()));
    card->setTransformation({160.0, 0.0, 0.0, 120.0, {50.0, 50.0}});
    card->setExtensionMetadata(R"({"extensionId":"sersif.unit-test-live-fill","modelId":"molstudio"})");
    Image* cardPtr = card.get();
    control->getDocument()->lock();
    layer1->addElement(std::move(card));
    control->getDocument()->unlock();

    SrbPageView* pv1 = mainBoard->getViewFor(1);
    ASSERT_NE(pv1, nullptr);
    mainBoard->scrollTo(1);
    ASSERT_TRUE(pumpUntil(
            [&]() {
                const auto sPos = mainBoard->getScrollHandling() ? mainBoard->getScrollHandling()->getPosition()
                                                                 : srb::util::Point<double>{0.0, 0.0};
                return sPos.y > 100.0;
            },
            1500));
    pumpMainLoopMs(40);
    auto sel = SelectionFactory::createFromElementOnActiveLayer(control.get(), page1, pv1, cardPtr);
    mainBoard->setSelection(sel.release());
    pumpMainLoopMs(40);
    std::vector<GtkWidget*> editBtns;
    collectWidgetsWithCssClass(canvasOverlay, "sersif-fsb-edit3d-btn", editBtns);
    ASSERT_EQ(editBtns.size(), 1U);
    ASSERT_TRUE(gtk_widget_get_visible(editBtns[0]));
    gtk_button_clicked(GTK_BUTTON(editBtns[0]));
    pumpMainLoopMs(80);
    EXPECT_TRUE(overlayCtrl->isOpen());
    EXPECT_TRUE(overlayCtrl->isNoInspectorMode());
    EXPECT_TRUE(overlayCtrl->isFillCanvasMode());
    EXPECT_EQ(overlayCtrl->getAnchor().pageNo, 1U);
    {
        const auto [alloc, proj] = projectLiveAnchor();
        EXPECT_TRUE(proj.visibleInViewport);
        const auto pPos1 = pv1->getPixelPosition();
        const auto sPos1 = mainBoard->getScrollHandling() ? mainBoard->getScrollHandling()->getPosition()
                                                          : srb::util::Point<double>{0.0, 0.0};
        gint bOffX = 0;
        gint bOffY = 0;
        double vpLeft = 0.0;
        double vpTop = 0.0;
        double vpRight = static_cast<double>(alloc.width);
        double vpBottom = static_cast<double>(alloc.height);
        if (GtkWidget* bWidget = mainBoard->getWidget();
            bWidget && gtk_widget_get_realized(bWidget) && gtk_widget_get_realized(canvasOverlay)) {
            gtk_widget_translate_coordinates(bWidget, canvasOverlay, 0, 0, &bOffX, &bOffY);
            GtkAllocation bAlloc{};
            gtk_widget_get_allocation(bWidget, &bAlloc);
            if (bAlloc.width > 40 && bAlloc.height > 40) {
                vpLeft = std::max(vpLeft, static_cast<double>(bOffX));
                vpTop = std::max(vpTop, static_cast<double>(bOffY));
                vpRight = std::min(vpRight, static_cast<double>(bOffX + bAlloc.width));
                vpBottom = std::min(vpBottom, static_cast<double>(bOffY + bAlloc.height));
            }
        }
        const double vpW = vpRight - vpLeft;
        const double pageScreenX = static_cast<double>(bOffX) + static_cast<double>(pPos1.x) - sPos1.x;
        const double pageScreenY = static_cast<double>(bOffY) + static_cast<double>(pPos1.y) - sPos1.y;
        const double interLeft = std::max(vpLeft, pageScreenX);
        const double interTop = std::max(vpTop, pageScreenY);
        const double interRight = std::min(vpRight, pageScreenX + static_cast<double>(pv1->getDisplayWidth()));
        const double interBottom = std::min(vpBottom, pageScreenY + static_cast<double>(pv1->getDisplayHeight()));
        const double interW = interRight - interLeft;
        const double interH = interBottom - interTop;
        ASSERT_GE(interW, std::min(vpW * 0.72, 760.0));
        ASSERT_GE(interH, 360.0);

        EXPECT_NEAR(proj.overlayX, static_cast<int>(std::lround(interLeft)) + 6, 1);
        EXPECT_NEAR(proj.overlayY, static_cast<int>(std::lround(interTop)) + 6, 1);
        EXPECT_NEAR(proj.overlayW, static_cast<int>(std::lround(interW)) - 12, 1);
        EXPECT_NEAR(proj.overlayH, static_cast<int>(std::lround(interH)) - 12, 1);
    }
}

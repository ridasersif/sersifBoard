/*
 * Sersif Board
 *
 * Unit tests for R5: BoardTemplateCatalog, Control::applyBoardTemplate,
 * URL cleanup, and C++23 build verification.
 *
 * @license GNU GPLv2 or later
 */

#include <array>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

#include <config-test.h>
#include <gtest/gtest.h>

#include "control/BoardTemplateCatalog.h"
#include "control/Control.h"
#include "control/ToolHandler.h"
#include "control/settings/PageTemplateSettings.h"
#include "control/settings/Settings.h"
#include "gui/GladeSearchpath.h"
#include "model/Document.h"
#include "model/PageRef.h"
#include "model/PageType.h"
#include "model/SrbPage.h"
#include "util/Color.h"
#include "util/PathUtil.h"

#include "filesystem.h"

static_assert(__cplusplus >= 202100L, "Sersif Board must be compiled with C++23 enabled");

namespace {

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath sp;
    sp.addSearchDirectory(fs::path(GET_UI_FOLDER));
    if (sp.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tmpDir = Util::getTmpDirSubfolder("new_board_hub_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        sp.addSearchDirectory(tmpDir);
    }
    return sp;
}

std::string readTextFile(const fs::path& filepath) {
    std::ifstream in(filepath, std::ios::in | std::ios::binary);
    if (!in) {
        return {};
    }
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

struct SettingsRestoreGuard {
    Settings* settings = nullptr;
    PageTemplateSettings originalTpl{};
    ~SettingsRestoreGuard() {
        if (settings) {
            settings->setPageTemplateSettings(originalTpl);
        }
    }
};

}  // namespace

TEST(NewBoardHubTest, CatalogContainsAllSixRequiredTemplates) {
    const auto& templates = BoardTemplateCatalog::getDefaultTemplates();
    ASSERT_GE(templates.size(), 6U);

    struct ExpectedTemplate {
        std::string_view id;
        PageTypeFormat format;
        Color bg;
        Color pen;
    };

    const std::array<ExpectedTemplate, 7> expected = {{
            {"greenboard", PageTypeFormat::Plain, Color{0x074b38U}, Color{0xf8fafcU}},
            {"blackboard", PageTypeFormat::Plain, Color{0x1c1e22U}, Color{0xf8fafcU}},
            {"scientific-grid", PageTypeFormat::Graph, Color{0xffffffU}, Color{0x0f172aU}},
            {"isometric-3d", PageTypeFormat::IsoGraph, Color{0xffffffU}, Color{0x0f172aU}},
            {"lined", PageTypeFormat::Lined, Color{0xffffffU}, Color{0x0f172aU}},
            {"dotted", PageTypeFormat::Dotted, Color{0xffffffU}, Color{0x0f172aU}},
            {"whiteboard", PageTypeFormat::Plain, Color{0xf4f5f7U}, Color{0x0f172aU}},
    }};

    for (const auto& exp: expected) {
        const auto found = BoardTemplateCatalog::findById(exp.id);
        ASSERT_TRUE(found.has_value()) << "Missing required template id: " << exp.id;
        EXPECT_FALSE(found->title.empty());
        EXPECT_FALSE(found->subtitle.empty());
        EXPECT_EQ(found->format, exp.format) << "Template " << exp.id;
        EXPECT_EQ(found->backgroundColor, exp.bg) << "Template " << exp.id;
        EXPECT_EQ(found->defaultPenColor, exp.pen) << "Template " << exp.id;
    }

    const auto sci = BoardTemplateCatalog::findById("scientific-grid");
    ASSERT_TRUE(sci.has_value());
    EXPECT_EQ(sci->config, "r1=14.17,bli=5,blw=1.1");

    const auto iso = BoardTemplateCatalog::findById("isometric-3d");
    ASSERT_TRUE(iso.has_value());
    EXPECT_EQ(iso->config, "r1=13");

    EXPECT_FALSE(BoardTemplateCatalog::findById("non-existent-template").has_value());
}

TEST(NewBoardHubTest, ApplyTemplateConfiguresPageTypeAndColor) {
    GladeSearchpath gladePath = createTestGladeSearchpath();
    auto control = std::make_unique<Control>(nullptr, &gladePath);
    ASSERT_NE(control->getDocument(), nullptr);
    ASSERT_NE(control->getSettings(), nullptr);
    ASSERT_NE(control->getToolHandler(), nullptr);

    SettingsRestoreGuard guard{control->getSettings(), control->getSettings()->getPageTemplateSettings()};

    // Start with one page (simulating a freshly opened document without MainWindow)
    control->addDefaultPage(std::nullopt);
    ASSERT_EQ(control->getDocument()->getPageCount(), 1U);

    for (const auto& spec: BoardTemplateCatalog::getDefaultTemplates()) {
        control->applyBoardTemplate(spec);

        PageRef page0 = control->getDocument()->getPage(0);
        ASSERT_NE(page0, nullptr);
        EXPECT_EQ(page0->getBackgroundType().format, spec.format) << "Template " << spec.id;
        EXPECT_EQ(page0->getBackgroundType().config, spec.config) << "Template " << spec.id;
        EXPECT_EQ(page0->getBackgroundColor(), spec.backgroundColor) << "Template " << spec.id;

        const auto& tpl = control->getSettings()->getPageTemplateSettings();
        EXPECT_EQ(tpl.getBackgroundType().format, spec.format) << "Template " << spec.id;
        EXPECT_EQ(tpl.getBackgroundType().config, spec.config) << "Template " << spec.id;
        EXPECT_EQ(tpl.getBackgroundColor(), spec.backgroundColor) << "Template " << spec.id;
        EXPECT_FALSE(tpl.isCopyLastPageSettings()) << "Template " << spec.id;

        EXPECT_EQ(control->getToolHandler()->getTool(TOOL_PEN).getColor(), spec.defaultPenColor)
                << "Template " << spec.id;
    }

    // Verify subsequent pages created from PageTemplateSettings inherit the last applied template
    const auto iso = BoardTemplateCatalog::findById("isometric-3d");
    ASSERT_TRUE(iso.has_value());
    control->applyBoardTemplate(*iso);
    control->addDefaultPage(std::nullopt);
    ASSERT_EQ(control->getDocument()->getPageCount(), 2U);
    PageRef page1 = control->getDocument()->getPage(1);
    ASSERT_NE(page1, nullptr);
    EXPECT_EQ(page1->getBackgroundType().format, PageTypeFormat::IsoGraph);
    EXPECT_EQ(page1->getBackgroundType().config, "r1=13");
    EXPECT_EQ(page1->getBackgroundColor(), Color{0xffffffU});

    // Verify insertNewPage always inherits the current page's custom background (e.g. crumpled lined paper) & size
    PageRef current = control->getDocument()->getPage(0);
    ASSERT_NE(current, nullptr);
    PageType linedPt(PageTypeFormat::Lined);
    constexpr Color crumpledPaper{0xF1F3F5U};
    current->setBackgroundType(linedPt);
    current->setBackgroundColor(crumpledPaper);
    current->setSize(900.0, 620.0);

    control->insertNewPage(1, /*automatedInsertion=*/true);
    ASSERT_EQ(control->getDocument()->getPageCount(), 3U);
    PageRef inserted = control->getDocument()->getPage(1);
    ASSERT_NE(inserted, nullptr);
    EXPECT_EQ(inserted->getBackgroundType().format, PageTypeFormat::Lined);
    EXPECT_EQ(inserted->getBackgroundColor(), crumpledPaper);
    EXPECT_NEAR(inserted->getWidth(), 900.0, 1e-6);
    EXPECT_NEAR(inserted->getHeight(), 620.0, 1e-6);
}

TEST(NewBoardHubTest, UrlCleanupAndCpp23Active) {
    // Compile-time check above ensures __cplusplus >= 202100L; also verify at runtime
    EXPECT_GE(__cplusplus, 202100L);

    const fs::path rootDir(PROJECT_SOURCE_DIR);
    const fs::path aboutPath = rootDir / "src" / "core" / "gui" / "dialog" / "AboutDialog.cpp";
    const fs::path msgBoxPath = rootDir / "src" / "util" / "SrbMsgBox.cpp";

    const std::string aboutText = readTextFile(aboutPath);
    const std::string msgBoxText = readTextFile(msgBoxPath);
    ASSERT_FALSE(aboutText.empty()) << "Failed to read " << aboutPath;
    ASSERT_FALSE(msgBoxText.empty()) << "Failed to read " << msgBoxPath;

    constexpr std::string_view expectedUrl = "https://ridasersif.github.io/sersifBoard/";
    constexpr std::string_view oldDomain = "taalim.sersifacademie.ma";

    EXPECT_NE(aboutText.find(expectedUrl), std::string::npos);
    EXPECT_EQ(aboutText.find(oldDomain), std::string::npos);

    EXPECT_NE(msgBoxText.find(expectedUrl), std::string::npos);
    EXPECT_EQ(msgBoxText.find(oldDomain), std::string::npos);
}

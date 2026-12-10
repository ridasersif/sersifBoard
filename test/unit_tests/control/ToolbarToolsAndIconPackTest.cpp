/*
 * Sersif Board
 *
 * Acceptance & regression tests for Milestone M4:
 * - ToolbarToolsCatalog completeness (visible & default-excluded tools)
 * - ToolbarToolsCatalog::isToolVisibleOnToolbar overrides & null-guards
 * - All 5 icon packs (emoji, apple, studio-color, monoline, playful-emoji)
 *   covering index.theme, all 166 required icons, and every catalog tool icon
 *
 * @license GNU GPLv2 or later
 */

#include <array>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <config-test.h>
#include <gtest/gtest.h>

#include "control/settings/Settings.h"
#include "filesystem.h"
#include "gui/toolbarMenubar/ToolbarToolsCatalog.h"
#include "gui/toolbarMenubar/model/ToolbarData.h"

namespace {

struct TempFileCleanup {
    fs::path path;
    ~TempFileCleanup() {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

auto readTextFile(const fs::path& filePath) -> std::string {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

}  // namespace

TEST(ToolbarToolsAndIconPackTest, catalogContainsVisibleAndDefaultExcludedTools) {
    const auto& allTools = ToolbarToolsCatalog::getAllTools();
    EXPECT_GE(allTools.size(), 80U);

    const std::array<const char*, 12> expectedVisibleTools = {
            "PEN",       "HIGHLIGHTER", "ERASER",        "RULER",
            "TEXT",      "MATH_TEX",    "IMAGE",         "LASER_POINTER",
            "VERTICAL_SPACE", "AUDIO_RECORDING", "PAGE_SPIN", "COLOR_SELECT",
    };
    for (const char* toolId: expectedVisibleTools) {
        const auto* meta = ToolbarToolsCatalog::findTool(toolId);
        ASSERT_NE(meta, nullptr) << "Missing expected visible tool in catalog: " << toolId;
        EXPECT_FALSE(meta->defaultExcluded) << "Tool should not be defaultExcluded: " << toolId;
        EXPECT_FALSE(ToolbarToolsCatalog::isDefaultExcludedTool(toolId));
    }

    const std::array<const char*, 4> expectedDefaultExcludedTools = {
            "COMPASS",
            "SETSQUARE",
            "ROTATION_SNAPPING",
            "GRID_SNAPPING",
    };
    for (const char* toolId: expectedDefaultExcludedTools) {
        const auto* meta = ToolbarToolsCatalog::findTool(toolId);
        ASSERT_NE(meta, nullptr) << "Missing default-excluded tool in catalog: " << toolId;
        EXPECT_TRUE(meta->defaultExcluded) << "Tool must have defaultExcluded == true: " << toolId;
        EXPECT_TRUE(ToolbarToolsCatalog::isDefaultExcludedTool(toolId));
        EXPECT_NE(meta->iconName, nullptr);
    }

    const auto* spotlight = ToolbarToolsCatalog::findTool("SPOTLIGHT_MODE");
    ASSERT_NE(spotlight, nullptr) << "Missing SPOTLIGHT_MODE in catalog";
    EXPECT_FALSE(spotlight->defaultExcluded);
    EXPECT_STREQ(spotlight->iconName, "sersif-tool-spotlight");
    EXPECT_STREQ(spotlight->defaultToolbar, "toolbarBottom1");
}

TEST(ToolbarToolsAndIconPackTest, isToolVisibleOnToolbarRespectsOverridesAndNullGuards) {
    ToolbarData activeToolbar(false);
    activeToolbar.setId("test-toolbar");
    activeToolbar.setName("Test Toolbar");
    activeToolbar.insertItem("toolbarTop1", "OPEN", 0);
    activeToolbar.insertItem("toolbarTop1", "SAVE", 1);
    activeToolbar.insertItem("toolbarTop2", "PEN", 0);
    activeToolbar.insertItem("toolbarTop2", "ERASER", 1);
    activeToolbar.insertItem("toolbarTop2", "RULER", 2);
    activeToolbar.insertItem("toolbarBottom1", "ZOOM_FIT", 0);

    const fs::path cfgPath = fs::temp_directory_path() / "sersifboard-tool-visibility-catalog-test.xml";
    TempFileCleanup guard{cfgPath};
    Settings settings(cfgPath);
    settings.transactionStart();

    // 1. Default behavior (no overrides)
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("PEN", &activeToolbar, &settings));
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("ERASER", &activeToolbar, &settings));
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("ZOOM_FIT", &activeToolbar, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("SPOTLIGHT_MODE", &activeToolbar, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("COMPASS", &activeToolbar, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("SETSQUARE", &activeToolbar, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("ROTATION_SNAPPING", &activeToolbar, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("GRID_SNAPPING", &activeToolbar, &settings));

    // 2. Default-excluded & non-preset tools enabled via override -> true
    for (const char* toolId: {"COMPASS", "SETSQUARE", "ROTATION_SNAPPING", "GRID_SNAPPING", "SPOTLIGHT_MODE"}) {
        settings.setToolbarToolVisibilityOverride(toolId, true);
        EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar(toolId, &activeToolbar, &settings))
                << "Expected override=true to make tool visible: " << toolId;
    }

    // 3. Active preset tools disabled via override -> false
    for (const char* toolId: {"PEN", "ERASER"}) {
        settings.setToolbarToolVisibilityOverride(toolId, false);
        EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar(toolId, &activeToolbar, &settings))
                << "Expected override=false to hide preset tool: " << toolId;
    }
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("RULER", &activeToolbar, &settings));

    // 4. Null-guard checks
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("PEN", &activeToolbar, nullptr));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("COMPASS", &activeToolbar, nullptr));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("SPOTLIGHT_MODE", &activeToolbar, nullptr));

    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("RULER", nullptr, &settings));
    EXPECT_TRUE(ToolbarToolsCatalog::isToolVisibleOnToolbar("COMPASS", nullptr, &settings));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("PEN", nullptr, &settings));

    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("PEN", nullptr, nullptr));
    EXPECT_FALSE(ToolbarToolsCatalog::isToolVisibleOnToolbar("", &activeToolbar, &settings));
}

TEST(ToolbarToolsAndIconPackTest, allFiveIconPacksCompleteAndValidSvg) {
    const fs::path uiDir(GET_UI_FOLDER);

    // 161 baseline required icons + 5 new M2 icons = 166 required icons
    std::vector<std::string> requiredIcons = {
            // HeaderBar, Chrome, File & Edit
            "sersif-settings",
            "sersif-pdf-doc",
            "sersif-pdf-open",
            "sersif-pdf-save",
            "sersif-cut",
            "sersif-close",
            "srb-document-new",
            "srb-document-open",
            "srb-document-save",
            "srb-document-export-pdf",
            "srb-document-print",
            "srb-edit-undo",
            "srb-edit-redo",
            "srb-edit-cut",
            "srb-edit-copy",
            "srb-edit-paste",

            // Creative Toolbar & Sub-items
            "srb-tool-pencil",
            "srb-tool-eraser",
            "srb-tool-highlighter",
            "srb-laser-pointer",
            "srb-combo-selection",
            "srb-select-rect",
            "srb-select-lasso",
            "srb-select-multilayer-rect",
            "srb-select-multilayer-lasso",
            "srb-object-select",
            "srb-object-play",
            "srb-select-pdf-text-ht",
            "srb-select-pdf-text-area",
            "srb-vertical-space",
            "srb-hand",
            "srb-tool-text",
            "srb-tool-math-tex",
            "srb-tool-image",
            "srb-tool-link",
            "srb-default",
            "srb-combo-drawing-type",
            "srb-draw-rect",
            "srb-draw-ellipse",
            "srb-draw-arrow",
            "srb-draw-double-arrow",
            "srb-draw-coordinate-system",
            "srb-draw-line",
            "srb-draw-spline",
            "srb-shape-recognizer",
            "srb-line-style-plain",
            "srb-line-style-dash",
            "srb-line-style-dash-dot",
            "srb-line-style-dot",
            "srb-line-style-plain-with-pen",
            "srb-line-style-dash-with-pen",
            "srb-line-style-dash-dot-with-pen",
            "srb-line-style-dot-with-pen",
            "srb-thickness-finer",
            "srb-thickness-fine",
            "srb-thickness-medium",
            "srb-thickness-thick",
            "srb-thickness-thicker",
            "srb-fill",
            "srb-fill-opacity",
            "srb-font-button",
            "format-justify-left",
            "format-justify-center",
            "format-justify-right",
            "format-justify-fill",
            "format-text-underline",
            "format-text-strikethrough",

            // Bottom Bar, Navigation, Board & View
            "srb-page-spinner",
            "srb-combo-layer",
            "srb-page-add",
            "srb-page-delete",
            "srb-page-annotated-next",
            "go-first",
            "go-previous",
            "go-next",
            "go-last",
            "go-up",
            "go-down",
            "go-top",
            "srb-go-to",
            "srb-navigate-back",
            "srb-navigate-forward",
            "srb-show-paired-pages",
            "srb-presentation-mode",
            "srb-fullscreen",
            "zoom-in",
            "zoom-out",
            "zoom-fit-best",
            "zoom-original",
            "srb-zoom-slider",

            // Sidebar, Activity Bar, Project Tabs, Page Config & Explorer
            "sersif-act-explorer",
            "sersif-act-pages",
            "sersif-act-index",
            "sersif-act-layers",
            "sersif-act-layers-preview",
            "sersif-sidebar-projects",
            "sersif-tab-doc",
            "sersif-tab-boards",
            "sersif-tab-bg",
            "sersif-tab-headers",
            "sersif-tab-lines",
            "sersif-tab-watermarks",
            "sersif-explorer-folder",
            "sersif-explorer-folder-open",
            "sersif-explorer-folder-add",
            "sersif-explorer-new",
            "sersif-explorer-open",
            "sersif-explorer-refresh",
            "sersif-orient-landscape",
            "sersif-orient-portrait",
            "sersif-menu-board",
            "sersif-menu-header",
            "sersif-menu-wm",
            "sersif-sec-bg",
            "sersif-sec-format",
            "sersif-sec-headers",
            "sersif-sec-lines",
            "sersif-sec-orient",
            "sersif-sec-palette",
            "sersif-sec-preview",
            "sersif-sec-watermarks",
            "srb-sidebar-index",
            "srb-sidebar-layer",
            "srb-sidebar-layerstack",
            "srb-sidebar-page-preview",
            "srb-sidebar-show",

            // Dialogs, Audio, Separators & Standard/Symbolic UI
            "dialog-ok",
            "dialog-cancel",
            "dialog-close",
            "dialog-information",
            "document-new",
            "image-missing",
            "edit-delete",
            "edit-find",
            "edit-find-symbolic",
            "edit-copy",
            "list-add",
            "list-remove",
            "preferences-system",
            "pan-down-symbolic",
            "go-previous-symbolic",
            "go-next-symbolic",
            "window-close",
            "window-close-symbolic",
            "window-maximize-symbolic",
            "window-minimize-symbolic",
            "window-restore-symbolic",
            "srb-audio-record",
            "srb-audio-playback-pause",
            "srb-audio-playback-stop",
            "srb-audio-seek-forwards",
            "srb-audio-seek-backwards",
            "srb-toolbars-manage",
            "srb-toolbars-customize",
            "srb-touch-drawing",
            "srb-floating-toolbox",
            "srb-separator",
            "srb-spacer",
            "srb-transparent",
            "srb-move",
            "srb-wrap",

            // 5 new M2 tools/snapping icons
            "sersif-tool-compass",
            "sersif-tool-setsquare",
            "sersif-snap-rotation",
            "sersif-snap-grid",
            "sersif-tool-spotlight",
    };

    ASSERT_EQ(requiredIcons.size(), 166U);

    // Union with every non-null ToolbarToolMeta::iconName from ToolbarToolsCatalog::getAllTools()
    std::set<std::string> iconsToCheck(requiredIcons.begin(), requiredIcons.end());
    for (const auto& tool: ToolbarToolsCatalog::getAllTools()) {
        if (tool.iconName != nullptr) {
            iconsToCheck.insert(tool.iconName);
        }
    }

    struct PackLocation {
        const char* id;
        fs::path hicolorDir;
    };
    const std::array<PackLocation, 5> packs = {{
            {"emoji", uiDir / "icons" / "hicolor"},
            {"apple", uiDir / "icon-packs" / "apple" / "hicolor"},
            {"studio-color", uiDir / "icon-packs" / "studio-color" / "hicolor"},
            {"monoline", uiDir / "icon-packs" / "monoline" / "hicolor"},
            {"playful-emoji", uiDir / "icon-packs" / "playful-emoji" / "hicolor"},
    }};

    for (const auto& pack: packs) {
        SCOPED_TRACE(::testing::Message() << "Pack: " << pack.id);
        ASSERT_TRUE(fs::is_directory(pack.hicolorDir)) << "Missing pack hicolor dir: " << pack.hicolorDir;
        EXPECT_TRUE(fs::is_regular_file(pack.hicolorDir / "index.theme"))
                << "Missing index.theme in pack: " << pack.id;

        const fs::path actionsDir = pack.hicolorDir / "scalable" / "actions";
        ASSERT_TRUE(fs::is_directory(actionsDir)) << "Missing scalable/actions dir: " << actionsDir;

        for (const auto& iconId: iconsToCheck) {
            const fs::path svgPath = actionsDir / (iconId + ".svg");
            EXPECT_TRUE(fs::is_regular_file(svgPath)) << "Pack '" << pack.id << "' missing SVG: " << svgPath;
            if (fs::is_regular_file(svgPath)) {
                EXPECT_GT(fs::file_size(svgPath), 0U) << "Empty SVG in pack '" << pack.id << "': " << svgPath;
                const std::string svgContent = readTextFile(svgPath);
                EXPECT_NE(svgContent.find("<svg"), std::string::npos)
                        << "Invalid SVG (missing <svg) in pack '" << pack.id << "': " << svgPath;
            }
        }
    }
}

TEST(ToolbarToolsAndIconPackTest, settingsModalCssSpecificityAndThemesContract) {
    const fs::path mainWindowCpp = fs::path(PROJECT_SOURCE_DIR) / "src" / "core" / "gui" / "MainWindow.cpp";
    ASSERT_TRUE(fs::is_regular_file(mainWindowCpp)) << "Missing MainWindow.cpp at " << mainWindowCpp;
    const std::string src = readTextFile(mainWindowCpp);
    ASSERT_FALSE(src.empty());

    // All 6 studio themes must be handled in MainWindow theme palette/CSS generator
    for (const char* themeId: {"eclipse", "light", "ocean", "forest", "sand", "lavender"}) {
        EXPECT_NE(src.find(std::string("\"") + themeId + "\""), std::string::npos)
                << "Missing studio theme in MainWindow.cpp: " << themeId;
    }

    // CSS specificity regression guard: .sersif-pen-sub and modal badges/headers must meet or exceed
    // `window#sersifSettingsModal .sersif-modal-page label` specificity (1,1,2)
    const std::array<const char*, 15> requiredSelectors = {
            "window#sersifSettingsModal .sersif-modal-page label.sersif-pen-sub",
            "window#sersifPageConfigModal .sersif-modal-page label.sersif-pen-sub",
            "window#sersifSettingsModal .sersif-search-empty label.sersif-pen-sub",
            "window#sersifSettingsModal label.sersif-search-badge",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-search-cat-hdr",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-theme-title",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-theme-badge",
            "window#sersifSettingsModal .sersif-modal-page .sersif-theme-card:checked label.sersif-theme-badge",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-iconpack-title",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-iconpack-badge",
            "window#sersifSettingsModal .sersif-modal-page .sersif-iconpack-card:checked label.sersif-iconpack-badge",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-tool-badge",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-tool-status-on",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-tool-status-off",
            "window#sersifSettingsModal .sersif-modal-page label.sersif-modal-check-badge",
    };
    for (const char* selector: requiredSelectors) {
        EXPECT_NE(src.find(selector), std::string::npos)
                << "Missing CSS specificity selector in MainWindow.cpp: " << selector;
    }
}

namespace {

auto extractPoQuotedFragment(const std::string& line) -> std::string {
    const size_t first = line.find('"');
    const size_t last = line.rfind('"');
    if (first == std::string::npos || last == std::string::npos || last <= first) {
        return {};
    }
    std::string out;
    out.reserve(last - first);
    for (size_t i = first + 1; i < last; ++i) {
        if (line[i] == '\\' && i + 1 < last) {
            const char next = line[++i];
            switch (next) {
                case 'n':
                    out.push_back('\n');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '"':
                    out.push_back('"');
                    break;
                default:
                    out.push_back(next);
                    break;
            }
        } else {
            out.push_back(line[i]);
        }
    }
    return out;
}

auto parsePoCatalog(const std::string& content) -> std::map<std::string, std::string> {
    std::map<std::string, std::string> catalog;
    std::istringstream iss(content);
    std::string line;
    enum class Section { NONE, MSGID, MSGSTR } section = Section::NONE;
    std::string curMsgid;
    std::string curMsgstr;

    auto flush = [&]() {
        if (!curMsgid.empty()) {
            catalog[curMsgid] = curMsgstr;
        }
        curMsgid.clear();
        curMsgstr.clear();
        section = Section::NONE;
    };

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            flush();
            continue;
        }
        if (line[0] == '#') {
            continue;
        }
        if (line.rfind("msgid ", 0) == 0) {
            flush();
            section = Section::MSGID;
            curMsgid += extractPoQuotedFragment(line);
        } else if (line.rfind("msgstr ", 0) == 0) {
            section = Section::MSGSTR;
            curMsgstr += extractPoQuotedFragment(line);
        } else if (line[0] == '"') {
            if (section == Section::MSGID) {
                curMsgid += extractPoQuotedFragment(line);
            } else if (section == Section::MSGSTR) {
                curMsgstr += extractPoQuotedFragment(line);
            }
        }
    }
    flush();
    return catalog;
}

}  // namespace

TEST(ToolbarToolsAndIconPackTest, all42TranslationCatalogsHaveKeyNewStrings) {
    const fs::path poDir = fs::path(PROJECT_SOURCE_DIR) / "po";
    ASSERT_TRUE(fs::is_directory(poDir)) << "Missing po directory: " << poDir;

    const std::array<const char*, 42> expectedLocales = {
            "af_ZA", "ar",    "bn_BD", "ca",    "cs",    "da",    "de",    "el",    "en_GB", "eo_UY", "es",
            "eu",    "fi",    "fr",    "gl",    "he",    "hi",    "hu",    "id",    "it",    "ja",    "ka_GE",
            "ko",    "ml_IN", "nl",    "no",    "pl",    "pt_BR", "pt_PT", "ro",    "ru",    "si_LK", "sl_SI",
            "sv",    "ta_IN", "th",    "tr",    "uk_UA", "vi",    "zh_CN", "zh_HK", "zh_TW",
    };

    const std::array<const char*, 8> requiredMsgids = {
            "Sersif Board Settings",
            "Search settings and tools...",
            "Toolbar Tools",
            "Toolbar Icon & Emoji Pack",
            "Spotlight Mode (F8)",
            "Search languages...",
            "No matching language",
            "Apple SF Pro",
    };

    size_t poFileCount = 0;
    for (const auto& entry: fs::directory_iterator(poDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".po") {
            ++poFileCount;
        }
    }
    EXPECT_EQ(poFileCount, 42U) << "Expected exactly 42 .po catalogs under po/";

    for (const char* locale: expectedLocales) {
        SCOPED_TRACE(::testing::Message() << "Locale catalog: " << locale);
        const fs::path poPath = poDir / (std::string(locale) + ".po");
        ASSERT_TRUE(fs::is_regular_file(poPath)) << "Missing .po file: " << poPath;
        const std::string content = readTextFile(poPath);
        ASSERT_FALSE(content.empty()) << "Empty .po file: " << poPath;

        if (std::string_view(locale) == "ar") {
            EXPECT_NE(content.find("Language: ar_SA"), std::string::npos)
                    << "po/ar.po must preserve Language: ar_SA";
        }

        const auto catalog = parsePoCatalog(content);
        for (const char* msgid: requiredMsgids) {
            auto it = catalog.find(msgid);
            ASSERT_NE(it, catalog.end()) << "po/" << locale << ".po missing msgid \"" << msgid << "\"";
            EXPECT_FALSE(it->second.empty()) << "po/" << locale << ".po has empty msgstr for \"" << msgid << "\"";
        }
    }
}

TEST(ToolbarToolsAndIconPackTest, languageConfigGuiCoversAllLocalesAndCairoFlags) {
    const fs::path guiCpp =
            fs::path(PROJECT_SOURCE_DIR) / "src" / "core" / "gui" / "dialog" / "LanguageConfigGui.cpp";
    ASSERT_TRUE(fs::is_regular_file(guiCpp)) << "Missing LanguageConfigGui.cpp at " << guiCpp;
    const std::string src = readTextFile(guiCpp);
    ASSERT_FALSE(src.empty());

    // Zero Unicode regional-indicator flag emojis (UTF-8 U+1F1E6..U+1F1FF starts with 0xF0 0x9F 0x87)
    EXPECT_EQ(src.find("\xF0\x9F\x87"), std::string::npos)
            << "LanguageConfigGui.cpp must not use Unicode regional-indicator flag emojis";

    // High-DPI @2x Cairo vector flag rendering & Moroccan flag colors for "ar"
    EXPECT_NE(src.find("cairo_surface_set_device_scale"), std::string::npos);
    EXPECT_NE(src.find("gtk_image_new_from_surface"), std::string::npos);
    EXPECT_NE(src.find("0xC1272D"), std::string::npos) << "Missing Moroccan flag red #C1272D for ar";
    EXPECT_NE(src.find("0x006233"), std::string::npos) << "Missing Moroccan flag green #006233 for ar";

    // Exact "en" insertion check (not startsWith which would be suppressed by "en_GB")
    EXPECT_NE(src.find("std::find(discoveredLocales.begin(), discoveredLocales.end(), \"en\")"), std::string::npos);

    // System Default ("") entry & flag branch
    EXPECT_NE(src.find("System Default"), std::string::npos);
    EXPECT_NE(src.find("locale.empty()"), std::string::npos);

    // All 42 .po locales + "en" (43 locales) present in LOCALE_META_TABLE and flag renderer
    const std::array<const char*, 43> allLocales = {
            "af_ZA", "ar",    "bn_BD", "ca",    "cs",    "da",    "de",    "el",    "en",    "en_GB", "eo_UY",
            "es",    "eu",    "fi",    "fr",    "gl",    "he",    "hi",    "hu",    "id",    "it",    "ja",
            "ka_GE", "ko",    "ml_IN", "nl",    "no",    "pl",    "pt_BR", "pt_PT", "ro",    "ru",    "si_LK",
            "sl_SI", "sv",    "ta_IN", "th",    "tr",    "uk_UA", "vi",    "zh_CN", "zh_HK", "zh_TW",
    };
    for (const char* loc: allLocales) {
        const std::string tableEntry = std::string("{\"") + loc + "\",";
        EXPECT_NE(src.find(tableEntry), std::string::npos)
                << "LOCALE_META_TABLE missing locale: " << loc;
        const std::string flagBranch = std::string("locale == \"") + loc + "\"";
        EXPECT_NE(src.find(flagBranch), std::string::npos)
                << "renderLocaleFlagSurface missing Cairo flag branch for locale: " << loc;
    }
}

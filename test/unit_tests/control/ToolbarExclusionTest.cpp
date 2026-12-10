/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <config-test.h>
#include <gtest/gtest.h>
#include <libxml/parser.h>
#include <libxml/tree.h>

#include "filesystem.h"

namespace {

auto readTextFile(const fs::path& filePath) -> std::string {
    std::ifstream ifs(filePath, std::ios::binary);
    EXPECT_TRUE(ifs.is_open()) << "Failed to open file: " << filePath.string();
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

auto trim(const std::string& s) -> std::string {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

auto toLower(std::string s) -> std::string {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

auto splitCsvTokens(const std::string& value) -> std::vector<std::string> {
    std::vector<std::string> tokens;
    std::stringstream ss(value);
    std::string item;
    while (std::getline(ss, item, ',')) {
        auto t = trim(item);
        if (!t.empty()) {
            tokens.push_back(std::move(t));
        }
    }
    return tokens;
}

auto stripMnemonic(std::string s) -> std::string {
    s.erase(std::remove(s.begin(), s.end(), '_'), s.end());
    return s;
}

struct IniSection {
    std::string name;
    std::map<std::string, std::string> entries;
    std::vector<std::string> rawLines;
};

auto parseIniSections(const std::string& content) -> std::vector<IniSection> {
    std::vector<IniSection> sections;
    std::istringstream iss(content);
    std::string line;
    IniSection* current = nullptr;

    while (std::getline(iss, line)) {
        auto trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            sections.push_back(IniSection{trim(trimmed.substr(1, trimmed.size() - 2)), {}, {}});
            current = &sections.back();
            continue;
        }
        if (current) {
            current->rawLines.push_back(trimmed);
            auto eqPos = trimmed.find('=');
            if (eqPos != std::string::npos) {
                auto key = trim(trimmed.substr(0, eqPos));
                auto val = trim(trimmed.substr(eqPos + 1));
                current->entries[key] = val;
            }
        }
    }
    return sections;
}

auto getXmlAttr(xmlNodePtr node, const char* attrName) -> std::string {
    xmlChar* prop = xmlGetProp(node, reinterpret_cast<const xmlChar*>(attrName));
    if (!prop) {
        return "";
    }
    std::string res(reinterpret_cast<const char*>(prop));
    xmlFree(prop);
    return res;
}

auto getXmlText(xmlNodePtr node) -> std::string {
    xmlChar* content = xmlNodeGetContent(node);
    if (!content) {
        return "";
    }
    std::string res(reinterpret_cast<const char*>(content));
    xmlFree(content);
    return res;
}

auto getSubmenuLabel(xmlNodePtr submenuNode) -> std::string {
    for (xmlNodePtr child = submenuNode->children; child != nullptr; child = child->next) {
        if (child->type == XML_ELEMENT_NODE &&
            xmlStrcmp(child->name, reinterpret_cast<const xmlChar*>("attribute")) == 0 &&
            getXmlAttr(child, "name") == "label") {
            return trim(getXmlText(child));
        }
    }
    return "";
}

void collectMenuActions(xmlNodePtr root, std::vector<std::string>& actions) {
    for (xmlNodePtr node = root->children; node != nullptr; node = node->next) {
        if (node->type != XML_ELEMENT_NODE) {
            continue;
        }
        if (xmlStrcmp(node->name, reinterpret_cast<const xmlChar*>("attribute")) == 0 &&
            getXmlAttr(node, "name") == "action") {
            actions.push_back(trim(getXmlText(node)));
        }
        collectMenuActions(node, actions);
    }
}

}  // namespace

TEST(ToolbarExclusionTest, toolbarIniContainsExactSersifBoardAndNoExcludedItems) {
    const fs::path iniPath = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "toolbar.ini.in";
    ASSERT_TRUE(fs::exists(iniPath)) << "Missing toolbar.ini.in at " << iniPath.string();

    const std::string content = readTextFile(iniPath);
    const auto sections = parseIniSections(content);
    ASSERT_FALSE(sections.empty()) << "No sections found in toolbar.ini.in";

    const IniSection* sersifSection = nullptr;
    for (const auto& sec: sections) {
        if (sec.name == "Sersif Board") {
            sersifSection = &sec;
            break;
        }
    }
    ASSERT_NE(sersifSection, nullptr) << "Missing [Sersif Board] preset in toolbar.ini.in";

    const std::vector<std::string> expectedTop1 = {
            "OPEN", "SAVE", "PRINT", "SEPARATOR", "UNDO", "REDO", "SEPARATOR", "CUT", "COPY", "PASTE",
    };
    const std::string expectedTop2String =
            "PEN,PLAIN,DASHED,DASH-/ DOTTED,DOTTED,SEPARATOR,HIGHLIGHTER,LASER_POINTER,ERASER,SEPARATOR,SELECT,"
            "VERTICAL_SPACE,HAND,SEPARATOR,TEXT,MATH_TEX,IMAGE,SEPARATOR,DRAW,TOOL_FILL,SEPARATOR,COLOR(0),COLOR(1),"
            "COLOR(2),COLOR(3),COLOR(4),COLOR(5),COLOR(6),COLOR(7),COLOR(8),COLOR(9),COLOR(10),COLOR_SELECT,"
            "SEPARATOR,FINE,MEDIUM,THICK";
    const std::vector<std::string> expectedTop2 = {
            "PEN",      "PLAIN",       "DASHED",        "DASH-/ DOTTED", "DOTTED",    "SEPARATOR",
            "HIGHLIGHTER", "LASER_POINTER", "ERASER",   "SEPARATOR",
            "SELECT",   "VERTICAL_SPACE", "HAND",       "SEPARATOR",
            "TEXT",     "MATH_TEX",    "IMAGE",         "SEPARATOR",
            "DRAW",     "TOOL_FILL",   "SEPARATOR",
            "COLOR(0)", "COLOR(1)",    "COLOR(2)",      "COLOR(3)", "COLOR(4)",  "COLOR(5)",
            "COLOR(6)", "COLOR(7)",    "COLOR(8)",      "COLOR(9)", "COLOR(10)", "COLOR_SELECT", "SEPARATOR",
            "FINE",     "MEDIUM",      "THICK",
    };
    const std::vector<std::string> expectedBottom1 = {
            "PAGE_SPIN",       "SEPARATOR",        "LAYER",          "GOTO_FIRST", "GOTO_NEXT_ANNOTATED_PAGE",
            "GOTO_LAST",       "INSERT_NEW_PAGE",  "DELETE_CURRENT_PAGE", "SPACER",
            "PAIRED_PAGES",    "PRESENTATION_MODE","ZOOM_100",       "ZOOM_FIT",   "ZOOM_OUT",
            "ZOOM_SLIDER",     "ZOOM_IN",          "SEPARATOR",      "FULLSCREEN",
    };

    ASSERT_TRUE(sersifSection->entries.count("toolbarTop1")) << "Missing toolbarTop1 in [Sersif Board]";
    ASSERT_TRUE(sersifSection->entries.count("toolbarTop2")) << "Missing toolbarTop2 in [Sersif Board]";
    ASSERT_TRUE(sersifSection->entries.count("toolbarBottom1")) << "Missing toolbarBottom1 in [Sersif Board]";

    EXPECT_EQ(splitCsvTokens(sersifSection->entries.at("toolbarTop1")), expectedTop1);
    EXPECT_EQ(sersifSection->entries.at("toolbarTop2"), expectedTop2String);
    EXPECT_EQ(splitCsvTokens(sersifSection->entries.at("toolbarTop2")), expectedTop2);
    EXPECT_EQ(splitCsvTokens(sersifSection->entries.at("toolbarBottom1")), expectedBottom1);

    const std::set<std::string> excludedExactTokens = {
            "COMPASS",
            "SETSQUARE",
            "ROTATION_SNAPPING",
            "GRID_SNAPPING",
            "AI",
            "HORIZONTAL_SPACE",
            "WHITEOUT",
    };
    const std::array<std::string, 7> excludedSubstrings = {
            "COMPASS",
            "SETSQUARE",
            "ROTATION_SNAPPING",
            "GRID_SNAPPING",
            "Plugin::",
            "HORIZONTAL_SPACE",
            "WHITEOUT",
    };

    for (const auto& sec: sections) {
        for (const auto& rawLine: sec.rawLines) {
            for (const auto& forbidden: excludedSubstrings) {
                EXPECT_EQ(rawLine.find(forbidden), std::string::npos)
                        << "Preset [" << sec.name << "] contains forbidden item \"" << forbidden << "\" in line: "
                        << rawLine;
            }
            EXPECT_EQ(toLower(rawLine).find("whiteout"), std::string::npos)
                    << "Preset [" << sec.name << "] contains case-insensitive whiteout in line: " << rawLine;
        }

        for (const auto& [key, val]: sec.entries) {
            if (key.rfind("toolbar", 0) != 0) {
                continue;
            }
            for (const auto& token: splitCsvTokens(val)) {
                EXPECT_EQ(excludedExactTokens.count(token), 0U)
                        << "Preset [" << sec.name << "] key " << key << " contains excluded token: " << token;
                EXPECT_EQ(token.rfind("Plugin::", 0), std::string::npos)
                        << "Preset [" << sec.name << "] key " << key << " contains Plugin:: token: " << token;
            }
        }
    }
}

TEST(ToolbarExclusionTest, mainMenubarHasSevenEnglishMenusSnappingAndNoExcludedItems) {
    const fs::path menubarPath = fs::path(GET_UI_FOLDER) / "mainmenubar.xml";
    ASSERT_TRUE(fs::exists(menubarPath)) << "Missing mainmenubar.xml at " << menubarPath.string();

    const std::string content = readTextFile(menubarPath);
    const std::string lowerContent = toLower(content);

    EXPECT_EQ(content.find("win.compass"), std::string::npos);
    EXPECT_EQ(content.find("win.setsquare"), std::string::npos);
    EXPECT_EQ(lowerContent.find("extensions"), std::string::npos);
    EXPECT_EQ(lowerContent.find("journal"), std::string::npos);
    EXPECT_EQ(lowerContent.find("plugin"), std::string::npos);
    EXPECT_EQ(lowerContent.find("whiteout"), std::string::npos);

    xmlDocPtr doc = xmlReadMemory(content.data(), static_cast<int>(content.size()), "mainmenubar.xml", nullptr, 0);
    ASSERT_NE(doc, nullptr) << "Failed to parse mainmenubar.xml as XML";

    xmlNodePtr root = xmlDocGetRootElement(doc);
    ASSERT_NE(root, nullptr);

    xmlNodePtr menubarNode = nullptr;
    for (xmlNodePtr node = root->children; node != nullptr; node = node->next) {
        if (node->type == XML_ELEMENT_NODE && xmlStrcmp(node->name, reinterpret_cast<const xmlChar*>("menu")) == 0 &&
            getXmlAttr(node, "id") == "menubar") {
            menubarNode = node;
            break;
        }
    }
    ASSERT_NE(menubarNode, nullptr) << "Missing <menu id=\"menubar\"> in mainmenubar.xml";

    std::vector<std::string> topMenuLabels;
    xmlNodePtr editSubmenu = nullptr;
    for (xmlNodePtr node = menubarNode->children; node != nullptr; node = node->next) {
        if (node->type == XML_ELEMENT_NODE &&
            xmlStrcmp(node->name, reinterpret_cast<const xmlChar*>("submenu")) == 0) {
            const std::string label = stripMnemonic(getSubmenuLabel(node));
            topMenuLabels.push_back(label);
            if (label == "Edit") {
                editSubmenu = node;
            }
        }
    }

    const std::vector<std::string> expectedMenus = {
            "File", "Edit", "View", "Navigation", "Board", "Tools", "Help",
    };
    EXPECT_EQ(topMenuLabels, expectedMenus);

    ASSERT_NE(editSubmenu, nullptr) << "Missing Edit submenu";
    std::vector<std::string> editActions;
    collectMenuActions(editSubmenu, editActions);

    EXPECT_NE(std::find(editActions.begin(), editActions.end(), "win.rotation-snapping"), editActions.end())
            << "Edit menu must retain win.rotation-snapping";
    EXPECT_NE(std::find(editActions.begin(), editActions.end(), "win.grid-snapping"), editActions.end())
            << "Edit menu must retain win.grid-snapping";

    xmlFreeDoc(doc);
}

TEST(ToolbarExclusionTest, settingsButtonConfigExcludesWhiteout) {
    const fs::path gladePath = fs::path(GET_UI_FOLDER) / "settingsButtonConfig.glade";
    ASSERT_TRUE(fs::exists(gladePath)) << "Missing settingsButtonConfig.glade at " << gladePath.string();

    const std::string content = readTextFile(gladePath);
    EXPECT_EQ(toLower(content).find("whiteout"), std::string::npos)
            << "settingsButtonConfig.glade must not contain Whiteout";
}

TEST(ToolbarExclusionTest, emojiIconsPresentAndValidAndLucideFoldersAbsent) {
    const fs::path uiDir(GET_UI_FOLDER);
    EXPECT_FALSE(fs::exists(uiDir / "iconsLucide-dark")) << "ui/iconsLucide-dark must be deleted";
    EXPECT_FALSE(fs::exists(uiDir / "iconsLucide-light")) << "ui/iconsLucide-light must be deleted";

    const fs::path actionsDir = uiDir / "icons" / "hicolor" / "scalable" / "actions";
    ASSERT_TRUE(fs::exists(actionsDir) && fs::is_directory(actionsDir))
            << "Missing icon actions directory: " << actionsDir.string();

    const std::array<std::string, 4> excludedIcons = {
            "srb-compass.svg",
            "srb-setsquare.svg",
            "srb-snapping-grid.svg",
            "srb-snapping-rotation.svg",
    };
    for (const auto& excluded: excludedIcons) {
        EXPECT_FALSE(fs::exists(actionsDir / excluded))
                << "Excluded icon must not be present: " << (actionsDir / excluded).string();
    }

    const std::vector<std::string> requiredIcons = {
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
    };

    for (const auto& iconId: requiredIcons) {
        const fs::path svgPath = actionsDir / (iconId + ".svg");
        EXPECT_TRUE(fs::exists(svgPath)) << "Missing required SVG icon: " << svgPath.string();
        if (fs::exists(svgPath)) {
            EXPECT_GT(fs::file_size(svgPath), 0U) << "SVG icon is empty: " << svgPath.string();
            const std::string svgContent = readTextFile(svgPath);
            EXPECT_NE(svgContent.find("<svg"), std::string::npos)
                    << "Invalid SVG (missing <svg element): " << svgPath.string();
        }
    }
}

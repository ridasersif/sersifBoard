#include "ToolMenuHandler.h"

#include <algorithm>    // for max
#include <map>          // for map
#include <set>          // for set
#include <sstream>      // for istringstream
#include <string_view>  // for string_view

#include "control/Control.h"                         // for Control
#include "control/PageBackgroundChangeController.h"  // for PageBackgroundChangeController
#include "control/ScrollHandler.h"                   // for ScrollHandler
#include "control/actions/ActionDatabase.h"          // for ActionDatabase
#include "control/settings/Settings.h"               // for Settings
#include "extensions/SersifExtensionService.h"       // for SersifExtensionService
#include "gui/GladeGui.h"                            // for GladeGui
#include "gui/GladeSearchpath.h"
#include "gui/ToolitemDragDrop.h"  // for ToolitemDragDrop
#include "gui/menus/popoverMenus/PageTypeSelectionPopover.h"
#include "gui/toolbarMenubar/model/ColorPalette.h"  // for Palette
#include "gui/toolbarMenubar/model/ToolbarData.h"   // for ToolbarData
#include "gui/toolbarMenubar/model/ToolbarEntry.h"  // for ToolbarEntry
#include "gui/toolbarMenubar/model/ToolbarItem.h"   // for ToolbarItem
#include "gui/toolbarMenubar/model/ToolbarModel.h"  // for ToolbarModel
#include "plugin/Plugin.h"                          // for ToolbarButtonEntr<
#include "util/GVariantTemplate.h"                  // for gVariantType
#include "util/GtkUtil.h"
#include "util/NamedColor.h"  // for NamedColor
#include "util/PathUtil.h"
#include "util/StringUtils.h"  // for StringUtils
#include "util/SrbMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"  // for _

#include "AbstractToolItem.h"            // for AbstractToolItem
#include "ColorSelectorToolItem.h"       // for ColorSelectorToolItem
#include "ColorToolItem.h"               // for ColorToolItem
#include "DrawingTypeComboToolButton.h"  // for DrawingTypeComboToolButton
#include "ExtensionToolButton.h"         // for ExtensionToolButton
#include "FontButton.h"                  // for FontButton
#include "PenStylePopoverFactory.h"
#include "PluginPlaceholderLabel.h"      // for PluginPlaceholderLabel
#include "PluginToolButton.h"            // for PluginToolButton
#include "SeparatorItem.h"
#include "SpacerItem.h"
#include "StylePopoverFactory.h"     // for ToolButtonWithStylePopover
#include "ToolButton.h"              // for ToolButton
#include "ToolbarToolsCatalog.h"     // for ToolbarToolsCatalog
#include "ToolPageLayer.h"           // for ToolPageLayer
#include "ToolPageSpinner.h"         // for ToolPageSpinner
#include "ToolPdfCombocontrol.h"     // for ToolPdfCombocontrol
#include "ToolSelectCombocontrol.h"  // for ToolSelectComboc...
#include "ToolZoomSlider.h"          // for ToolZoomSlider
#include "TooltipToolButton.h"       // for TooltipToolButton
#include "config-dev.h"              // for TOOLBAR_CONFIG
#include "config-features.h"         // for ENABLE_PLUGINS
#include "filesystem.h"              // for exists


using std::string;

ToolMenuHandler::ToolMenuHandler(Control* control, GladeGui* gui):
        parent(GTK_WINDOW(gui->getWindow())),
        control(control),
        zoom(control->getZoomControl()),
        gui(gui),
        toolHandler(control->getToolHandler()),
        tbModel(std::make_unique<ToolbarModel>()),
        pageBackgroundChangeController(control->getPageBackgroundChangeController()),
        iconNameHelper(control->getSettings()),
        pageTypeSelectionPopup(std::make_unique<PageTypeSelectionPopover>(control, control->getSettings(),
                                                                          GTK_APPLICATION_WINDOW(parent))) {}

void ToolMenuHandler::populate(const GladeSearchpath* gladeSearchPath) {
    initToolItems();

    auto file = gladeSearchPath->findFile("", "toolbar.ini");
    if (!tbModel->parse(file, true, this->control->getPalette())) {
        std::string msg = FS(_F("Could not parse general toolbar.ini file: {1}\n"
                                "No Toolbars will be available") %
                             file.u8string());
        SrbMsgBox::showErrorToUser(control->getGtkWindow(), msg);
    }

    file = Util::getConfigFile(TOOLBAR_CONFIG);
    if (fs::exists(file)) {
        if (!tbModel->parse(file, false, this->control->getPalette())) {
            string msg = FS(_F("Could not parse custom toolbar.ini file: {1}\n"
                               "Toolbars will not be available") %
                            file.u8string());
            SrbMsgBox::showErrorToUser(control->getGtkWindow(), msg);
        }
    }
}

ToolMenuHandler::~ToolMenuHandler() = default;

void ToolMenuHandler::freeDynamicToolbarItems() {
    this->toolbarColorItems.clear();
    this->dynamicExtensionItems.clear();
}

void ToolMenuHandler::unloadToolbar(GtkWidget* toolbar) {
    for (int i = gtk_toolbar_get_n_items(GTK_TOOLBAR(toolbar)) - 1; i >= 0; i--) {
        GtkToolItem* tbItem = gtk_toolbar_get_nth_item(GTK_TOOLBAR(toolbar), i);
        gtk_container_remove(GTK_CONTAINER(toolbar), GTK_WIDGET(tbItem));
    }

    gtk_widget_hide(toolbar);
}

auto ToolMenuHandler::toolbarDataContainsTool(const ToolbarData* d, std::string_view toolId) -> bool {
    if (d == nullptr || toolId.empty()) {
        return false;
    }
    for (const ToolbarEntry& e: d->contents) {
        for (const ToolbarItem& item: e.getItems()) {
            if (item.getName() == toolId) {
                return true;
            }
        }
    }
    return false;
}

void ToolMenuHandler::load(const ToolbarData* d, GtkWidget* toolbar, const char* toolbarName, bool horizontal) {
    if (!toolbar || !toolbarName) {
        return;
    }

    int count = 0;
    const auto palette = this->control->getPalette();
    const auto* settings = this->control ? this->control->getSettings() : nullptr;

    std::optional<Recolor> recolor;
    if (settings) {
        const auto& recolorParams = settings->getRecolorParameters();
        if (recolorParams.recolorizeMainView) {
            recolor = recolorParams.recolor;
        }
    }

    static const std::map<std::string, bool> emptyOverrides;
    const auto& overrides = settings ? settings->getToolbarToolVisibilityOverrides() : emptyOverrides;
    const bool audioAvailable = (this->control->getAudioController() != nullptr);

    auto getOverride = [&overrides](std::string_view id) -> std::optional<bool> {
        if (id == "SEPARATOR" || id == "SPACER") {
            return std::nullopt;
        }
        if (auto it = overrides.find(std::string(id)); it != overrides.end()) {
            return it->second;
        }
        return std::nullopt;
    };

    auto findToolItem = [this](std::string_view id) -> AbstractToolItem* {
        for (auto& item: this->toolItems) {
            if (item->getId() == id) {
                return item.get();
            }
        }
        return nullptr;
    };

    bool hasVisibleNonSepItem = false;
    bool pendingSeparator = false;
    bool endedWithSpacer = false;
    std::set<std::string> insertedToolIds;

    auto flushPendingSeparator = [&]() {
        if (pendingSeparator && hasVisibleNonSepItem && !endedWithSpacer) {
            if (auto* sepItem = findToolItem("SEPARATOR")) {
                auto it = sepItem->createToolItem(horizontal);
                gtk_toolbar_insert(GTK_TOOLBAR(toolbar), GTK_TOOL_ITEM(it.get()), -1);
                ToolitemDragDrop::attachMetadata(it.get(), -1, sepItem);
            }
        }
        pendingSeparator = false;
    };

    auto insertRegisteredTool = [&](AbstractToolItem* item, int itemId) {
        flushPendingSeparator();
        count++;
        auto it = item->createToolItem(horizontal);
        gtk_toolbar_insert(GTK_TOOLBAR(toolbar), GTK_TOOL_ITEM(it.get()), -1);
        ToolitemDragDrop::attachMetadata(it.get(), itemId, item);
        hasVisibleNonSepItem = true;
        endedWithSpacer = false;
    };

    if (d != nullptr) {
        for (const ToolbarEntry& e: d->contents) {
            if (e.getName() == toolbarName) {
                for (const ToolbarItem& dataItem: e.getItems()) {
                    std::string name = dataItem.getName();

                    if (name.empty() || StringUtils::startsWith(name, "Plugin::")) {
                        continue;
                    }

                    if (name == "SEPARATOR") {
                        if (hasVisibleNonSepItem && !endedWithSpacer) {
                            pendingSeparator = true;
                        }
                        continue;
                    }

                    if (name == "SPACER") {
                        pendingSeparator = false;
                        if (auto* spacerItem = findToolItem("SPACER")) {
                            auto it = spacerItem->createToolItem(horizontal);
                            gtk_toolbar_insert(GTK_TOOLBAR(toolbar), GTK_TOOL_ITEM(it.get()), -1);
                            ToolitemDragDrop::attachMetadata(it.get(), dataItem.getId(), spacerItem);
                            endedWithSpacer = true;
                        }
                        continue;
                    }

                    const auto ov = getOverride(name);
                    if (ov.has_value() && !(*ov)) {
                        continue;
                    }
                    if (ToolbarToolsCatalog::isDefaultExcludedTool(name) && !(ov.has_value() && *ov)) {
                        continue;
                    }

                    if (!audioAvailable &&
                        (name == "AUDIO_RECORDING" || name == "AUDIO_SEEK_BACKWARDS" ||
                         name == "AUDIO_PAUSE_PLAYBACK" || name == "AUDIO_STOP_PLAYBACK" ||
                         name == "AUDIO_SEEK_FORWARDS" || name == "PLAY_OBJECT")) {
                        continue;
                    }

                    if (StringUtils::startsWith(name, "COLOR(") && StringUtils::endsWith(name, ")")) {
                        std::string arg = name.substr(6, name.length() - 7);

                        size_t paletteIndex{};
                        std::istringstream colorStream(arg);
                        colorStream >> paletteIndex;
                        if (!colorStream.eof() || colorStream.fail()) {
                            g_warning("Toolbar:COLOR(N) has wrong format: %s", arg.c_str());
                            continue;
                        }

                        flushPendingSeparator();
                        count++;
                        const NamedColor& namedColor = palette.getColorAt(paletteIndex);
                        auto& item = this->toolbarColorItems.emplace_back(
                                std::make_unique<ColorToolItem>(namedColor, recolor));

                        auto it = item->createToolItem(horizontal);
                        gtk_toolbar_insert(GTK_TOOLBAR(toolbar), GTK_TOOL_ITEM(it.get()), -1);

                        ToolitemDragDrop::attachMetadataColor(it.get(), dataItem.getId(), paletteIndex, item.get());
                        hasVisibleNonSepItem = true;
                        endedWithSpacer = false;

                        continue;
                    }

                    if (auto* item = findToolItem(name)) {
                        insertRegisteredTool(item, dataItem.getId());
                        insertedToolIds.insert(name);
                    } else {
                        g_warning("Toolbar item \"%s\" not found!", name.c_str());
                    }
                }

                break;
            }
        }
    }

    // Force-Enabled Append Pass: runs outside preset entry match so presets omitting toolbarTop2 / toolbarBottom1
    // still receive explicitly force-enabled catalog tools.
    bool insertedAnyForced = false;
    for (const auto& toolMeta: ToolbarToolsCatalog::getAllTools()) {
        if (std::string_view(toolMeta.defaultToolbar) != toolbarName) {
            continue;
        }
        const auto ov = getOverride(toolMeta.id);
        if (!ov.has_value() || !(*ov)) {
            continue;
        }
        if (toolMeta.requiresAudio && !audioAvailable) {
            continue;
        }
        if (insertedToolIds.count(toolMeta.id) > 0) {
            continue;
        }
        if (d != nullptr && !ToolbarToolsCatalog::isDefaultExcludedTool(toolMeta.id) &&
            toolbarDataContainsTool(d, toolMeta.id)) {
            continue;
        }

        if (auto* item = findToolItem(toolMeta.id)) {
            if (!insertedAnyForced && hasVisibleNonSepItem && !endedWithSpacer) {
                pendingSeparator = true;
            }
            insertRegisteredTool(item, -1);
            insertedToolIds.insert(toolMeta.id);
            insertedAnyForced = true;
        }
    }

    // Extension Toolbar Tools Pass: append enabled extensions' contributed toolbarTools matching toolbarName
    if (this->control) {
        if (auto* extSvc = this->control->getExtensionService()) {
            std::string locale = "en";
            if (settings && !settings->getPreferredLocale().empty()) {
                locale = settings->getPreferredLocale();
            }
            bool insertedAnyExt = false;
            for (const auto& extTool: extSvc->getToolbarToolContributions()) {
                if (extTool.spec.defaultToolbar != toolbarName) {
                    continue;
                }
                const auto ov = getOverride(extTool.canonicalToolId);
                if (ov.has_value()) {
                    if (!(*ov)) {
                        continue;
                    }
                } else if (extTool.spec.defaultExcluded) {
                    continue;
                }
                if (insertedToolIds.count(extTool.canonicalToolId) > 0) {
                    continue;
                }
                if (!insertedAnyExt && hasVisibleNonSepItem && !endedWithSpacer) {
                    pendingSeparator = true;
                }
                auto& item = this->dynamicExtensionItems.emplace_back(
                        std::make_unique<ExtensionToolButton>(extTool, extSvc, locale));
                insertRegisteredTool(item.get(), -1);
                insertedToolIds.insert(extTool.canonicalToolId);
                insertedAnyExt = true;
            }
        }
    }

    if (count == 0) {
        gtk_widget_hide(toolbar);
    } else {
        // Group contiguous color swatches + rainbow selector into a unified rounded pill capsule
        const int nItems = gtk_toolbar_get_n_items(GTK_TOOLBAR(toolbar));
        int runStart = -1;
        for (int idx = 0; idx <= nItems; ++idx) {
            GtkWidget* itemW = idx < nItems ? GTK_WIDGET(gtk_toolbar_get_nth_item(GTK_TOOLBAR(toolbar), idx)) : nullptr;
            const bool isColorItem =
                    itemW && gtk_style_context_has_class(gtk_widget_get_style_context(itemW), "sersif-color-toolitem");
            if (isColorItem && runStart < 0) {
                runStart = idx;
            } else if (!isColorItem && runStart >= 0) {
                const int runEnd = idx - 1;
                for (int k = runStart; k <= runEnd; ++k) {
                    GtkWidget* cw = GTK_WIDGET(gtk_toolbar_get_nth_item(GTK_TOOLBAR(toolbar), k));
                    if (k == runStart) {
                        gtk_widget_add_css_class(cw, "sersif-color-pill-first");
                    }
                    if (k == runEnd) {
                        gtk_widget_add_css_class(cw, "sersif-color-pill-last");
                    }
                    if (k != runStart && k != runEnd) {
                        gtk_widget_add_css_class(cw, "sersif-color-pill-mid");
                    }
                }
                runStart = -1;
            }
        }

        // Group contiguous Writing, Line Styles, Shapes/Fill, and Thickness runs in tbTop2 into rounded pill wells
        if (toolbarName != nullptr && std::string_view(toolbarName) == "toolbarTop2") {
            enum class WellGroup { NONE, WRITING, LINE_STYLES, SHAPES_FILL, THICKNESS };
            auto classifyWellGroup = [](GtkWidget* itemW) -> WellGroup {
                if (!itemW) {
                    return WellGroup::NONE;
                }
                auto* meta = ToolitemDragDrop::metadataGetMetadata(itemW);
                if (!meta || meta->type != TOOL_ITEM_ITEM || !meta->item) {
                    return WellGroup::NONE;
                }
                const std::string& id = meta->item->getId();
                if (id == "PEN" || id == "PLAIN" || id == "DASHED" || id == "DASH-/ DOTTED" || id == "DOTTED") {
                    return WellGroup::LINE_STYLES;
                }
                if (id == "HIGHLIGHTER" || id == "LASER_POINTER" || id == "ERASER") {
                    return WellGroup::WRITING;
                }
                if (id == "DRAW" || id == "TOOL_FILL") {
                    return WellGroup::SHAPES_FILL;
                }
                if (id == "FINE" || id == "MEDIUM" || id == "THICK") {
                    return WellGroup::THICKNESS;
                }
                return WellGroup::NONE;
            };

            int wellStart = -1;
            WellGroup activeGroup = WellGroup::NONE;
            for (int idx = 0; idx <= nItems; ++idx) {
                GtkWidget* itemW =
                        idx < nItems ? GTK_WIDGET(gtk_toolbar_get_nth_item(GTK_TOOLBAR(toolbar), idx)) : nullptr;
                const WellGroup grp = classifyWellGroup(itemW);
                if (wellStart >= 0 && grp != activeGroup) {
                    const int wellEnd = idx - 1;
                    for (int k = wellStart; k <= wellEnd; ++k) {
                        GtkWidget* tw = GTK_WIDGET(gtk_toolbar_get_nth_item(GTK_TOOLBAR(toolbar), k));
                        gtk_widget_add_css_class(tw, "sersif-tool-well-item");
                        if (k == wellStart) {
                            gtk_widget_add_css_class(tw, "sersif-tool-well-first");
                        }
                        if (k == wellEnd) {
                            gtk_widget_add_css_class(tw, "sersif-tool-well-last");
                        }
                        if (k != wellStart && k != wellEnd) {
                            gtk_widget_add_css_class(tw, "sersif-tool-well-mid");
                        }
                    }
                    wellStart = -1;
                    activeGroup = WellGroup::NONE;
                }
                if (grp != WellGroup::NONE && wellStart < 0) {
                    wellStart = idx;
                    activeGroup = grp;
                }
            }
        }
        gtk_widget_show(toolbar);
    }
}

void ToolMenuHandler::removeColorToolItem(AbstractToolItem* it) {
    g_return_if_fail(it != nullptr);
    this->toolbarColorItems.erase(std::find_if(this->toolbarColorItems.begin(), this->toolbarColorItems.end(),
                                               [it](const auto& p) { return p.get() == it; }));
}

void ToolMenuHandler::addColorToolItem(std::unique_ptr<ColorToolItem> it) {
    g_return_if_fail(it != nullptr);
    this->toolbarColorItems.emplace_back(std::move(it));
}

template <class tool_item, class... Args>
tool_item& ToolMenuHandler::emplaceItem(Args&&... args) {
    return static_cast<tool_item&>(*toolItems.emplace_back(std::make_unique<tool_item>(std::forward<Args>(args)...)));
}

#ifdef ENABLE_PLUGINS
void ToolMenuHandler::addPluginItem(ToolbarButtonEntry* t) { emplaceItem<PluginToolButton>(t); }
void ToolMenuHandler::addPluginPlaceholderItem(ToolbarPlaceholderEntry* entry) {
    emplaceItem<PluginPlaceholderLabel>(entry);
}
#endif /* ENABLE_PLUGINS */


void ToolMenuHandler::initToolItems() {
    using Cat = AbstractToolItem::Category;
    /**
     * @brief Simple button, with a GTK stock icon name
     *      The corresponding action in ActionDatabase[action] should have no state (it can have a parameter)
     **/
    auto emplaceStockItem = [this](const char* name, Cat c, Action action, const char* icon, std::string description) {
        emplaceItem<ToolButton>(name, c, action, icon, description, false);
    };
    /**
     * @brief Simple button, with a custom loaded icon
     *      The corresponding action in ActionDatabase[action] should have no state (it can have a parameter)
     **/
    auto emplaceCustomItem = [this](const char* name, Cat c, Action action, const char* icon, std::string description) {
        emplaceItem<ToolButton>(name, c, action, iconName(icon), description, false);
    };

    /**
     * @brief Toggle button, with a GTK stock icon name
     *      The corresponding action in ActionDatabase[action] should have a boolean state and no parameter
     **/
    auto emplaceStockItemTgl = [this](const char* name, Cat c, Action action, const char* icon,
                                      std::string description) {
        emplaceItem<ToolButton>(name, c, action, icon, description, true);
    };

    /**
     * @brief Toggle button, with a custom loaded icon
     *      The corresponding action in ActionDatabase[action] should have a boolean state and no parameter
     **/
    auto emplaceCustomItemTgl = [this](const char* name, Cat c, Action action, const char* icon,
                                       std::string description) {
        emplaceItem<ToolButton>(name, c, action, iconName(icon), description, true);
    };

    /**
     * @brief Toggle button linked to others sharing the same action (with a custom loaded icon)
     *      The corresponding action in ActionDatabase[action] should have a state and a parameter. The button is "on"
     *when the action state matches `target`.
     **/
    auto emplaceStockItemWithTarget = [this](const char* name, Cat c, Action action, auto target, const char* icon,
                                             std::string description) {
        emplaceItem<ToolButton>(name, c, action, makeGVariant(target), icon, description);
    };

    /**
     * @brief Toggle button linked to others sharing the same action (with a custom loaded icon)
     *      The corresponding action in ActionDatabase[action] should have a state and a parameter. The button is "on"
     *when the action state matches `target`.
     **/
    auto emplaceCustomItemWithTarget = [this](const char* name, Cat c, Action action, auto target, const char* icon,
                                              std::string description) {
        emplaceItem<ToolButton>(name, c, action, makeGVariant(target), iconName(icon), description);
    };

    /**
     * @brief Simple button (with a custom loaded icon), with a popover menu to change parameters of the tool
     *      The corresponding action in ActionDatabase[action] should have no state (it can have a parameter)
     **/
    auto emplaceCustomItemWithPopover = [this](const char* name, Cat c, Action action, const char* icon,
                                               std::string description, const PopoverFactory* popover) {
        auto&& tb = emplaceItem<ToolButton>(name, c, action, iconName(icon), description, false);
        tb.setPopoverFactory(popover);
    };

    auto emplaceCustomItemWithTargetAndMenu = [this](const char* name, Cat c, Action action, auto target,
                                                     const char* icon, std::string description,
                                                     const PopoverFactory* popover) {
        auto&& tb = emplaceItem<ToolButton>(name, c, action, makeGVariant(target), iconName(icon), description);
        tb.setPopoverFactory(popover);
    };


    /*
     * Items ordered by menu, if possible.
     * There are some entries which are not available in the menu, like the Zoom slider
     * All menu items without tool icon are not listed here - they are connected by ActionDatabase
     */

    /*
     * Menu File
     * ------------------------------------------------------------------------
     */

    emplaceCustomItem("NEW", Cat::FILES, Action::NEW_FILE, "document-new", _("New Board"));
    emplaceCustomItem("OPEN", Cat::FILES, Action::OPEN, "document-open", _("Open file"));
    emplaceCustomItem("SAVE", Cat::FILES, Action::SAVE, "document-save", _("Save"));
    emplaceCustomItem("SAVEPDF", Cat::FILES, Action::EXPORT_AS_PDF, "document-export-pdf", _("Export as PDF"));
    emplaceCustomItem("PRINT", Cat::FILES, Action::PRINT, "document-print", _("Print"));

    /*
     * Menu Edit
     * ------------------------------------------------------------------------
     */

    // Undo / Redo Texts are updated
    emplaceItem<TooltipToolButton>(
            "UNDO", Cat::MISC, Action::UNDO, iconName("edit-undo"), _("Undo"),
            [undoredo = control->getUndoRedoHandler()]() { return undoredo->undoDescription(); });
    emplaceItem<TooltipToolButton>(
            "REDO", Cat::MISC, Action::REDO, iconName("edit-redo"), _("Redo"),
            [undoredo = control->getUndoRedoHandler()]() { return undoredo->redoDescription(); });

    emplaceCustomItem("CUT", Cat::MISC, Action::CUT, "edit-cut", _("Cut"));
    emplaceCustomItem("COPY", Cat::MISC, Action::COPY, "edit-copy", _("Copy"));
    emplaceCustomItem("PASTE", Cat::MISC, Action::PASTE, "edit-paste", _("Paste"));

    emplaceStockItem("SEARCH", Cat::MISC, Action::SEARCH, "edit-find", _("Search"));

    emplaceStockItem("DELETE", Cat::MISC, Action::DELETE, "edit-delete", _("Delete"));

    /*
     * Menu View
     * ------------------------------------------------------------------------
     */

    emplaceCustomItemTgl("PAIRED_PAGES", Cat::NAVIGATION, Action::PAIRED_PAGES_MODE, "show-paired-pages",
                         _("Paired pages"));
    emplaceCustomItemTgl("PRESENTATION_MODE", Cat::NAVIGATION, Action::PRESENTATION_MODE, "presentation-mode",
                         _("Presentation mode"));
    emplaceCustomItemTgl("FULLSCREEN", Cat::NAVIGATION, Action::FULLSCREEN, "fullscreen", _("Toggle fullscreen"));
    emplaceCustomItemTgl("SHOW_SIDEBAR", Cat::NAVIGATION, Action::SHOW_SIDEBAR, "sidebar-show", _("Toggle sidebar"));

    emplaceCustomItem("MANAGE_TOOLBAR", Cat::MISC, Action::MANAGE_TOOLBAR, "toolbars-manage", _("Manage Toolbars"));
    emplaceCustomItem("CUSTOMIZE_TOOLBAR", Cat::MISC, Action::CUSTOMIZE_TOOLBAR, "toolbars-customize",
                      _("Customize Toolbars"));

    emplaceStockItem("ZOOM_OUT", Cat::NAVIGATION, Action::ZOOM_OUT, "zoom-out", _("Zoom out"));
    emplaceStockItem("ZOOM_IN", Cat::NAVIGATION, Action::ZOOM_IN, "zoom-in", _("Zoom in"));
    emplaceStockItemTgl("ZOOM_FIT", Cat::NAVIGATION, Action::ZOOM_FIT, "zoom-fit-best", _("Zoom fit to screen"));
    emplaceStockItem("ZOOM_100", Cat::NAVIGATION, Action::ZOOM_100, "zoom-original", _("Zoom to 100%"));

    /*
     * Menu Navigation
     * ------------------------------------------------------------------------
     */

    emplaceStockItem("GOTO_FIRST", Cat::NAVIGATION, Action::GOTO_FIRST, "go-first", _("Go to first page"));
    emplaceStockItem("GOTO_BACK", Cat::NAVIGATION, Action::GOTO_PREVIOUS, "go-previous", _("Back"));
    emplaceCustomItem("NAVIGATE_BACK", Cat::NAVIGATION, Action::NAVIGATE_BACK, "navigate-back", _("Jump back"));
    emplaceCustomItem("GOTO_PAGE", Cat::NAVIGATION, Action::GOTO_PAGE, "go-to", _("Go to page"));
    emplaceCustomItem("NAVIGATE_FORWARD", Cat::NAVIGATION, Action::NAVIGATE_FORWARD, "navigate-forward",
                      _("Jump forward"));
    emplaceStockItem("GOTO_NEXT", Cat::NAVIGATION, Action::GOTO_NEXT, "go-next", _("Next"));
    emplaceStockItem("GOTO_LAST", Cat::NAVIGATION, Action::GOTO_LAST, "go-last", _("Go to last page"));

    emplaceStockItem("GOTO_PREVIOUS_LAYER", Cat::NAVIGATION, Action::LAYER_GOTO_PREVIOUS, "go-previous",
                     _("Go to previous layer"));
    emplaceStockItem("GOTO_NEXT_LAYER", Cat::NAVIGATION, Action::LAYER_GOTO_NEXT, "go-next", _("Go to next layer"));
    emplaceStockItem("GOTO_TOP_LAYER", Cat::NAVIGATION, Action::LAYER_GOTO_TOP, "go-top", _("Go to top layer"));

    emplaceCustomItem("GOTO_NEXT_ANNOTATED_PAGE", Cat::NAVIGATION, Action::GOTO_NEXT_ANNOTATED_PAGE,
                      "page-annotated-next", _("Next annotated page"));

    /* Menu Board
     * ------------------------------------------------------------------------
     */

    emplaceCustomItemWithPopover("INSERT_NEW_PAGE", Cat::TOOLS, Action::NEW_PAGE_AFTER, "page-add", _("Insert page"),
                                 this->pageTypeSelectionPopup.get());
    emplaceCustomItem("DELETE_CURRENT_PAGE", Cat::TOOLS, Action::DELETE_PAGE, "page-delete", _("Delete current page"));

    /*
     * Menu Tool
     * ------------------------------------------------------------------------
     */
    // Pen is a direct tool button; Stylus Writing Comfort & Stroke Smoothing live in Settings -> Stylus & Input,
    // while Line Styles (Solid, Dashed, Dash-Dot, Dotted) sit directly beside the Pen on the toolbar.
    emplaceCustomItemWithTarget("PEN", Cat::TOOLS, Action::SELECT_TOOL, TOOL_PEN, "tool-pencil", _("Pen"));

    this->eraserTypePopover = std::make_unique<StylePopoverFactory>(
            Action::TOOL_ERASER_TYPE,
            std::vector<StylePopoverFactory::Entry>{{_("Standard"), ERASER_TYPE_DEFAULT},
                                                    {_("Delete Stroke"), ERASER_TYPE_DELETE_STROKE}});
    emplaceCustomItemWithTargetAndMenu("ERASER", Cat::TOOLS, Action::SELECT_TOOL, TOOL_ERASER, "tool-eraser",
                                       _("Eraser"), this->eraserTypePopover.get());

    // Add individual line styles as clean direct toolbar items
    emplaceCustomItemWithTarget("PLAIN", Cat::TOOLS, Action::TOOL_PEN_LINE_STYLE, "plain", "line-style-plain",
                                _("Solid Line"));
    emplaceCustomItemWithTarget("DASHED", Cat::TOOLS, Action::TOOL_PEN_LINE_STYLE, "dash", "line-style-dash",
                                _("Dashed Line"));
    emplaceCustomItemWithTarget("DASH-/ DOTTED", Cat::TOOLS, Action::TOOL_PEN_LINE_STYLE, "dashdot",
                                "line-style-dash-dot", _("Dash-Dot Line"));
    emplaceCustomItemWithTarget("DOTTED", Cat::TOOLS, Action::TOOL_PEN_LINE_STYLE, "dot", "line-style-dot",
                                _("Dotted Line"));


    emplaceCustomItemWithTarget("HIGHLIGHTER", Cat::TOOLS, Action::SELECT_TOOL, TOOL_HIGHLIGHTER, "tool-highlighter",
                                _("Highlighter"));

    emplaceCustomItemWithTarget("TEXT", Cat::TOOLS, Action::SELECT_TOOL, TOOL_TEXT, "tool-text", _("Text"));
    emplaceCustomItemWithTarget("LINK", Cat::TOOLS, Action::SELECT_TOOL, TOOL_LINK, "tool-link", _("Add/Edit Link"));
    emplaceCustomItemWithTarget("MATH_TEX", Cat::TOOLS, Action::SELECT_TOOL, TOOL_LATEX, "tool-math-tex",
                                _("Add/Edit TeX"));
    emplaceCustomItemWithTarget("IMAGE", Cat::TOOLS, Action::SELECT_TOOL, TOOL_IMAGE, "tool-image", _("Image"));
    emplaceCustomItem("DEFAULT_TOOL", Cat::TOOLS, Action::SELECT_DEFAULT_TOOL, "default", _("Default Tool"));
    emplaceCustomItemWithTarget("SELECT_PDF_TEXT_LINEAR", Cat::SELECTION, Action::SELECT_TOOL,
                                TOOL_SELECT_PDF_TEXT_LINEAR, "select-pdf-text-ht", _("Select Linear PDF Text"));
    emplaceCustomItemWithTarget("SELECT_PDF_TEXT_RECT", Cat::SELECTION, Action::SELECT_TOOL, TOOL_SELECT_PDF_TEXT_RECT,
                                "select-pdf-text-area", _("Select PDF Text in Rectangle"));

    emplaceCustomItemTgl("TOGGLE_TOUCH_DRAWING", Cat::MISC, Action::TOGGLE_TOUCH_DRAWING, "touch-drawing",
                         _("Toggle Touch Drawing"));


    emplaceCustomItemTgl("SHAPE_RECOGNIZER", Cat::TOOLS, Action::TOOL_DRAW_SHAPE_RECOGNIZER, "shape-recognizer",
                         _("Shape Recognizer"));
    emplaceCustomItemTgl("DRAW_RECTANGLE", Cat::TOOLS, Action::TOOL_DRAW_RECTANGLE, "draw-rect", _("Draw Rectangle"));
    emplaceCustomItemTgl("DRAW_ELLIPSE", Cat::TOOLS, Action::TOOL_DRAW_ELLIPSE, "draw-ellipse", _("Draw Ellipse"));
    emplaceCustomItemTgl("DRAW_ARROW", Cat::TOOLS, Action::TOOL_DRAW_ARROW, "draw-arrow", _("Draw Arrow"));
    emplaceCustomItemTgl("DRAW_DOUBLE_ARROW", Cat::TOOLS, Action::TOOL_DRAW_DOUBLE_ARROW, "draw-double-arrow",
                         _("Draw Double Arrow"));
    emplaceCustomItemTgl("DRAW_COORDINATE_SYSTEM", Cat::TOOLS, Action::TOOL_DRAW_COORDINATE_SYSTEM,
                         "draw-coordinate-system", _("Draw Coordinate System"));
    emplaceCustomItemTgl("RULER", Cat::TOOLS, Action::TOOL_DRAW_LINE, "draw-line", _("Draw Line"));
    emplaceCustomItemTgl("DRAW_SPLINE", Cat::TOOLS, Action::TOOL_DRAW_SPLINE, "draw-spline", _("Draw Spline"));
    emplaceStockItemTgl("SETSQUARE", Cat::TOOLS, Action::SETSQUARE, "sersif-tool-setsquare", _("Setsquare"));
    emplaceStockItemTgl("COMPASS", Cat::TOOLS, Action::COMPASS, "sersif-tool-compass", _("Compass"));
    emplaceStockItemTgl("ROTATION_SNAPPING", Cat::TOOLS, Action::ROTATION_SNAPPING, "sersif-snap-rotation",
                        _("Rotation Snapping"));
    emplaceStockItemTgl("GRID_SNAPPING", Cat::TOOLS, Action::GRID_SNAPPING, "sersif-snap-grid", _("Grid Snapping"));
    emplaceStockItemTgl("SPOTLIGHT_MODE", Cat::NAVIGATION, Action::SPOTLIGHT_MODE, "sersif-tool-spotlight",
                        _("Spotlight Mode"));

    emplaceCustomItemWithTarget("SELECT_REGION", Cat::SELECTION, Action::SELECT_TOOL, TOOL_SELECT_REGION,
                                "select-lasso", _("Select Region"));
    emplaceCustomItemWithTarget("SELECT_RECTANGLE", Cat::SELECTION, Action::SELECT_TOOL, TOOL_SELECT_RECT,
                                "select-rect", _("Select Rectangle"));
    emplaceCustomItemWithTarget("SELECT_MULTILAYER_REGION", Cat::SELECTION, Action::SELECT_TOOL,
                                TOOL_SELECT_MULTILAYER_REGION, "select-multilayer-lasso",
                                _("Select Multi-Layer Region"));
    emplaceCustomItemWithTarget("SELECT_MULTILAYER_RECTANGLE", Cat::SELECTION, Action::SELECT_TOOL,
                                TOOL_SELECT_MULTILAYER_RECT, "select-multilayer-rect",
                                _("Select Multi-Layer Rectangle"));
    emplaceCustomItemWithTarget("SELECT_OBJECT", Cat::SELECTION, Action::SELECT_TOOL, TOOL_SELECT_OBJECT,
                                "object-select", _("Select Object"));
    emplaceCustomItemWithTarget("VERTICAL_SPACE", Cat::SELECTION, Action::SELECT_TOOL, TOOL_VERTICAL_SPACE,
                                "vertical-space", _("Vertical Space"));
    emplaceCustomItemWithTarget("PLAY_OBJECT", Cat::SELECTION, Action::SELECT_TOOL, TOOL_PLAY_OBJECT, "object-play",
                                _("Play Object"));
    emplaceCustomItemWithTarget("HAND", Cat::SELECTION, Action::SELECT_TOOL, TOOL_HAND, "hand", _("Hand"));

    emplaceItem<FontButton>("SELECT_FONT", *control->getActionDatabase());
    emplaceStockItemTgl("FORMAT_JUSTIFY", Cat::TOOLS, Action::TEXT_JUSTIFY, "format-justify-fill", _("Justify text"));
    emplaceStockItemWithTarget("FORMAT_ALIGN_LEFT", Cat::TOOLS, Action::TEXT_ALIGNMENT, TextAlignment::LEFT,
                               "format-justify-left", _("Align text to the left"));
    emplaceStockItemWithTarget("FORMAT_ALIGN_CENTER", Cat::TOOLS, Action::TEXT_ALIGNMENT, TextAlignment::CENTER,
                               "format-justify-center", _("Center text"));
    emplaceStockItemWithTarget("FORMAT_ALIGN_RIGHT", Cat::TOOLS, Action::TEXT_ALIGNMENT, TextAlignment::RIGHT,
                               "format-justify-right", _("Align text to the right"));

    emplaceCustomItemTgl("AUDIO_RECORDING", Cat::AUDIO, Action::AUDIO_RECORD, "audio-record",
                         _("Record Audio / Stop Recording"));
    emplaceCustomItemTgl("AUDIO_PAUSE_PLAYBACK", Cat::AUDIO, Action::AUDIO_PAUSE_PLAYBACK, "audio-playback-pause",
                         _("Pause / Play"));
    emplaceCustomItem("AUDIO_STOP_PLAYBACK", Cat::AUDIO, Action::AUDIO_STOP_PLAYBACK, "audio-playback-stop", _("Stop"));
    emplaceCustomItem("AUDIO_SEEK_FORWARDS", Cat::AUDIO, Action::AUDIO_SEEK_FORWARDS, "audio-seek-forwards",
                      _("Forward"));
    emplaceCustomItem("AUDIO_SEEK_BACKWARDS", Cat::AUDIO, Action::AUDIO_SEEK_BACKWARDS, "audio-seek-backwards",
                      _("Back"));


    ///////////////////////////////////////////////////////////////////////////


    /*
     * Footer tools
     * ------------------------------------------------------------------------
     */
    toolPageSpinner = &emplaceItem<ToolPageSpinner>("PAGE_SPIN", iconNameHelper, control->getScrollHandler());

    emplaceItem<ToolZoomSlider>("ZOOM_SLIDER", zoom, iconNameHelper, *control->getActionDatabase());

    emplaceItem<ToolPageLayer>("LAYER", control->getLayerController(), iconNameHelper);

    /*
     * Non-menu items
     * ------------------------------------------------------------------------
     */

    /*
     * Color item - not in the menu
     * aka. COLOR_SELECT
     */
    emplaceItem<ColorSelectorToolItem>(*control->getActionDatabase());

    bool hideAudio = !this->control->getAudioController();
    emplaceItem<ToolSelectCombocontrol>("SELECT", this->iconNameHelper, *this->control->getActionDatabase(), hideAudio);
    emplaceItem<DrawingTypeComboToolButton>("DRAW", this->iconNameHelper, *this->control->getActionDatabase(),
                                            this->control);
    emplaceItem<ToolPdfCombocontrol>("PDF_TOOL", this->iconNameHelper, *this->control->getActionDatabase());

    auto laserIcon = this->iconNameHelper.iconName("laser-pointer");
    emplaceItem<ComboToolButton>(
            "LASER_POINTER", Cat::TOOLS, laserIcon, _("Laser pointer"),
            ComboToolButton::Entries{{_("Pen"), laserIcon, TOOL_LASER_POINTER_PEN},
                                     {_("Highlighter"), laserIcon, TOOL_LASER_POINTER_HIGHLIGHTER}},
            this->control->getActionDatabase()->getAction(Action::SELECT_TOOL));

    // General tool configuration - working for every tool which support it
    emplaceCustomItemTgl("TOOL_FILL", Cat::TOOLS, Action::TOOL_FILL, "fill", _("Fill"));
    emplaceCustomItem("FILL_OPACITY", Cat::TOOLS, Action::TOOL_FILL_OPACITY, "fill-opacity", _("Fill Opacity"));

    emplaceCustomItemWithTarget("VERY_FINE", Cat::TOOLS, Action::TOOL_SIZE, TOOL_SIZE_VERY_FINE, "thickness-finer",
                                _("Very Fine"));
    emplaceCustomItemWithTarget("FINE", Cat::TOOLS, Action::TOOL_SIZE, TOOL_SIZE_FINE, "thickness-fine", _("Fine"));
    emplaceCustomItemWithTarget("MEDIUM", Cat::TOOLS, Action::TOOL_SIZE, TOOL_SIZE_MEDIUM, "thickness-medium",
                                _("Medium"));
    emplaceCustomItemWithTarget("THICK", Cat::TOOLS, Action::TOOL_SIZE, TOOL_SIZE_THICK, "thickness-thick", _("Thick"));
    emplaceCustomItemWithTarget("VERY_THICK", Cat::TOOLS, Action::TOOL_SIZE, TOOL_SIZE_VERY_THICK, "thickness-thicker",
                                _("Very Thick"));

    emplaceItem<SeparatorItem>("SEPARATOR");
    emplaceItem<SpacerItem>("SPACER");
}

void ToolMenuHandler::setPageInfo(size_t currentPage, size_t pageCount, size_t pdfpage) {
    if (this->toolPageSpinner) {
        this->toolPageSpinner->setPageInfo(currentPage, pageCount, pdfpage);
    }
}

auto ToolMenuHandler::getModel() -> ToolbarModel* { return this->tbModel.get(); }

auto ToolMenuHandler::getControl() -> Control* { return this->control; }

auto ToolMenuHandler::getToolItems() const -> const std::vector<std::unique_ptr<AbstractToolItem>>& {
    return this->toolItems;
}

auto ToolMenuHandler::getColorToolItems() const -> const std::vector<std::unique_ptr<ColorToolItem>>& {
    return this->toolbarColorItems;
}

auto ToolMenuHandler::iconName(const char* icon) -> std::string { return iconNameHelper.iconName(icon); }

void ToolMenuHandler::updateColorToolItems(const Palette& palette) {
    for (const auto& it: this->toolbarColorItems) {
        it->updateColor(palette);
    }
}

void ToolMenuHandler::updateColorToolItemsRecoloring(const std::optional<Recolor>& recolor) {
    for (const auto& it: this->toolbarColorItems) {
        it->updateSecondaryColor(recolor);
    }
}

void ToolMenuHandler::setDefaultNewPageType(const std::optional<PageType>& pt) {
    this->pageTypeSelectionPopup->setSelectedPT(pt);
    this->control->getPageBackgroundChangeController()->setPageTypeForNewPages(pt);
}
void ToolMenuHandler::setDefaultNewPaperSize(const std::optional<PaperSize>& paperSize) {
    this->pageTypeSelectionPopup->setSelectedPaperSize(paperSize);
}

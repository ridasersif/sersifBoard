#include "ToolbarToolsCatalog.h"

#include <string>

#include "control/settings/Settings.h"
#include "gui/toolbarMenubar/ToolMenuHandler.h"
#include "util/i18n.h"

namespace ToolbarToolsCatalog {

auto getAllTools() -> const std::vector<ToolbarToolMeta>& {
    static const std::vector<ToolbarToolMeta> tools = {
            // ================================================================
            // Writing & Ink ("writing" -> toolbarTop2)
            // ================================================================
            {"PEN", "writing", N_("Writing & Ink"), N_("Pen"),
             N_("Draw smooth freehand ink strokes with pressure and stabilizer support"), "srb-tool-pencil",
             "toolbarTop2", false, false},
            {"PLAIN", "writing", N_("Writing & Ink"), N_("Solid Line"),
             N_("Set the pen stroke style to a solid continuous line"), "srb-line-style-plain", "toolbarTop2", false,
             false},
            {"DASHED", "writing", N_("Writing & Ink"), N_("Dashed Line"),
             N_("Set the pen stroke style to evenly spaced dashes"), "srb-line-style-dash", "toolbarTop2", false,
             false},
            {"DASH-/ DOTTED", "writing", N_("Writing & Ink"), N_("Dash-Dot Line"),
             N_("Set the pen stroke style to alternating dashes and dots"), "srb-line-style-dash-dot", "toolbarTop2",
             false, false},
            {"DOTTED", "writing", N_("Writing & Ink"), N_("Dotted Line"),
             N_("Set the pen stroke style to a dotted pattern"), "srb-line-style-dot", "toolbarTop2", false, false},
            {"HIGHLIGHTER", "writing", N_("Writing & Ink"), N_("Highlighter"),
             N_("Highlight text and diagrams with semi-transparent ink"), "srb-tool-highlighter", "toolbarTop2", false,
             false},
            {"LASER_POINTER", "writing", N_("Writing & Ink"), N_("Laser Pointer"),
             N_("Temporary fading pointer trail for live presentations"), "srb-laser-pointer", "toolbarTop2", false,
             false},
            {"ERASER", "writing", N_("Writing & Ink"), N_("Eraser"),
             N_("Erase parts of strokes or delete entire strokes at once"), "srb-tool-eraser", "toolbarTop2", false,
             false},
            {"TOOL_FILL", "writing", N_("Writing & Ink"), N_("Fill"),
             N_("Toggle interior color fill for closed strokes and shapes"), "srb-fill", "toolbarTop2", false, false},
            {"FILL_OPACITY", "writing", N_("Writing & Ink"), N_("Fill Opacity"),
             N_("Adjust the transparency level of filled strokes and highlights"), "srb-fill-opacity", "toolbarTop2",
             false, false},
            {"VERY_FINE", "writing", N_("Writing & Ink"), N_("Very Fine"),
             N_("Switch active tool to extra-thin stroke width"), "srb-thickness-finer", "toolbarTop2", false, false},
            {"FINE", "writing", N_("Writing & Ink"), N_("Fine"), N_("Switch active tool to fine stroke width"),
             "srb-thickness-fine", "toolbarTop2", false, false},
            {"MEDIUM", "writing", N_("Writing & Ink"), N_("Medium"),
             N_("Switch active tool to balanced medium stroke width"), "srb-thickness-medium", "toolbarTop2", false,
             false},
            {"THICK", "writing", N_("Writing & Ink"), N_("Thick"), N_("Switch active tool to bold thick stroke width"),
             "srb-thickness-thick", "toolbarTop2", false, false},
            {"VERY_THICK", "writing", N_("Writing & Ink"), N_("Very Thick"),
             N_("Switch active tool to extra-thick stroke width"), "srb-thickness-thicker", "toolbarTop2", false,
             false},
            {"COLOR_SELECT", "writing", N_("Writing & Ink"), N_("Custom Color Picker"),
             N_("Open the full color chooser dialog for any custom ink color"), nullptr, "toolbarTop2", false, false},
            {"DEFAULT_TOOL", "writing", N_("Writing & Ink"), N_("Default Tool"),
             N_("Quickly restore your configured default writing tool preset"), "srb-default", "toolbarTop2", false,
             false},

            // ================================================================
            // Shapes, Geometry & Snapping ("shapes" -> toolbarTop2)
            // ================================================================
            {"DRAW", "shapes", N_("Shapes, Geometry & Snapping"), N_("Shapes & Drawing Mode"),
             N_("Dropdown selector for rectangles, ellipses, arrows, lines, and splines"), "srb-combo-drawing-type",
             "toolbarTop2", false, false},
            {"SHAPE_RECOGNIZER", "shapes", N_("Shapes, Geometry & Snapping"), N_("Shape Recognizer"),
             N_("Automatically convert rough hand-drawn shapes into crisp geometry"), "srb-shape-recognizer",
             "toolbarTop2", false, false},
            {"RULER", "shapes", N_("Shapes, Geometry & Snapping"), N_("Ruler / Straight Line"),
             N_("Draw perfectly straight ruled lines between two points"), "srb-draw-line", "toolbarTop2", false,
             false},
            {"DRAW_RECTANGLE", "shapes", N_("Shapes, Geometry & Snapping"), N_("Rectangle"),
             N_("Draw clean axis-aligned rectangles and squares"), "srb-draw-rect", "toolbarTop2", false, false},
            {"DRAW_ELLIPSE", "shapes", N_("Shapes, Geometry & Snapping"), N_("Ellipse / Circle"),
             N_("Draw smooth ellipses and circles on the board"), "srb-draw-ellipse", "toolbarTop2", false, false},
            {"DRAW_ARROW", "shapes", N_("Shapes, Geometry & Snapping"), N_("Arrow"),
             N_("Draw single-headed directional arrows for diagrams"), "srb-draw-arrow", "toolbarTop2", false, false},
            {"DRAW_DOUBLE_ARROW", "shapes", N_("Shapes, Geometry & Snapping"), N_("Double Arrow"),
             N_("Draw double-headed arrows showing spans or bidirectional links"), "srb-draw-double-arrow",
             "toolbarTop2", false, false},
            {"DRAW_COORDINATE_SYSTEM", "shapes", N_("Shapes, Geometry & Snapping"), N_("Coordinate System"),
             N_("Insert perpendicular X/Y coordinate axes with one drag"), "srb-draw-coordinate-system", "toolbarTop2",
             false, false},
            {"DRAW_SPLINE", "shapes", N_("Shapes, Geometry & Snapping"), N_("Spline Curve"),
             N_("Construct smooth multi-point Bezier spline curves"), "srb-draw-spline", "toolbarTop2", false, false},
            {"SETSQUARE", "shapes", N_("Shapes, Geometry & Snapping"), N_("Setsquare & Protractor"),
             N_("On-canvas ruler, setsquare, and protractor overlay for precise angles"), "sersif-tool-setsquare",
             "toolbarTop2", true, false},
            {"COMPASS", "shapes", N_("Shapes, Geometry & Snapping"), N_("Geometry Compass"),
             N_("On-canvas compass overlay for drawing exact arcs and circles"), "sersif-tool-compass", "toolbarTop2",
             true, false},
            {"ROTATION_SNAPPING", "shapes", N_("Shapes, Geometry & Snapping"), N_("Rotation Snapping"),
             N_("Snap rotated selections and geometry guides to standard angles"), "sersif-snap-rotation",
             "toolbarTop2", true, false},
            {"GRID_SNAPPING", "shapes", N_("Shapes, Geometry & Snapping"), N_("Grid Snapping"),
             N_("Snap drawn points and moved objects to the background grid"), "sersif-snap-grid", "toolbarTop2", true,
             false},

            // ================================================================
            // Selection, PDF & Space ("selection" -> toolbarTop2)
            // ================================================================
            {"SELECT", "selection", N_("Selection, PDF & Space"), N_("Selection Modes"),
             N_("Dropdown selector for rectangle, lasso, multi-layer, and object selection"), "srb-combo-selection",
             "toolbarTop2", false, false},
            {"SELECT_RECTANGLE", "selection", N_("Selection, PDF & Space"), N_("Select Rectangle"),
             N_("Select strokes and elements inside a rectangular region"), "srb-select-rect", "toolbarTop2", false,
             false},
            {"SELECT_REGION", "selection", N_("Selection, PDF & Space"), N_("Select Region (Lasso)"),
             N_("Draw a freeform lasso boundary to select elements"), "srb-select-lasso", "toolbarTop2", false, false},
            {"SELECT_MULTILAYER_RECTANGLE", "selection", N_("Selection, PDF & Space"),
             N_("Select Multi-Layer Rectangle"), N_("Select elements across all visible layers inside a rectangle"),
             "srb-select-multilayer-rect", "toolbarTop2", false, false},
            {"SELECT_MULTILAYER_REGION", "selection", N_("Selection, PDF & Space"), N_("Select Multi-Layer Lasso"),
             N_("Freeform lasso selection spanning all visible layers"), "srb-select-multilayer-lasso", "toolbarTop2",
             false, false},
            {"SELECT_OBJECT", "selection", N_("Selection, PDF & Space"), N_("Select Object"),
             N_("Click to select individual images, text boxes, or shapes"), "srb-object-select", "toolbarTop2", false,
             false},
            {"VERTICAL_SPACE", "selection", N_("Selection, PDF & Space"), N_("Vertical Space"),
             N_("Insert or remove vertical space by shifting strokes down or up"), "srb-vertical-space", "toolbarTop2",
             false, false},
            {"HAND", "selection", N_("Selection, PDF & Space"), N_("Hand / Pan"),
             N_("Pan and scroll around the canvas without drawing"), "srb-hand", "toolbarTop2", false, false},
            {"PDF_TOOL", "selection", N_("Selection, PDF & Space"), N_("PDF Text Selection"),
             N_("Dropdown to select linear or rectangular text from PDF backgrounds"), "srb-select-pdf-text-ht",
             "toolbarTop2", false, false},
            {"SELECT_PDF_TEXT_LINEAR", "selection", N_("Selection, PDF & Space"), N_("Select Linear PDF Text"),
             N_("Highlight and copy text linearly from an underlying PDF page"), "srb-select-pdf-text-ht",
             "toolbarTop2", false, false},
            {"SELECT_PDF_TEXT_RECT", "selection", N_("Selection, PDF & Space"), N_("Select PDF Text in Rectangle"),
             N_("Select PDF text enclosed within a rectangular area"), "srb-select-pdf-text-area", "toolbarTop2", false,
             false},

            // ================================================================
            // Content, Text & LaTeX ("content" -> toolbarTop2)
            // ================================================================
            {"TEXT", "content", N_("Content, Text & LaTeX"), N_("Text Box"),
             N_("Insert and edit formatted text annotations on the board"), "srb-tool-text", "toolbarTop2", false,
             false},
            {"MATH_TEX", "content", N_("Content, Text & LaTeX"), N_("LaTeX Formula"),
             N_("Render mathematical equations and formulas using LaTeX"), "srb-tool-math-tex", "toolbarTop2", false,
             false},
            {"IMAGE", "content", N_("Content, Text & LaTeX"), N_("Insert Image"),
             N_("Place PNG, JPEG, or SVG images onto the current page"), "srb-tool-image", "toolbarTop2", false, false},
            {"LINK", "content", N_("Content, Text & LaTeX"), N_("Insert Link"),
             N_("Attach clickable internal page or web hyperlinks"), "srb-tool-link", "toolbarTop2", false, false},
            {"SELECT_FONT", "content", N_("Content, Text & LaTeX"), N_("Font Selector"),
             N_("Choose font family and size for text annotations"), "srb-font-button", "toolbarTop2", false, false},
            {"FORMAT_ALIGN_LEFT", "content", N_("Content, Text & LaTeX"), N_("Align Text Left"),
             N_("Left-align paragraphs in the active text box"), "format-justify-left", "toolbarTop2", false, false},
            {"FORMAT_ALIGN_CENTER", "content", N_("Content, Text & LaTeX"), N_("Center Text"),
             N_("Center-align paragraphs in the active text box"), "format-justify-center", "toolbarTop2", false,
             false},
            {"FORMAT_ALIGN_RIGHT", "content", N_("Content, Text & LaTeX"), N_("Align Text Right"),
             N_("Right-align paragraphs in the active text box"), "format-justify-right", "toolbarTop2", false, false},
            {"FORMAT_JUSTIFY", "content", N_("Content, Text & LaTeX"), N_("Justify Text"),
             N_("Justify text evenly across the width of the text box"), "format-justify-fill", "toolbarTop2", false,
             false},

            // ================================================================
            // View, Navigation & Pages ("navigation" -> toolbarBottom1)
            // ================================================================
            {"PAGE_SPIN", "navigation", N_("View, Navigation & Pages"), N_("Page Number Spinner"),
             N_("Display current page count and jump directly to any page number"), "srb-page-spinner",
             "toolbarBottom1", false, false},
            {"LAYER", "navigation", N_("View, Navigation & Pages"), N_("Layer Selector"),
             N_("Switch active drawing layer and toggle layer visibility"), "srb-combo-layer", "toolbarBottom1", false,
             false},
            {"GOTO_FIRST", "navigation", N_("View, Navigation & Pages"), N_("First Page"),
             N_("Jump to the first page of the board"), "go-first", "toolbarBottom1", false, false},
            {"GOTO_BACK", "navigation", N_("View, Navigation & Pages"), N_("Previous Page"),
             N_("Navigate to the previous page"), "go-previous", "toolbarBottom1", false, false},
            {"GOTO_NEXT", "navigation", N_("View, Navigation & Pages"), N_("Next Page"),
             N_("Navigate to the next page"), "go-next", "toolbarBottom1", false, false},
            {"GOTO_LAST", "navigation", N_("View, Navigation & Pages"), N_("Last Page"),
             N_("Jump to the last page of the board"), "go-last", "toolbarBottom1", false, false},
            {"GOTO_PAGE", "navigation", N_("View, Navigation & Pages"), N_("Go to Page"),
             N_("Open a quick dialog to jump to a specific page number"), "srb-go-to", "toolbarBottom1", false, false},
            {"GOTO_NEXT_ANNOTATED_PAGE", "navigation", N_("View, Navigation & Pages"), N_("Next Annotated Page"),
             N_("Jump to the next page that contains ink or annotations"), "srb-page-annotated-next", "toolbarBottom1",
             false, false},
            {"NAVIGATE_BACK", "navigation", N_("View, Navigation & Pages"), N_("Navigate Back"),
             N_("Return to the previous location in navigation history"), "srb-navigate-back", "toolbarBottom1", false,
             false},
            {"NAVIGATE_FORWARD", "navigation", N_("View, Navigation & Pages"), N_("Navigate Forward"),
             N_("Step forward in navigation history"), "srb-navigate-forward", "toolbarBottom1", false, false},
            {"GOTO_PREVIOUS_LAYER", "navigation", N_("View, Navigation & Pages"), N_("Previous Layer"),
             N_("Activate the layer below the current layer"), "go-previous", "toolbarBottom1", false, false},
            {"GOTO_NEXT_LAYER", "navigation", N_("View, Navigation & Pages"), N_("Next Layer"),
             N_("Activate the layer above the current layer"), "go-next", "toolbarBottom1", false, false},
            {"GOTO_TOP_LAYER", "navigation", N_("View, Navigation & Pages"), N_("Top Layer"),
             N_("Jump directly to the topmost layer on the page"), "go-top", "toolbarBottom1", false, false},
            {"INSERT_NEW_PAGE", "navigation", N_("View, Navigation & Pages"), N_("Insert Page"),
             N_("Insert a new blank or templated page after the current page"), "srb-page-add", "toolbarBottom1", false,
             false},
            {"DELETE_CURRENT_PAGE", "navigation", N_("View, Navigation & Pages"), N_("Delete Page"),
             N_("Remove the current page from the document"), "srb-page-delete", "toolbarBottom1", false, false},
            {"PAIRED_PAGES", "navigation", N_("View, Navigation & Pages"), N_("Paired Pages"),
             N_("Display two pages side by side like an open notebook"), "srb-show-paired-pages", "toolbarBottom1",
             false, false},
            {"PRESENTATION_MODE", "navigation", N_("View, Navigation & Pages"), N_("Presentation Mode"),
             N_("Switch to clean distraction-free presentation layout"), "srb-presentation-mode", "toolbarBottom1",
             false, false},
            {"SPOTLIGHT_MODE", "navigation", N_("View, Navigation & Pages"), N_("Spotlight Mode"),
             N_("Dim the board around the cursor to highlight focus areas"), "sersif-tool-spotlight", "toolbarBottom1",
             false, false},
            {"ZOOM_100", "navigation", N_("View, Navigation & Pages"), N_("Zoom 100%"),
             N_("Reset canvas magnification to actual 100% scale"), "zoom-original", "toolbarBottom1", false, false},
            {"ZOOM_FIT", "navigation", N_("View, Navigation & Pages"), N_("Zoom Fit to Screen"),
             N_("Automatically fit the page width within the viewport"), "zoom-fit-best", "toolbarBottom1", false,
             false},
            {"ZOOM_OUT", "navigation", N_("View, Navigation & Pages"), N_("Zoom Out"),
             N_("Decrease canvas zoom level by one step"), "zoom-out", "toolbarBottom1", false, false},
            {"ZOOM_SLIDER", "navigation", N_("View, Navigation & Pages"), N_("Zoom Slider"),
             N_("Continuous interactive slider for smooth zoom control"), "srb-zoom-slider", "toolbarBottom1", false,
             false},
            {"ZOOM_IN", "navigation", N_("View, Navigation & Pages"), N_("Zoom In"),
             N_("Increase canvas zoom level by one step"), "zoom-in", "toolbarBottom1", false, false},
            {"FULLSCREEN", "navigation", N_("View, Navigation & Pages"), N_("Fullscreen"),
             N_("Toggle fullscreen mode with floating presenter dock"), "srb-fullscreen", "toolbarBottom1", false,
             false},
            {"SHOW_SIDEBAR", "navigation", N_("View, Navigation & Pages"), N_("Toggle Sidebar"),
             N_("Show or hide the explorer, pages, and layers sidebar"), "srb-sidebar-show", "toolbarBottom1", false,
             false},

            // ================================================================
            // File, Edit & Audio ("files" -> toolbarTop1, except TOGGLE_TOUCH_DRAWING & PLAY_OBJECT -> toolbarTop2)
            // ================================================================
            {"NEW", "files", N_("File, Edit & Audio"), N_("New Board"), N_("Create a new blank board document"),
             "srb-document-new", "toolbarTop1", false, false},
            {"OPEN", "files", N_("File, Edit & Audio"), N_("Open File"), N_("Open an existing .srb or PDF document"),
             "srb-document-open", "toolbarTop1", false, false},
            {"SAVE", "files", N_("File, Edit & Audio"), N_("Save"), N_("Save changes to the active board document"),
             "srb-document-save", "toolbarTop1", false, false},
            {"SAVEPDF", "files", N_("File, Edit & Audio"), N_("Export as PDF"),
             N_("Export the current board and annotations as a PDF file"), "srb-document-export-pdf", "toolbarTop1",
             false, false},
            {"PRINT", "files", N_("File, Edit & Audio"), N_("Print"), N_("Print the current document pages"),
             "srb-document-print", "toolbarTop1", false, false},
            {"UNDO", "files", N_("File, Edit & Audio"), N_("Undo"),
             N_("Revert the most recent drawing or editing action"), "srb-edit-undo", "toolbarTop1", false, false},
            {"REDO", "files", N_("File, Edit & Audio"), N_("Redo"), N_("Reapply an undone drawing or editing action"),
             "srb-edit-redo", "toolbarTop1", false, false},
            {"CUT", "files", N_("File, Edit & Audio"), N_("Cut"), N_("Cut the active selection to the clipboard"),
             "srb-edit-cut", "toolbarTop1", false, false},
            {"COPY", "files", N_("File, Edit & Audio"), N_("Copy"), N_("Copy the active selection to the clipboard"),
             "srb-edit-copy", "toolbarTop1", false, false},
            {"PASTE", "files", N_("File, Edit & Audio"), N_("Paste"),
             N_("Paste strokes, text, or images from the clipboard"), "srb-edit-paste", "toolbarTop1", false, false},
            {"SEARCH", "files", N_("File, Edit & Audio"), N_("Search"),
             N_("Find text within PDF backgrounds and text annotations"), "edit-find", "toolbarTop1", false, false},
            {"DELETE", "files", N_("File, Edit & Audio"), N_("Delete Selection"),
             N_("Delete the currently selected objects or strokes"), "edit-delete", "toolbarTop1", false, false},
            {"TOGGLE_TOUCH_DRAWING", "files", N_("File, Edit & Audio"), N_("Touch Drawing"),
             N_("Toggle finger touch input between drawing and panning"), "srb-touch-drawing", "toolbarTop2", false,
             false},
            {"MANAGE_TOOLBAR", "files", N_("File, Edit & Audio"), N_("Manage Toolbars"),
             N_("Switch or manage saved toolbar layout presets"), "srb-toolbars-manage", "toolbarTop1", false, false},
            {"CUSTOMIZE_TOOLBAR", "files", N_("File, Edit & Audio"), N_("Customize Toolbars"),
             N_("Open drag-and-drop toolbar customization dialog"), "srb-toolbars-customize", "toolbarTop1", false,
             false},
            {"AUDIO_RECORDING", "files", N_("File, Edit & Audio"), N_("Record Audio"),
             N_("Start or stop synchronized voice recording for notes"), "srb-audio-record", "toolbarTop1", false,
             true},
            {"AUDIO_PAUSE_PLAYBACK", "files", N_("File, Edit & Audio"), N_("Pause / Resume Audio"),
             N_("Pause or resume playback of recorded audio notes"), "srb-audio-playback-pause", "toolbarTop1", false,
             true},
            {"AUDIO_STOP_PLAYBACK", "files", N_("File, Edit & Audio"), N_("Stop Audio Playback"),
             N_("Stop active audio note playback"), "srb-audio-playback-stop", "toolbarTop1", false, true},
            {"AUDIO_SEEK_BACKWARDS", "files", N_("File, Edit & Audio"), N_("Seek Audio Backwards"),
             N_("Jump backwards in the current audio recording"), "srb-audio-seek-backwards", "toolbarTop1", false,
             true},
            {"AUDIO_SEEK_FORWARDS", "files", N_("File, Edit & Audio"), N_("Seek Audio Forwards"),
             N_("Jump forwards in the current audio recording"), "srb-audio-seek-forwards", "toolbarTop1", false, true},
            {"PLAY_OBJECT", "files", N_("File, Edit & Audio"), N_("Play Audio Object"),
             N_("Play the audio clip linked to a selected stroke or note"), "srb-object-play", "toolbarTop2", false,
             true},
    };
    return tools;
}

auto findTool(std::string_view id) -> const ToolbarToolMeta* {
    for (const auto& tool: getAllTools()) {
        if (tool.id == id) {
            return &tool;
        }
    }
    return nullptr;
}

auto isDefaultExcludedTool(std::string_view toolId) -> bool {
    return toolId == "COMPASS" || toolId == "SETSQUARE" || toolId == "ROTATION_SNAPPING" ||
           toolId == "GRID_SNAPPING";
}

auto isToolVisibleOnToolbar(std::string_view toolId, const ToolbarData* activeToolbarData, const Settings* settings)
        -> bool {
    if (toolId.empty()) {
        return false;
    }
    if (settings != nullptr) {
        const auto& overrides = settings->getToolbarToolVisibilityOverrides();
        if (auto it = overrides.find(std::string(toolId)); it != overrides.end()) {
            return it->second;
        }
    }
    if (isDefaultExcludedTool(toolId)) {
        return false;
    }
    if (activeToolbarData == nullptr) {
        return false;
    }
    return ToolMenuHandler::toolbarDataContainsTool(activeToolbarData, toolId);
}

}  // namespace ToolbarToolsCatalog

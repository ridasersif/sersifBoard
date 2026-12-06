#include "PageTypeSelectionPopover.h"

#include <memory>  // for unique_ptr
#include <string>  // for string

#include <glib.h>
#include <gtk/gtkactionable.h>

#include "control/PageBackgroundChangeController.h"
#include "control/pagetype/PageTypeHandler.h"  // for PageTypeInfo
#include "control/settings/Settings.h"
#include "gui/CreatePreviewImage.h"
#include "gui/GladeSearchpath.h"
#include "gui/dialog/FormatDialog.h"
#include "gui/menus/StaticAssertActionNamespace.h"
#include "model/XojPage.h"
#include "util/Assert.h"
#include "util/Color.h"
#include "util/GtkUtil.h"
#include "util/PopupWindowWrapper.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"  // for gtk_box_append
#include "util/i18n.h"         // for _
#include "util/raii/CairoWrappers.h"
#include "util/raii/GVariantSPtr.h"


namespace {
static constexpr auto PAGE_TYPES_PER_ROW = 4;
static constexpr auto G_ACTION_NAMESPACE = "win.";
static constexpr auto PAGETYPE_SELECTION_ACTION_NAME = "select-page-type-of-new-page";
static constexpr auto ORIENTATION_SELECTION_ACTION_NAME = "select-page-orientation-of-new-page";
static constexpr auto PAGESIZE_COMBOBOX_CHANGE_ACTION_NAME = "change-combobox-page-size-selection-new-page";
static constexpr auto PAGESIZE_CHANGED_ACTION_NAME = "changed-page-size-selection-new-page";
static constexpr auto BOARD_COLOR_ACTION_NAME = "select-sersif-board-color";
static constexpr auto HEADER_STYLE_ACTION_NAME = "select-sersif-header-style";
static constexpr auto WM_STYLE_ACTION_NAME = "select-sersif-wm-style";

Color boardColorFromIndex(int idx) {
    if (idx == 1) {
        return Color{0x0f141bU};  // Tableau Noir
    }
    if (idx == 2) {
        return Color{0x0f3224U};  // Tableau Vert
    }
    return Colors::white;         // Tableau Blanc
}

GtkWidget* createBoardSwatchPreview(int idx, const char* tooltip) {
    constexpr int W = 44;
    constexpr int H = 26;
    xoj::util::CairoSurfaceSPtr surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H), xoj::util::adopt);
    xoj::util::CairoSPtr cr(cairo_create(surface.get()), xoj::util::adopt);

    if (idx == 0) {
        cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    } else if (idx == 1) {
        cairo_set_source_rgb(cr.get(), 0.06, 0.08, 0.11);
    } else {
        cairo_set_source_rgb(cr.get(), 0.06, 0.20, 0.14);
    }
    cairo_rectangle(cr.get(), 0, 0, W, H);
    cairo_fill(cr.get());

    // Lignes subtiles sur la miniature
    if (idx == 0) {
        cairo_set_source_rgba(cr.get(), 0.35, 0.6, 0.9, 0.45);
    } else {
        cairo_set_source_rgba(cr.get(), 0.85, 0.95, 0.9, 0.25);
    }
    cairo_set_line_width(cr.get(), 1.0);
    for (int y = 7; y < H; y += 7) {
        cairo_move_to(cr.get(), 2, y);
        cairo_line_to(cr.get(), W - 2, y);
    }
    cairo_stroke(cr.get());

    cairo_set_source_rgb(cr.get(), 0.55, 0.58, 0.62);
    cairo_set_line_width(cr.get(), 1.5);
    cairo_rectangle(cr.get(), 0.75, 0.75, W - 1.5, H - 1.5);
    cairo_stroke(cr.get());

    xoj::util::GObjectSPtr<GdkPixbuf> pb(gdk_pixbuf_get_from_surface(surface.get(), 0, 0, W, H), xoj::util::adopt);
    GtkWidget* img = gtk_image_new_from_pixbuf(pb.get());
    gtk_widget_set_tooltip_text(img, tooltip);
    return img;
}

GtkWidget* createThumbnailToggle(const fs::path& pngPath, int thumbW, int thumbH, const char* fallbackTxt,
                                   const char* tooltip, int id, const char* prefixedAction) {
    GtkWidget* btn = gtk_toggle_button_new();
    gtk_widget_set_tooltip_text(btn, tooltip);

    GtkWidget* child = nullptr;
    if (!pngPath.empty() && fs::exists(pngPath)) {
        GError* err = nullptr;
        xoj::util::GObjectSPtr<GdkPixbuf> pb(
                gdk_pixbuf_new_from_file_at_scale(pngPath.string().c_str(), thumbW, thumbH, TRUE, &err),
                xoj::util::adopt);
        if (err) {
            g_error_free(err);
        }
        if (pb) {
            // Pour les watermarks très clairs, placer sur un mini fond blanc net
            xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, thumbW, thumbH),
                                             xoj::util::adopt);
            xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);
            cairo_set_source_rgb(cr.get(), 0.98, 0.99, 1.0);
            cairo_rectangle(cr.get(), 0, 0, thumbW, thumbH);
            cairo_fill(cr.get());
            int pw = gdk_pixbuf_get_width(pb.get());
            int ph = gdk_pixbuf_get_height(pb.get());
            gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), (thumbW - pw) * 0.5, (thumbH - ph) * 0.5);
            cairo_paint_with_alpha(cr.get(), 1.0);
            cairo_set_source_rgb(cr.get(), 0.78, 0.82, 0.86);
            cairo_set_line_width(cr.get(), 1.0);
            cairo_rectangle(cr.get(), 0.5, 0.5, thumbW - 1.0, thumbH - 1.0);
            cairo_stroke(cr.get());
            xoj::util::GObjectSPtr<GdkPixbuf> comp(gdk_pixbuf_get_from_surface(surf.get(), 0, 0, thumbW, thumbH),
                                                   xoj::util::adopt);
            child = gtk_image_new_from_pixbuf(comp.get());
        }
    }
    if (!child) {
        child = gtk_label_new(fallbackTxt);
    }

    gtk_button_set_child(GTK_BUTTON(btn), child);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), prefixedAction);
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), g_variant_new_int32(id));
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));
    return btn;
}

GtkWidget* createEntryWithoutPreview(const char* label, size_t entryNb, const std::string_view& prefixedActionName) {
    GtkWidget* button = gtk_toggle_button_new();

    GtkWidget* labelWidget = gtk_label_new(label);
    gtk_label_set_wrap_mode(GTK_LABEL(labelWidget), PANGO_WRAP_WORD);
    gtk_label_set_wrap(GTK_LABEL(labelWidget), true);
    gtk_label_set_justify(GTK_LABEL(labelWidget), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(labelWidget), 1);
    gtk_widget_set_size_request(labelWidget, xoj::helper::PREVIEW_WIDTH, xoj::helper::PREVIEW_HEIGHT);

    gtk_button_set_child(GTK_BUTTON(button), labelWidget);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), prefixedActionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), xoj::util::makeGVariantSPtr(entryNb).get());
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(button));
    return button;
}

GtkGrid* createEmptyGrid() {
    GtkGrid* grid = GTK_GRID(gtk_grid_new());

    gtk_grid_set_column_homogeneous(grid, true);
    gtk_grid_set_row_homogeneous(grid, true);
    gtk_grid_set_column_spacing(grid, 10);
    gtk_grid_set_row_spacing(grid, 10);
    gtk_widget_set_margin_start(GTK_WIDGET(grid), 10);
    gtk_widget_set_margin_end(GTK_WIDGET(grid), 10);

    return grid;
}
auto getInitiallySelectedPaperSize(const Settings* settings) -> std::optional<PaperSize> {
    if (settings) {
        return settings->getPageTemplateSettings().isCopyLastPageSize() ?
                       std::nullopt :
                       std::optional{PaperSize(settings->getPageTemplateSettings())};
    }
    return std::nullopt;
}
auto createOrientationGAction(PaperOrientation orientation) -> GSimpleAction* {
    return g_simple_action_new_stateful(ORIENTATION_SELECTION_ACTION_NAME, G_VARIANT_TYPE_BOOLEAN,
                                        g_variant_new_boolean(static_cast<bool>(orientation)));
}
auto createPageSizeComboBoxChangeSelectionGAction() -> GSimpleAction* {
    return g_simple_action_new(PAGESIZE_COMBOBOX_CHANGE_ACTION_NAME, G_VARIANT_TYPE_UINT32);
}
auto createPageSizeChangedGAction() -> GSimpleAction* {
    return g_simple_action_new(PAGESIZE_CHANGED_ACTION_NAME, nullptr);
}

/**
 * @brief Create a togglebutton containing a miniature of the given (standard) page type
 *      The toggle button is initialized to follow a GAction with the given action name and target value entryNb.
 *      The returned widget is a floating ref.
 */
GtkWidget* createEntryWithPreview(const PageTypeInfo* pti, size_t entryNb, const std::string_view& prefixedActionName) {
    GtkWidget* button = gtk_toggle_button_new();

    // // Use to restore labels in the menu
    // GtkWidget* label = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    // gtk_box_append(GTK_BOX(label), createPreviewImage(*pti));
    // gtk_box_append(GTK_BOX(label), gtk_label_new(pti->name.c_str()));
    // gtk_button_set_child(GTK_BUTTON(button), label);

    GtkWidget* preview = xoj::helper::createPreviewImage(pti->page);
    gtk_widget_set_tooltip_text(preview, pti->name.c_str());
    gtk_button_set_child(GTK_BUTTON(button), preview);  // takes ownership of preview
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), prefixedActionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), xoj::util::makeGVariantSPtr(entryNb).get());
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(button));
    return button;
}

/**
 * @brief Create a grid containing a miniature for each one the given (standard) page types
 *      The returned widget is a floating ref.
 */
GtkWidget* createPreviewGrid(const std::vector<std::unique_ptr<PageTypeInfo>>& pageTypes,
                             const std::string_view& prefixedActionName) {
    GtkGrid* grid = createEmptyGrid();
    gtk_widget_set_margin_top(GTK_WIDGET(grid), 10);

    size_t n = 0;
    int gridX = 0;
    int gridY = 0;

    for (const auto& pageInfo: pageTypes) {
        // Special page types do not get a preview
        xoj_assert(!pageInfo->page.isSpecial());
        auto* entry = createEntryWithPreview(pageInfo.get(), n++, prefixedActionName);
        if (gridX >= PAGE_TYPES_PER_ROW) {
            gridX = 0;
            gridY++;
        }
        gtk_grid_attach(grid, entry, gridX, gridY, 1, 1);
        gridX++;
    }
    return GTK_WIDGET(grid);
}

GtkWidget* createOrientationButton(std::string_view actionName, GtkOrientation orientation, std::string_view icon) {
    GtkWidget* button = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(button), icon.data());
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), actionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), g_variant_new_boolean(orientation));
    return button;
}

/**
 * @brief Create a separator with custom margins
 */
GtkWidget* createSeparator() {
    GtkWidget* separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_start(separator, 7);
    gtk_widget_set_margin_end(separator, 7);
    return separator;
}

};  // namespace

PageTypeSelectionPopover::PageTypeSelectionPopover(Control* control, Settings* settings, GtkApplicationWindow* win):
        PageTypeSelectionMenuBase(control->getPageTypes(), settings, PAGETYPE_SELECTION_ACTION_NAME),
        control(control),
        controller(control->getPageBackgroundChangeController()),
        settings(settings),
        selectedPageSize(getInitiallySelectedPaperSize(settings)),
        selectedOrientation(selectedPageSize ? selectedPageSize->orientation() : PaperOrientation::VERTICAL) {
    static_assert(is_action_namespace_match<decltype(win)>(G_ACTION_NAMESPACE));

    PaperFormatUtils::loadDefaultPaperSizes(paperSizeMenuOptions);
    // Add Special options
    customPaperSizeIndex = static_cast<uint32_t>(paperSizeMenuOptions.size());
    paperSizeMenuOptions.emplace_back(_("Custom"));
    copyCurrentPaperSizeIndex = static_cast<uint32_t>(paperSizeMenuOptions.size());
    paperSizeMenuOptions.emplace_back(_("Copy current page"));

    this->controller->setPaperSizeForNewPages(this->selectedPageSize);

    orientationAction.reset(createOrientationGAction(selectedOrientation), xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(orientationAction.get()));
    g_simple_action_set_enabled(orientationAction.get(), selectedPageSize.has_value());
    g_signal_connect(G_OBJECT(orientationAction.get()), "change-state", G_CALLBACK(changedOrientationSelectionCallback),
                     this);

    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(typeSelectionAction.get()));

    comboBoxChangeSelectionAction.reset(createPageSizeComboBoxChangeSelectionGAction(), xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(comboBoxChangeSelectionAction.get()));

    pageSizeChangedAction.reset(createPageSizeChangedGAction(), xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(pageSizeChangedAction.get()));

    boardColorAction.reset(
            g_simple_action_new_stateful(BOARD_COLOR_ACTION_NAME, G_VARIANT_TYPE_INT32, g_variant_new_int32(0)),
            xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(boardColorAction.get()));
    g_signal_connect(G_OBJECT(boardColorAction.get()), "change-state", G_CALLBACK(changedBoardColorCallback), this);

    headerStyleAction.reset(
            g_simple_action_new_stateful(HEADER_STYLE_ACTION_NAME, G_VARIANT_TYPE_INT32, g_variant_new_int32(0)),
            xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(headerStyleAction.get()));
    g_signal_connect(G_OBJECT(headerStyleAction.get()), "change-state", G_CALLBACK(changedHeaderStyleCallback), this);

    wmStyleAction.reset(
            g_simple_action_new_stateful(WM_STYLE_ACTION_NAME, G_VARIANT_TYPE_INT32, g_variant_new_int32(0)),
            xoj::util::adopt);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(wmStyleAction.get()));
    g_signal_connect(G_OBJECT(wmStyleAction.get()), "change-state", G_CALLBACK(changedWmStyleCallback), this);
}
template <bool changeComboBoxSelection>
void PageTypeSelectionPopover::setSelectedPaperSize(const std::optional<PaperSize>& newPageSize) {
    if (newPageSize != selectedPageSize) {
        if constexpr (changeComboBoxSelection) {
            ignoreComboBoxSelectionChange = true;
            g_action_activate(G_ACTION(comboBoxChangeSelectionAction.get()),
                              g_variant_new_uint32(static_cast<uint32_t>(getComboBoxIndexForPaperSize(newPageSize))));
            ignoreComboBoxSelectionChange = false;
        }

        selectedPageSize = newPageSize;
        if (selectedPageSize) {
            g_simple_action_set_state(orientationAction.get(),
                                      g_variant_new_boolean(static_cast<bool>(selectedPageSize->orientation())));
        }
        g_simple_action_set_enabled(orientationAction.get(), selectedPageSize.has_value());

        // Updates sensitivity of 'apply to current'-button
        g_action_activate(G_ACTION(this->pageSizeChangedAction.get()), nullptr);

        controller->setPaperSizeForNewPages(selectedPageSize);
    }
}
// Explicit instantiation of the two possible bool values to avoid having to put the function template into header
template void PageTypeSelectionPopover::setSelectedPaperSize<true>(const std::optional<PaperSize>& newPageSize);
template void PageTypeSelectionPopover::setSelectedPaperSize<false>(const std::optional<PaperSize>& newPageSize);

unsigned int PageTypeSelectionPopover::getComboBoxIndexForPaperSize(const std::optional<PaperSize>& paperSize) const {
    if (!paperSize) {
        return copyCurrentPaperSizeIndex;
    }

    for (unsigned int i = 0; i < customPaperSizeIndex; i++) {
        auto& currentPaperSize = std::get<xoj::util::GtkPaperSizeUPtr>(paperSizeMenuOptions[i]);
        const PaperSize aDefaultPaperSize(currentPaperSize);
        if (paperSize->equalDimensions(aDefaultPaperSize)) {
            return i;
        }
    }
    return customPaperSizeIndex;  // Custom option is returned if no matching format is found
}
GtkWidget* PageTypeSelectionPopover::createPopover() const {
    /**
     * Used to connect to GAction changes: the GAction can outlive the widget. This ensures the callback is disabled
     * when the widget is destroyed. Like g_signal_connect_object() except the callback data contains a pointer to *this
     */
    auto connectToLonglivedAction = [this](GSimpleAction* act, const char* signalname, GCallback cb, GtkWidget* w) {
        auto* closure =
                g_cclosure_new(cb, new std::pair<GtkWidget*, const PageTypeSelectionPopover*>(w, this),
                               xoj::util::closure_notify_cb<std::pair<GtkWidget*, const PageTypeSelectionPopover*>>);
        g_object_watch_closure(G_OBJECT(w), closure);
        g_signal_connect_closure(G_OBJECT(act), signalname, closure, GConnectFlags(0));
    };

    GtkWidget* popover = gtk_popover_new();

    // Todo(cpp20): constexpr this
    std::string prefixedPageTypeActionName = G_ACTION_NAMESPACE;
    prefixedPageTypeActionName += PAGETYPE_SELECTION_ACTION_NAME;
    std::string prefixedOrientationActionName = std::string(G_ACTION_NAMESPACE) + ORIENTATION_SELECTION_ACTION_NAME;

    GtkBox* box = GTK_BOX(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0));
    gtk_popover_set_child(GTK_POPOVER(popover), GTK_WIDGET(box));

    GtkWidget* previewGrid = createPreviewGrid(types->getPageTypes(), prefixedPageTypeActionName);
    gtk_widget_set_margin_bottom(previewGrid, 5);
    gtk_box_append(box, previewGrid);

    gtk_box_append(box, createSeparator());

    GtkGrid* specialTypesGrid = createEmptyGrid();
    gtk_widget_set_margin_top(GTK_WIDGET(specialTypesGrid), 5);
    gtk_widget_set_margin_bottom(GTK_WIDGET(specialTypesGrid), 5);

    int gridX = 0;
    // Create a special entry for copying the current page's background
    // It has index == npos
    gtk_grid_attach(specialTypesGrid,
                    createEntryWithoutPreview(_("Copy current background"), npos, prefixedPageTypeActionName), gridX++,
                    0, 1, 1);

    // The indices of special page types start after the normal page types'
    size_t n = types->getPageTypes().size();
    for (const auto& pageInfo: types->getSpecialPageTypes()) {
        gtk_grid_attach(specialTypesGrid,
                        createEntryWithoutPreview(pageInfo->name.c_str(), n++, prefixedPageTypeActionName), gridX++, 0,
                        1, 1);
    }

    while (gridX < PAGE_TYPES_PER_ROW) {
        // Add empty cells to the grid so the buttons don't get extended
        gtk_grid_attach(specialTypesGrid, gtk_label_new(""), gridX++, 0, 1, 1);
    }

    GtkBox* pageFormatBox = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0));
    gtk_widget_set_margin_start(GTK_WIDGET(pageFormatBox), 10);
    gtk_widget_set_margin_end(GTK_WIDGET(pageFormatBox), 10);
    gtk_widget_set_margin_top(GTK_WIDGET(pageFormatBox), 7);
    gtk_widget_set_margin_bottom(GTK_WIDGET(pageFormatBox), 10);

    GtkBox* orientationFormatBox = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0));
    gtk_widget_add_css_class(GTK_WIDGET(orientationFormatBox), "linked");
    gtk_widget_add_css_class(GTK_WIDGET(orientationFormatBox), "orientationFormatBox");

    std::array<GtkWidget*, 2> orientationButtons{};
    orientationButtons[GTK_ORIENTATION_VERTICAL] = createOrientationButton(
            prefixedOrientationActionName, GTK_ORIENTATION_VERTICAL, "xopp-orientation-portrait");
    orientationButtons[GTK_ORIENTATION_HORIZONTAL] = createOrientationButton(
            prefixedOrientationActionName, GTK_ORIENTATION_HORIZONTAL, "xopp-orientation-landscape");

    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(orientationButtons[GTK_ORIENTATION_VERTICAL]));
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(orientationButtons[GTK_ORIENTATION_HORIZONTAL]));

    gtk_box_append(orientationFormatBox, orientationButtons[GTK_ORIENTATION_VERTICAL]);
    gtk_box_append(orientationFormatBox, orientationButtons[GTK_ORIENTATION_HORIZONTAL]);

    gtk_box_append(pageFormatBox, GTK_WIDGET(orientationFormatBox));
    gtk_widget_set_hexpand(GTK_WIDGET(orientationFormatBox), true);

    GtkWidget* pageFormatComboBox = gtk_combo_box_new();
    PaperFormatUtils::fillPaperFormatDropDown(paperSizeMenuOptions, GTK_COMBO_BOX(pageFormatComboBox));
    gtk_widget_set_halign(pageFormatComboBox, GTK_ALIGN_END);
    gtk_combo_box_set_active(GTK_COMBO_BOX(pageFormatComboBox),
                             static_cast<gint>(getComboBoxIndexForPaperSize(selectedPageSize)));
    g_signal_connect(pageFormatComboBox, "changed", G_CALLBACK(changedPaperFormatTemplateCb),
                     const_cast<PageTypeSelectionPopover*>(this));
    gtk_box_append(pageFormatBox, pageFormatComboBox);

    connectToLonglivedAction(
            this->typeSelectionAction.get(), "notify::state",
            G_CALLBACK((+[](GObject* a, GParamSpec*, gpointer pointerTuple) {
                auto [pageFormatCB, self] =
                        *static_cast<std::pair<GtkWidget*, const PageTypeSelectionPopover*>*>(pointerTuple);
                xoj::util::GVariantSPtr state(g_action_get_state(G_ACTION(a)), xoj::util::adopt);
                auto selectedIndex = getGVariantValue<size_t>(state.get());
                // Enable page format selection for all page types except special ones (PDF and image)
                bool shouldPageFormatSettingsBeEnabled =
                        selectedIndex == COPY_CURRENT_PLACEHOLDER || selectedIndex < self->types->getPageTypes().size();
                gtk_widget_set_sensitive(pageFormatCB, shouldPageFormatSettingsBeEnabled);

                g_simple_action_set_enabled(self->orientationAction.get(),
                                            shouldPageFormatSettingsBeEnabled && self->selectedPageSize.has_value());
            })),
            pageFormatComboBox);

    gtk_box_append(box, GTK_WIDGET(specialTypesGrid));
    gtk_box_append(box, createSeparator());

    // --- Section Sersif Board : Couleur Tableau (Blanc / Noir / Vert) ---
    std::string prefBoardAct = std::string(G_ACTION_NAMESPACE) + BOARD_COLOR_ACTION_NAME;
    std::string prefHdrAct = std::string(G_ACTION_NAMESPACE) + HEADER_STYLE_ACTION_NAME;
    std::string prefWmAct = std::string(G_ACTION_NAMESPACE) + WM_STYLE_ACTION_NAME;

    GtkBox* boardRow = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6));
    gtk_widget_set_margin_start(GTK_WIDGET(boardRow), 10);
    gtk_widget_set_margin_end(GTK_WIDGET(boardRow), 10);
    gtk_widget_set_margin_top(GTK_WIDGET(boardRow), 6);
    gtk_widget_set_margin_bottom(GTK_WIDGET(boardRow), 4);
    GtkWidget* boardLbl = gtk_label_new("Tableau :");
    gtk_widget_set_halign(boardLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(boardLbl, true);
    gtk_box_append(boardRow, boardLbl);
    const char* boardTooltips[3] = {"Tableau Blanc", "Tableau Noir", "Tableau Vert"};
    for (int i = 0; i < 3; i++) {
        GtkWidget* btn = gtk_toggle_button_new();
        gtk_button_set_child(GTK_BUTTON(btn), createBoardSwatchPreview(i, boardTooltips[i]));
        gtk_widget_set_tooltip_text(btn, boardTooltips[i]);
        gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), prefBoardAct.c_str());
        gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), g_variant_new_int32(i));
        xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));
        gtk_box_append(boardRow, btn);
    }
    gtk_box_append(box, GTK_WIDGET(boardRow));

    // --- Section Sersif Board : En-têtes (Aucun + 4 Modèles Visuels) ---
    auto* sp = control->getGladeSearchPath();
    GtkBox* hdrRow = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4));
    gtk_widget_set_margin_start(GTK_WIDGET(hdrRow), 10);
    gtk_widget_set_margin_end(GTK_WIDGET(hdrRow), 10);
    gtk_widget_set_margin_top(GTK_WIDGET(hdrRow), 3);
    gtk_widget_set_margin_bottom(GTK_WIDGET(hdrRow), 3);
    GtkWidget* hdrLbl = gtk_label_new("En-tête :");
    gtk_widget_set_halign(hdrLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(hdrLbl, true);
    gtk_box_append(hdrRow, hdrLbl);
    const char* hdrTips[5] = {"Sans en-tête", "1: Pills Pro", "2: Minimaliste", "3: Bandeau Vert/Or", "4: Badge Coin"};
    for (int i = 0; i <= 4; i++) {
        fs::path p = (i > 0 && sp) ? sp->findFile("branding", "header-" + std::to_string(i) + "-light.png") : fs::path{};
        gtk_box_append(hdrRow, createThumbnailToggle(p, 52, 22, "Aucun", hdrTips[i], i, prefHdrAct.c_str()));
    }
    gtk_box_append(box, GTK_WIDGET(hdrRow));

    // --- Section Sersif Board : Watermarks (Aucun + 4 Modèles Visuels) ---
    GtkBox* wmRow = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4));
    gtk_widget_set_margin_start(GTK_WIDGET(wmRow), 10);
    gtk_widget_set_margin_end(GTK_WIDGET(wmRow), 10);
    gtk_widget_set_margin_top(GTK_WIDGET(wmRow), 3);
    gtk_widget_set_margin_bottom(GTK_WIDGET(wmRow), 6);
    GtkWidget* wmLbl = gtk_label_new("Watermark :");
    gtk_widget_set_halign(wmLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(wmLbl, true);
    gtk_box_append(wmRow, wmLbl);
    const char* wmTips[5] = {"Sans watermark", "1: Centre 26°", "2: Mosaïque", "3: Marge droite", "4: Sceau officiel"};
    for (int i = 0; i <= 4; i++) {
        fs::path p = (i > 0 && sp) ? sp->findFile("branding", "wm-" + std::to_string(i) + "-light.png") : fs::path{};
        gtk_box_append(wmRow, createThumbnailToggle(p, 42, 26, "Aucun", wmTips[i], i, prefWmAct.c_str()));
    }
    gtk_box_append(box, GTK_WIDGET(wmRow));

    gtk_box_append(box, createSeparator());
    gtk_box_append(box, GTK_WIDGET(pageFormatBox));

    GtkWidget* applyToCurrentPageButton = gtk_button_new_with_label(_("Apply to current page"));
    g_signal_connect_data(
            applyToCurrentPageButton, "clicked", G_CALLBACK((+[](GtkButton*, gpointer pointerTuple) {
                auto [self, popover] =
                        *static_cast<std::tuple<const PageTypeSelectionPopover*, GtkPopover*>*>(pointerTuple);
                size_t curPage = self->control->getCurrentPageNo();
                if (self->selectedPT) {
                    self->controller->changeCurrentPageBackground(self->selectedPT.value());
                }
                if (self->selectedPageSize && (!self->selectedPT.has_value() || !self->selectedPT->isSpecial())) {
                    self->controller->changeCurrentPageSize(self->selectedPageSize.value());
                }
                self->controller->applyBoardColorToPage(curPage, boardColorFromIndex(self->selectedBoardIndex));
                self->controller->applySersifBrandingToPage(curPage, self->selectedHeaderStyle, self->selectedWmStyle);
            })),
            new std::tuple<const PageTypeSelectionPopover*, GtkPopover*>(this, GTK_POPOVER(popover)),
            xoj::util::closure_notify_cb<std::tuple<const PageTypeSelectionPopover*, GtkPopover*>>, GConnectFlags(0));
    gtk_widget_set_margin_start(applyToCurrentPageButton, 10);
    gtk_widget_set_margin_end(applyToCurrentPageButton, 10);
    gtk_widget_set_margin_bottom(applyToCurrentPageButton, 3);
    gtk_box_append(box, applyToCurrentPageButton);

    // Toujours actif car Tableau / En-tête / Watermark sont sélectionnables
    gtk_widget_set_sensitive(applyToCurrentPageButton, true);

    connectToLonglivedAction(
            this->typeSelectionAction.get(), "notify::state",
            G_CALLBACK((+[](GObject* a, GParamSpec*, gpointer pointerTuple) {
                auto [btn, self] = *static_cast<std::pair<GtkWidget*, const PageTypeSelectionPopover*>*>(pointerTuple);
                xoj::util::GVariantSPtr state(g_action_get_state(G_ACTION(a)), xoj::util::adopt);
                auto selectedIndex = getGVariantValue<size_t>(state.get());
                gtk_widget_set_sensitive(
                        btn, selectedIndex != COPY_CURRENT_PLACEHOLDER || self->selectedPageSize.has_value());
            })),
            applyToCurrentPageButton);

    connectToLonglivedAction(
            this->pageSizeChangedAction.get(), "activate",
            G_CALLBACK((+[](GSimpleAction*, GVariant*, gpointer pointerTuple) {
                auto [btn, self] = *static_cast<std::pair<GtkWidget*, const PageTypeSelectionPopover*>*>(pointerTuple);
                gtk_widget_set_sensitive(btn, self->selectedPT.has_value() || self->selectedPageSize.has_value());
            })),
            applyToCurrentPageButton);

    g_signal_connect_object(this->comboBoxChangeSelectionAction.get(), "activate",
                            G_CALLBACK(+[](GSimpleAction*, GVariant* comboBoxIndex, gpointer comboBoxPtr) {
                                auto* comboBox = static_cast<GtkWidget*>(comboBoxPtr);
                                gtk_combo_box_set_active(GTK_COMBO_BOX(comboBox),
                                                         static_cast<gint>(getGVariantValue<guint32>(comboBoxIndex)));
                            }),
                            pageFormatComboBox, GConnectFlags(0));

    GtkWidget* applyToAllPagesButton = gtk_button_new_with_label(_("Apply to all pages"));
    g_signal_connect_data(
            applyToAllPagesButton, "clicked", G_CALLBACK((+[](GtkWidget*, gpointer pointerTuple) {
                auto [self, popover] =
                        *static_cast<std::tuple<const PageTypeSelectionPopover*, GtkPopover*>*>(pointerTuple);
                const PageRef currentPage = self->control->getCurrentPage();
                PageType pt = self->selectedPT.value_or(currentPage->getBackgroundType());
                self->controller->applyBackgroundToAllPages(pt);

                if (!pt.isSpecial()) {  // Special backgrounds come with their size
                    self->controller->applyPageSizeToAllPages(self->selectedPageSize.value_or(
                            PaperSize(currentPage->getWidth(), currentPage->getHeight())));
                }
                self->controller->applyBoardColorToAllPages(boardColorFromIndex(self->selectedBoardIndex));
                self->controller->applySersifBrandingToAllPages(self->selectedHeaderStyle, self->selectedWmStyle);
            })),
            new std::tuple<const PageTypeSelectionPopover*, GtkPopover*>(this, GTK_POPOVER(popover)),
            xoj::util::closure_notify_cb<std::tuple<const PageTypeSelectionPopover*, GtkPopover*>>, GConnectFlags(0));
    gtk_widget_set_margin_start(applyToAllPagesButton, 10);
    gtk_widget_set_margin_end(applyToAllPagesButton, 10);
    gtk_widget_set_margin_top(applyToAllPagesButton, 3);
    gtk_widget_set_margin_bottom(applyToAllPagesButton, 10);
    gtk_box_append(box, applyToAllPagesButton);

    gtk_widget_show_all(GTK_WIDGET(box));

    return popover;
}
void PageTypeSelectionPopover::changedPaperFormatTemplateCb(GtkComboBox* widget, PageTypeSelectionPopover* self) {
    if (self->ignoreComboBoxSelectionChange) {
        return;
    }
    auto selected = static_cast<uint32_t>(gtk_combo_box_get_active(widget));
    if (selected < self->customPaperSizeIndex) {
        auto orientation = static_cast<PaperOrientation>(getGVariantValue<bool>(
                xoj::util::GVariantSPtr(g_action_get_state(G_ACTION(self->orientationAction.get())), xoj::util::adopt)
                        .get()));

        PaperSize paperSize(std::get<xoj::util::GtkPaperSizeUPtr>(self->paperSizeMenuOptions[selected]));
        if (paperSize.orientation() != orientation) {
            paperSize.swapWidthHeight();
        }

        self->setSelectedPaperSize<false>(paperSize);
    } else if (selected == self->customPaperSizeIndex) {
        std::unique_ptr<xoj::popup::PopupWindowWrapper<xoj::popup::FormatDialog>> popup;
        auto callback = [self](double width, double height) {
            self->setSelectedPaperSize<true>(PaperSize(width, height));
        };
        if (self->selectedPageSize) {
            popup = std::make_unique<xoj::popup::PopupWindowWrapper<xoj::popup::FormatDialog>>(
                    self->control->getGladeSearchPath(), self->settings, self->selectedPageSize->width,
                    self->selectedPageSize->height, callback);
        } else {
            const auto& model = self->settings->getPageTemplateSettings();
            popup = std::make_unique<xoj::popup::PopupWindowWrapper<xoj::popup::FormatDialog>>(
                    self->control->getGladeSearchPath(), self->settings, model.getPageWidth(), model.getPageHeight(),
                    callback);
        }
        popup->show(self->control->getGtkWindow());

    } else if (selected == self->copyCurrentPaperSizeIndex) {
        self->setSelectedPaperSize<false>(std::nullopt);
    }
}
void PageTypeSelectionPopover::changedOrientationSelectionCallback(GSimpleAction* ga, GVariant* parameter,
                                                                   PageTypeSelectionPopover* self) {
    g_simple_action_set_state(ga, parameter);
    self->selectedOrientation = static_cast<PaperOrientation>(getGVariantValue<bool>(parameter));
    if (self->selectedPageSize && (self->selectedPageSize->orientation() != self->selectedOrientation)) {
        self->selectedPageSize->swapWidthHeight();
        self->controller->setPaperSizeForNewPages(self->selectedPageSize);
    }
}

void PageTypeSelectionPopover::entrySelected(const PageTypeInfo*) {
    this->controller->setPageTypeForNewPages(this->selectedPT);
}

void PageTypeSelectionPopover::changedBoardColorCallback(GSimpleAction* ga, GVariant* parameter,
                                                         PageTypeSelectionPopover* self) {
    g_simple_action_set_state(ga, parameter);
    self->selectedBoardIndex = g_variant_get_int32(parameter);
    self->controller->setBoardColorForNewPages(boardColorFromIndex(self->selectedBoardIndex));
}

void PageTypeSelectionPopover::changedHeaderStyleCallback(GSimpleAction* ga, GVariant* parameter,
                                                          PageTypeSelectionPopover* self) {
    g_simple_action_set_state(ga, parameter);
    self->selectedHeaderStyle = g_variant_get_int32(parameter);
    self->controller->setHeaderStyleForNewPages(self->selectedHeaderStyle);
}

void PageTypeSelectionPopover::changedWmStyleCallback(GSimpleAction* ga, GVariant* parameter,
                                                      PageTypeSelectionPopover* self) {
    g_simple_action_set_state(ga, parameter);
    self->selectedWmStyle = g_variant_get_int32(parameter);
    self->controller->setWmStyleForNewPages(self->selectedWmStyle);
}

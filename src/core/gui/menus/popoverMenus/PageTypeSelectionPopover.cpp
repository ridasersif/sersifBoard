#include "PageTypeSelectionPopover.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

#include <gdk/gdkkeysyms.h>
#include <glib.h>
#include <gtk/gtkactionable.h>

#include "control/PageBackgroundChangeController.h"
#include "control/pagetype/PageTypeHandler.h"
#include "control/settings/Settings.h"
#include "gui/GladeSearchpath.h"
#include "gui/dialog/FormatDialog.h"
#include "gui/menus/StaticAssertActionNamespace.h"
#include "gui/toolbarMenubar/icon/ColorIcon.h"
#include "model/XojPage.h"
#include "util/Assert.h"
#include "util/Color.h"
#include "util/GtkUtil.h"
#include "util/PathUtil.h"
#include "util/PopupWindowWrapper.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GVariantSPtr.h"
#include "view/background/BackgroundView.h"


namespace {
constexpr auto PAGE_TYPES_PER_ROW = 6;
constexpr auto G_ACTION_NAMESPACE = "win.";
constexpr auto PAGETYPE_SELECTION_ACTION_NAME = "select-page-type-of-new-page";
constexpr auto ORIENTATION_SELECTION_ACTION_NAME = "select-page-orientation-of-new-page";
constexpr auto PAGESIZE_COMBOBOX_CHANGE_ACTION_NAME = "change-combobox-page-size-selection-new-page";
constexpr auto PAGESIZE_CHANGED_ACTION_NAME = "changed-page-size-selection-new-page";
constexpr auto BOARD_COLOR_ACTION_NAME = "select-sersif-board-color";
constexpr auto HEADER_STYLE_ACTION_NAME = "select-sersif-header-style";
constexpr auto WM_STYLE_ACTION_NAME = "select-sersif-wm-style";

struct BoardSwatchPreset {
    Color color;
    const char* shortLabel;
    const char* tooltip;
};

constexpr std::array<BoardSwatchPreset, 15> BOARD_COLOR_PRESETS = {{
        {Color{0xffffffU}, "Blanc", "Tableau Blanc classique"},
        {Color{0xf4f5f7U}, "Froissé", "Papier blanc froissé (texture réaliste)"},
        {Color{0xfef3c7U}, "Crème", "Papier doux / Crème"},
        {Color{0xfce7f3U}, "Rose", "Pastel rose"},
        {Color{0xdbeafeU}, "Bleu ciel", "Bleu ciel doux"},
        {Color{0xdcfce7U}, "Menthe", "Vert menthe reposant"},
        {Color{0xede9feU}, "Lavande", "Lavande doux"},
        {Color{0x064e3bU}, "Vert Uni", "Tableau Vert propre (sans poussière)"},
        {Color{0x0f172aU}, "Bleu Nuit", "Tableau Bleu Nuit uni"},
        {Color{0x111827U}, "Noir Uni", "Tableau Noir propre (sans poussière)"},
        {Color{0x13161cU}, "Noir Craie", "Tableau Noir avec fines traces de craie"},
        {Color{0x074b38U}, "Vert Craie", "Tableau Vert réaliste (texture craie haute définition)"},
        {Color{0x193347U}, "Bleu Craie", "Tableau Bleu Nuit texturé craie"},
        {Color{0x2e3334U}, "Graphite", "Tableau Graphite poussière de craie"},
        {Color{0x1c1e22U}, "Ardoise", "Tableau Ardoise usée (texture craie authentique)"},
}};

const char* getBrandBoardTextureName(Color boardColor) {
    if (boardColor == Color{0xf4f5f7U}) {
        return "board-papier-froisse.png";
    }
    if (boardColor == Color{0x074b38U}) {
        return "board-vert-craie.png";
    }
    if (boardColor == Color{0x193347U}) {
        return "board-bleu-craie.png";
    }
    if (boardColor == Color{0x2e3334U}) {
        return "board-graphite-craie.png";
    }
    if (boardColor == Color{0x1c1e22U}) {
        return "board-ardoise-craie.png";
    }
    return nullptr;
}

Color boardColorFromSelection(int idx, Color customColor) {
    if (idx >= 0 && static_cast<size_t>(idx) < BOARD_COLOR_PRESETS.size()) {
        return BOARD_COLOR_PRESETS[static_cast<size_t>(idx)].color;
    }
    return customColor;
}

bool isDarkColor(Color c) { return (0.299 * c.red + 0.587 * c.green + 0.114 * c.blue) / 255.0 < 0.52; }

std::string cleanPaperLabel(const std::string& raw) {
    if (raw == "Plain") {
        return "Blanc uni";
    }
    if (raw == "Ruled") {
        return "Lignées";
    }
    if (raw == "Ruled with vertical line") {
        return "Marge gauche";
    }
    if (raw == "Ruled with vertical line on the right") {
        return "Marge droite";
    }
    if (raw == "Staves") {
        return "Musique";
    }
    if (raw == "Graph") {
        return "Carreaux 5×5";
    }
    if (raw == "Dotted") {
        return "Points";
    }
    if (raw == "Isometric Dotted") {
        return "Iso. Points";
    }
    if (raw == "Isometric Graph") {
        return "Isométrique";
    }
    if (raw == "Graph with border") {
        return "Cadre";
    }
    if (raw == "Graph with border (bold every 5th)") {
        return "Cadre Bold 5";
    }
    return raw;
}

GtkWidget* createModalSectionLabel(const char* iconTxt, const char* text) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    if (iconTxt && *iconTxt) {
        GtkWidget* ico = gtk_label_new(iconTxt);
        gtk_widget_add_css_class(ico, "sersif-modal-sec-ico");
        gtk_box_append(GTK_BOX(row), ico);
    }
    GtkWidget* lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-modal-sec-lbl");
    gtk_box_append(GTK_BOX(row), lbl);
    return row;
}

GtkWidget* createPaperThumbnailImage(const PageType& pt, int w, int h) {
    constexpr int SCALE = 2;
    const double zoom = static_cast<double>(w) / 220.0;
    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     xoj::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    cairo_save(cr.get());
    cairo_scale(cr.get(), zoom, zoom);
    auto bgView =
            xoj::view::BackgroundView::createRuled(w / zoom, h / zoom, Colors::white, pt, 1.0 / zoom);
    bgView->draw(cr.get());
    cairo_restore(cr.get());

    cairo_set_source_rgba(cr.get(), 0.78, 0.82, 0.87, 0.85);
    cairo_set_line_width(cr.get(), 0.9);
    cairo_rectangle(cr.get(), 0.5, 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

GtkWidget* createPaperCard(const PageTypeInfo* pti, size_t entryNb, std::string_view prefixedActionName, int thumbW,
                           int thumbH) {
    GtkWidget* button = gtk_toggle_button_new();
    gtk_widget_add_css_class(button, "sersif-modal-paper-card");
    gtk_widget_set_tooltip_text(button, pti->name.c_str());

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    GtkWidget* overlay = gtk_overlay_new();
    GtkWidget* thumb = createPaperThumbnailImage(pti->page, thumbW, thumbH);
    gtk_container_add(GTK_CONTAINER(overlay), thumb);

    GtkWidget* checkBadge = gtk_label_new("✓");
    gtk_widget_add_css_class(checkBadge, "sersif-modal-check-badge");
    gtk_widget_set_halign(checkBadge, GTK_ALIGN_END);
    gtk_widget_set_valign(checkBadge, GTK_ALIGN_START);
    gtk_widget_set_margin_top(checkBadge, 3);
    gtk_widget_set_margin_end(checkBadge, 3);
    gtk_widget_set_no_show_all(checkBadge, true);
    gtk_widget_set_visible(checkBadge, false);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), checkBadge);

    g_signal_connect_object(button, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer badgePtr) {
                                gtk_widget_set_visible(GTK_WIDGET(badgePtr), gtk_toggle_button_get_active(b));
                            }),
                            checkBadge, GConnectFlags(0));

    GtkWidget* nameLbl = gtk_label_new(cleanPaperLabel(pti->name).c_str());
    gtk_widget_add_css_class(nameLbl, "sersif-modal-paper-lbl");
    gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(nameLbl), 16);

    gtk_box_append(GTK_BOX(vbox), overlay);
    gtk_box_append(GTK_BOX(vbox), nameLbl);
    gtk_button_set_child(GTK_BUTTON(button), vbox);

    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), prefixedActionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), xoj::util::makeGVariantSPtr(entryNb).get());
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(button));
    return button;
}

GtkWidget* createPaperGridSubset(const std::vector<std::unique_ptr<PageTypeInfo>>& pageTypes, size_t maxItems,
                                 std::string_view prefixedActionName, int cols, int thumbW, int thumbH) {
    GtkGrid* grid = GTK_GRID(gtk_grid_new());
    gtk_grid_set_column_homogeneous(grid, true);
    gtk_grid_set_column_spacing(grid, 8);
    gtk_grid_set_row_spacing(grid, 8);

    size_t limit = maxItems > 0 ? std::min(maxItems, pageTypes.size()) : pageTypes.size();
    int gridX = 0;
    int gridY = 0;
    for (size_t n = 0; n < limit; ++n) {
        const auto& pageInfo = pageTypes[n];
        xoj_assert(!pageInfo->page.isSpecial());
        auto* card = createPaperCard(pageInfo.get(), n, prefixedActionName, thumbW, thumbH);
        if (gridX >= cols) {
            gridX = 0;
            gridY++;
        }
        gtk_grid_attach(grid, card, gridX, gridY, 1, 1);
        gridX++;
    }
    return GTK_WIDGET(grid);
}

GtkWidget* createBoardThumbnailImage(Color boardColor, bool isCustomTile, int w, int h) {
    constexpr int SCALE = 2;
    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     xoj::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    const double bx = 2.0;
    const double by = 1.5;
    const double bw = w - 4.0;
    const double bh = h - 5.0;

    // Subtle desk shadow behind miniature board
    cairo_set_source_rgba(cr.get(), 0.06, 0.09, 0.16, 0.12);
    cairo_rectangle(cr.get(), bx + 1.0, by + 1.5, bw, bh + 2.0);
    cairo_fill(cr.get());

    // Board surface background
    const char* photoFile = isCustomTile ? nullptr : getBrandBoardTextureName(boardColor);
    const bool isChalkSmudged = !isCustomTile && isDarkColor(boardColor) &&
                                (boardColor == Color{0x13161cU} || photoFile != nullptr);
    if (isCustomTile) {
        cairo_pattern_t* grad = cairo_pattern_create_linear(bx, by, bx + bw, by + bh);
        cairo_pattern_add_color_stop_rgb(grad, 0.0, 0.99, 0.91, 0.94);
        cairo_pattern_add_color_stop_rgb(grad, 0.35, 0.91, 0.95, 1.00);
        cairo_pattern_add_color_stop_rgb(grad, 0.70, 0.92, 0.99, 0.95);
        cairo_pattern_add_color_stop_rgb(grad, 1.0, 0.99, 0.95, 0.85);
        cairo_set_source(cr.get(), grad);
        cairo_rectangle(cr.get(), bx, by, bw, bh);
        cairo_fill(cr.get());
        cairo_pattern_destroy(grad);

        // Show small preview swatch badge of currently picked custom color in bottom-right
        Util::cairo_set_source_rgbi(cr.get(), boardColor, 1.0);
        cairo_arc(cr.get(), bx + bw - 12.0, by + bh - 11.0, 6.0, 0, 6.28318);
        cairo_fill_preserve(cr.get());
        cairo_set_source_rgba(cr.get(), 0.25, 0.30, 0.38, 0.65);
        cairo_set_line_width(cr.get(), 0.9);
        cairo_stroke(cr.get());
    } else {
        Util::cairo_set_source_rgbi(cr.get(), boardColor, 1.0);
        cairo_rectangle(cr.get(), bx, by, bw, bh);
        cairo_fill(cr.get());
        if (photoFile) {
            fs::path texImg = Util::getDataSubfolder("ui/branding") / photoFile;
            if (fs::exists(texImg)) {
                GError* slErr = nullptr;
                xoj::util::GObjectSPtr<GdkPixbuf> pb(
                        gdk_pixbuf_new_from_file_at_scale(texImg.string().c_str(), static_cast<int>(bw * SCALE),
                                                          static_cast<int>(bh * SCALE), FALSE, &slErr),
                        xoj::util::adopt);
                if (slErr) {
                    g_error_free(slErr);
                }
                if (pb) {
                    cairo_save(cr.get());
                    cairo_translate(cr.get(), bx, by);
                    cairo_scale(cr.get(), 1.0 / SCALE, 1.0 / SCALE);
                    gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), 0, 0);
                    cairo_paint(cr.get());
                    cairo_restore(cr.get());
                }
            }
        }
    }

    if (isChalkSmudged) {
        // Visually distinctive chalk dust clouds & erased sponge streaks inside preview card
        cairo_pattern_t* smudge1 =
                cairo_pattern_create_radial(bx + bw * 0.42, by + bh * 0.52, 2.0, bx + bw * 0.42, by + bh * 0.52, bw * 0.36);
        cairo_pattern_add_color_stop_rgba(smudge1, 0.0, 0.92, 0.97, 0.94, 0.24);
        cairo_pattern_add_color_stop_rgba(smudge1, 1.0, 0.92, 0.97, 0.94, 0.0);
        cairo_set_source(cr.get(), smudge1);
        cairo_rectangle(cr.get(), bx, by, bw, bh);
        cairo_fill(cr.get());
        cairo_pattern_destroy(smudge1);

        cairo_pattern_t* smudge2 =
                cairo_pattern_create_radial(bx + bw * 0.72, by + bh * 0.38, 1.5, bx + bw * 0.72, by + bh * 0.38, bw * 0.26);
        cairo_pattern_add_color_stop_rgba(smudge2, 0.0, 0.92, 0.97, 0.94, 0.18);
        cairo_pattern_add_color_stop_rgba(smudge2, 1.0, 0.92, 0.97, 0.94, 0.0);
        cairo_set_source(cr.get(), smudge2);
        cairo_rectangle(cr.get(), bx, by, bw, bh);
        cairo_fill(cr.get());
        cairo_pattern_destroy(smudge2);

        cairo_set_source_rgba(cr.get(), 0.94, 0.98, 0.96, 0.14);
        cairo_set_line_width(cr.get(), 5.0);
        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr.get(), bx + bw * 0.18, by + bh * 0.68);
        cairo_curve_to(cr.get(), bx + bw * 0.45, by + bh * 0.36, bx + bw * 0.65, by + bh * 0.64, bx + bw * 0.85,
                       by + bh * 0.28);
        cairo_stroke(cr.get());
    }

    // Subtle top-left glass reflection streak
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, isDarkColor(boardColor) && !isCustomTile ? 0.08 : 0.35);
    cairo_move_to(cr.get(), bx + 2.0, by + bh * 0.45);
    cairo_line_to(cr.get(), bx + bw * 0.48, by + 2.0);
    cairo_line_to(cr.get(), bx + bw * 0.62, by + 2.0);
    cairo_line_to(cr.get(), bx + 2.0, by + bh * 0.65);
    cairo_close_path(cr.get());
    cairo_fill(cr.get());

    // Sample chalk / marker handwriting lines inside miniature classroom board
    const bool dark = isDarkColor(boardColor) && !isCustomTile;
    if (dark) {
        cairo_set_source_rgba(cr.get(), 0.98, 0.99, 1.0, 0.82);
    } else {
        cairo_set_source_rgba(cr.get(), 0.50, 0.07, 0.20, 0.62);
    }
    cairo_set_line_width(cr.get(), 1.35);
    cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr.get(), bx + 9.0, by + bh * 0.34);
    cairo_curve_to(cr.get(), bx + 22.0, by + bh * 0.24, bx + 32.0, by + bh * 0.42, bx + bw * 0.60, by + bh * 0.32);
    cairo_stroke(cr.get());

    if (dark) {
        cairo_set_source_rgba(cr.get(), 0.49, 0.93, 0.82, 0.72);
    } else {
        cairo_set_source_rgba(cr.get(), 0.14, 0.35, 0.78, 0.52);
    }
    cairo_set_line_width(cr.get(), 1.15);
    cairo_move_to(cr.get(), bx + 9.0, by + bh * 0.60);
    cairo_line_to(cr.get(), bx + bw * 0.44, by + bh * 0.60);
    cairo_stroke(cr.get());

    // Metallic / Slate Classroom Frame Border + Chalk Ledge at Bottom
    cairo_set_source_rgba(cr.get(), dark ? 0.55 : 0.68, dark ? 0.46 : 0.72, dark ? 0.34 : 0.78, 1.0);
    cairo_set_line_width(cr.get(), 1.4);
    cairo_rectangle(cr.get(), bx, by, bw, bh);
    cairo_stroke(cr.get());

    // Bottom marker / chalk tray bar
    cairo_set_source_rgba(cr.get(), dark ? 0.45 : 0.55, dark ? 0.40 : 0.60, dark ? 0.35 : 0.68, 0.92);
    cairo_rectangle(cr.get(), bx + 4.0, by + bh - 0.5, bw - 8.0, 2.8);
    cairo_fill(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

GtkWidget* createBoardCardButton(Color color, const char* shortLabel, const char* tooltip, int id,
                                 const char* prefixedAction) {
    GtkWidget* btn = gtk_toggle_button_new();
    gtk_widget_add_css_class(btn, "sersif-modal-board-card");
    gtk_widget_set_tooltip_text(btn, tooltip);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    GtkWidget* overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), createBoardThumbnailImage(color, false, 70, 35));

    GtkWidget* checkBadge = gtk_label_new("✓");
    gtk_widget_add_css_class(checkBadge, "sersif-modal-check-badge");
    gtk_widget_set_halign(checkBadge, GTK_ALIGN_END);
    gtk_widget_set_valign(checkBadge, GTK_ALIGN_START);
    gtk_widget_set_margin_top(checkBadge, 3);
    gtk_widget_set_margin_end(checkBadge, 4);
    gtk_widget_set_no_show_all(checkBadge, true);
    gtk_widget_set_visible(checkBadge, false);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), checkBadge);

    g_signal_connect_object(btn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer badgePtr) {
                                gtk_widget_set_visible(GTK_WIDGET(badgePtr), gtk_toggle_button_get_active(b));
                            }),
                            checkBadge, GConnectFlags(0));

    GtkWidget* nameLbl = gtk_label_new(shortLabel);
    gtk_widget_add_css_class(nameLbl, "sersif-modal-paper-lbl");
    gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);

    gtk_box_append(GTK_BOX(vbox), overlay);
    gtk_box_append(GTK_BOX(vbox), nameLbl);
    gtk_button_set_child(GTK_BUTTON(btn), vbox);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), prefixedAction);
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), g_variant_new_int32(id));
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));
    return btn;
}

void drawScaledPngRect(cairo_t* cr, const fs::path& pngPath, double boxX, double boxY, double boxW, double boxH,
                       int paintPasses = 1) {
    if (pngPath.empty() || !fs::exists(pngPath)) {
        return;
    }
    GError* err = nullptr;
    xoj::util::GObjectSPtr<GdkPixbuf> pb(
            gdk_pixbuf_new_from_file_at_scale(pngPath.string().c_str(),
                                              std::max(8, static_cast<int>(boxW * 2.0)),
                                              std::max(8, static_cast<int>(boxH * 2.0)), TRUE, &err),
            xoj::util::adopt);
    if (err) {
        g_error_free(err);
    }
    if (!pb) {
        return;
    }
    const double iw = gdk_pixbuf_get_width(pb.get()) * 0.5;
    const double ih = gdk_pixbuf_get_height(pb.get()) * 0.5;
    const double dx = boxX + (boxW - iw) * 0.5;
    const double dy = boxY + (boxH - ih) * 0.5;
    cairo_save(cr);
    cairo_translate(cr, dx, dy);
    cairo_scale(cr, 0.5, 0.5);
    gdk_cairo_set_source_pixbuf(cr, pb.get(), 0, 0);
    for (int p = 0; p < paintPasses; ++p) {
        cairo_paint(cr);
    }
    cairo_restore(cr);
}

/**
 * Draws a realistic miniature A4 Landscape sheet showing how a Header or Watermark actually looks on a page.
 */
GtkWidget* createOnPagePreviewWidget(const GladeSearchpath* sp, bool isWatermark, int styleId, int w, int h) {
    constexpr int SCALE = 2;
    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     xoj::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    const double px = 4.0;
    const double py = 3.0;
    const double pw = w - 8.0;
    const double ph = h - 6.0;

    // Subtle page drop shadow
    cairo_set_source_rgba(cr.get(), 0.06, 0.09, 0.16, 0.09);
    cairo_rectangle(cr.get(), px + 1.5, py + 2.0, pw, ph);
    cairo_fill(cr.get());

    // Pure white sheet
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_rectangle(cr.get(), px, py, pw, ph);
    cairo_fill(cr.get());

    // Faint ruled lines representing actual course content space on the sheet
    cairo_set_source_rgba(cr.get(), 0.58, 0.68, 0.80, 0.30);
    cairo_set_line_width(cr.get(), 0.65);
    for (double ly = py + ph * 0.28; ly < py + ph - 6.0; ly += 9.5) {
        cairo_move_to(cr.get(), px + 7.0, ly);
        cairo_line_to(cr.get(), px + pw - 7.0, ly);
    }
    cairo_stroke(cr.get());

    if (styleId > 0 && sp) {
        if (!isWatermark) {
            fs::path hdrPath = sp->findFile("branding", "header-" + std::to_string(styleId) + "-light.png");
            drawScaledPngRect(cr.get(), hdrPath, px + 3.0, py + 2.5, pw - 6.0, ph * 0.22, 1);
        } else {
            fs::path wmPath = sp->findFile("branding", "wm-" + std::to_string(styleId) + "-light.png");
            // Paint 2 passes at micro thumbnail size so translucent watermarks remain legible on preview cards
            if (styleId == 1 || styleId == 6) {
                drawScaledPngRect(cr.get(), wmPath, px + pw * 0.12, py + ph * 0.20, pw * 0.76, ph * 0.60, 2);
            } else if (styleId == 2) {
                drawScaledPngRect(cr.get(), wmPath, px + pw * 0.05, py + ph * 0.14, pw * 0.90, ph * 0.72, 2);
            } else if (styleId == 3) {
                drawScaledPngRect(cr.get(), wmPath, px + pw - 14.0, py + ph * 0.12, 11.0, ph * 0.76, 2);
            } else if (styleId == 4) {
                drawScaledPngRect(cr.get(), wmPath, px + pw - 36.0, py + ph - 36.0, 31.0, 31.0, 2);
            } else if (styleId == 5) {
                drawScaledPngRect(cr.get(), wmPath, px + pw * 0.24, py + ph * 0.20, pw * 0.52, ph * 0.60, 2);
            } else if (styleId == 7) {
                drawScaledPngRect(cr.get(), wmPath, px + pw * 0.08, py + ph - 14.0, pw * 0.84, 11.0, 2);
            } else {
                drawScaledPngRect(cr.get(), wmPath, px + pw * 0.06, py + ph * 0.14, pw * 0.88, ph * 0.72, 2);
            }
        }
    }

    // Crisp sheet border
    cairo_set_source_rgba(cr.get(), 0.76, 0.80, 0.86, 1.0);
    cairo_set_line_width(cr.get(), 0.85);
    cairo_rectangle(cr.get(), px + 0.5, py + 0.5, pw - 1.0, ph - 1.0);
    cairo_stroke(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

GtkWidget* createBrandingPageCard(const GladeSearchpath* sp, bool isWatermark, const char* title,
                                  const char* subtitle, int id, const char* prefixedAction) {
    GtkWidget* btn = gtk_toggle_button_new();
    gtk_widget_add_css_class(btn, "sersif-modal-brand-card");
    gtk_widget_set_hexpand(btn, true);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    GtkWidget* overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), createOnPagePreviewWidget(sp, isWatermark, id, 148, 102));

    GtkWidget* badge = gtk_label_new("✓");
    gtk_widget_add_css_class(badge, "sersif-modal-check-badge");
    gtk_widget_set_halign(badge, GTK_ALIGN_END);
    gtk_widget_set_valign(badge, GTK_ALIGN_START);
    gtk_widget_set_margin_top(badge, 5);
    gtk_widget_set_margin_end(badge, 6);
    gtk_widget_set_no_show_all(badge, true);
    gtk_widget_set_visible(badge, false);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), badge);

    g_signal_connect_object(btn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer bp) {
                                gtk_widget_set_visible(GTK_WIDGET(bp), gtk_toggle_button_get_active(b));
                            }),
                            badge, GConnectFlags(0));

    GtkWidget* tLbl = gtk_label_new(title);
    gtk_widget_add_css_class(tLbl, "sersif-pop-inline-lbl");
    GtkWidget* sLbl = gtk_label_new(subtitle);
    gtk_widget_add_css_class(sLbl, "sersif-pen-sub");

    gtk_box_append(GTK_BOX(vbox), overlay);
    gtk_box_append(GTK_BOX(vbox), tLbl);
    gtk_box_append(GTK_BOX(vbox), sLbl);
    gtk_button_set_child(GTK_BUTTON(btn), vbox);

    gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), prefixedAction);
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), g_variant_new_int32(id));
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));
    return btn;
}

GtkWidget* createOrientationPill(std::string_view actionName, GtkOrientation orientation, const char* icon,
                                 const char* text) {
    GtkWidget* button = gtk_toggle_button_new();
    gtk_widget_add_css_class(button, "sersif-modal-orient-pill");
    gtk_widget_set_hexpand(button, true);

    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(hbox, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hbox), gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_MENU));
    gtk_box_append(GTK_BOX(hbox), gtk_label_new(text));
    gtk_button_set_child(GTK_BUTTON(button), hbox);

    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), actionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), g_variant_new_boolean(orientation));
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(button));
    return button;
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
        g_action_activate(G_ACTION(this->pageSizeChangedAction.get()), nullptr);
        controller->setPaperSizeForNewPages(selectedPageSize);
    }
}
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
    return customPaperSizeIndex;
}

GtkWidget* PageTypeSelectionPopover::createPopover() const { return gtk_popover_new(); }

void PageTypeSelectionPopover::showModal(GtkWidget*) const {
    if (this->activeModalWindow && GTK_IS_WIDGET(this->activeModalWindow)) {
        gtk_window_present(GTK_WINDOW(this->activeModalWindow));
        return;
    }

    GtkWidget* modal = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    this->activeModalWindow = modal;
    gtk_widget_set_name(modal, "sersifPageConfigModal");
    gtk_window_set_title(GTK_WINDOW(modal), "Configuration de la page");
    {
        const std::string rawId = settings ? settings->getSersifTheme() : std::string("crimson");
        const std::string tId =
                (rawId == "cyan" || rawId == "violet" || rawId == "gold" || rawId == "light" || rawId == "dark" ||
                 rawId == "crimson") ?
                        rawId :
                        std::string("crimson");
        gtk_style_context_add_class(gtk_widget_get_style_context(modal), ("sersif-theme-" + tId).c_str());
    }
    gtk_window_set_transient_for(GTK_WINDOW(modal), control->getGtkWindow());
    gtk_window_set_modal(GTK_WINDOW(modal), TRUE);
    gtk_window_set_position(GTK_WINDOW(modal), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_decorated(GTK_WINDOW(modal), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(modal), FALSE);
    gtk_widget_set_size_request(modal, 910, 660);

    // Enable RGBA visual transparency for genuinely smooth rounded card corners on Windows
    if (GdkScreen* screen = gtk_widget_get_screen(modal)) {
        if (GdkVisual* rgbaVisual = gdk_screen_get_rgba_visual(screen)) {
            gtk_widget_set_visual(modal, rgbaVisual);
        }
    }
    gtk_widget_set_app_paintable(modal, TRUE);

    // CRITICAL: Connect all "win.*" GActions inside this separate GtkWindow to main GtkApplicationWindow!
    gtk_widget_insert_action_group(modal, "win", G_ACTION_GROUP(control->getGtkWindow()));

    g_signal_connect_data(
            modal, "destroy",
            G_CALLBACK(+[](GtkWidget*, gpointer selfPtr) {
                static_cast<const PageTypeSelectionPopover*>(selfPtr)->activeModalWindow = nullptr;
            }),
            const_cast<PageTypeSelectionPopover*>(this), nullptr, GConnectFlags(0));

    g_signal_connect(modal, "key-press-event", G_CALLBACK(+[](GtkWidget* w, GdkEventKey* ev, gpointer) -> gboolean {
                         if (ev && ev->keyval == GDK_KEY_Escape) {
                             gtk_widget_destroy(w);
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     nullptr);

    std::string prefPageType = std::string(G_ACTION_NAMESPACE) + PAGETYPE_SELECTION_ACTION_NAME;
    std::string prefOrient = std::string(G_ACTION_NAMESPACE) + ORIENTATION_SELECTION_ACTION_NAME;
    std::string prefBoard = std::string(G_ACTION_NAMESPACE) + BOARD_COLOR_ACTION_NAME;
    std::string prefHdr = std::string(G_ACTION_NAMESPACE) + HEADER_STYLE_ACTION_NAME;
    std::string prefWm = std::string(G_ACTION_NAMESPACE) + WM_STYLE_ACTION_NAME;

    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(outer, "sersif-modal-root");
    gtk_container_add(GTK_CONTAINER(modal), outer);

    // =========================================================================
    // 1. HEADER BANNER
    // =========================================================================
    GtkWidget* hdrBanner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_name(hdrBanner, "sersifModalHeader");

    GtkWidget* hdrIcoBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(hdrIcoBox, "sersif-modal-hdr-ico");
    gtk_box_append(GTK_BOX(hdrIcoBox), gtk_image_new_from_icon_name("xopp-document-new", GTK_ICON_SIZE_LARGE_TOOLBAR));
    gtk_box_append(GTK_BOX(hdrBanner), hdrIcoBox);

    GtkWidget* hdrTitles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(hdrTitles, true);
    GtkWidget* titleLbl = gtk_label_new("Configuration de la page");
    gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(titleLbl, "sersif-modal-title");
    GtkWidget* subLbl = gtk_label_new("Personnalisez le format, la réglure, les en-têtes et les filigranes");
    gtk_widget_set_halign(subLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(subLbl, "sersif-modal-subtitle");
    gtk_box_append(GTK_BOX(hdrTitles), titleLbl);
    gtk_box_append(GTK_BOX(hdrTitles), subLbl);
    gtk_box_append(GTK_BOX(hdrBanner), hdrTitles);

    GtkWidget* closeBtn = gtk_button_new_with_label("✕");
    gtk_widget_set_name(closeBtn, "sersifModalCloseBtn");
    gtk_widget_set_valign(closeBtn, GTK_ALIGN_CENTER);
    g_signal_connect_swapped(closeBtn, "clicked", G_CALLBACK(gtk_widget_destroy), modal);
    gtk_box_append(GTK_BOX(hdrBanner), closeBtn);
    gtk_box_append(GTK_BOX(outer), hdrBanner);

    // =========================================================================
    // 2. SPLIT WORKSPACE: LEFT NAVIGATION RAIL + RIGHT CONTENT STACK
    // =========================================================================
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, true);
    gtk_box_append(GTK_BOX(outer), body);

    GtkWidget* navRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_widget_set_name(navRail, "sersifModalNav");
    gtk_widget_set_size_request(navRail, 184, -1);
    gtk_box_append(GTK_BOX(body), navRail);

    GtkWidget* stack = gtk_stack_new();
    gtk_widget_set_name(stack, "sersifModalContent");
    gtk_widget_set_hexpand(stack, true);
    gtk_widget_set_vexpand(stack, true);
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(stack), 140);
    gtk_box_append(GTK_BOX(body), stack);

    struct NavDef {
        const char* id;
        const char* icon;
        const char* label;
    };
    constexpr std::array<NavDef, 5> NAVS = {{
            {"general", "⚙", "Général"},
            {"grid", "⊞", "Trame & Papier"},
            {"header", "▤", "En-tête & Pied"},
            {"watermark", "💧", "Filigrane (Watermark)"},
            {"bg", "🖼", "Arrière-plan"},
    }};
    GtkRadioButton* navGroup = nullptr;
    std::array<GtkWidget*, 5> navButtons{};
    for (size_t i = 0; i < NAVS.size(); ++i) {
        GtkWidget* nbtn = gtk_radio_button_new_from_widget(navGroup);
        navGroup = GTK_RADIO_BUTTON(nbtn);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(nbtn), false);
        gtk_widget_add_css_class(nbtn, "sersif-modal-nav-btn");
        GtkWidget* nbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* nico = gtk_label_new(NAVS[i].icon);
        GtkWidget* ntxt = gtk_label_new(NAVS[i].label);
        gtk_widget_set_halign(ntxt, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(nbox), nico);
        gtk_box_append(GTK_BOX(nbox), ntxt);
        gtk_button_set_child(GTK_BUTTON(nbtn), nbox);
        navButtons[i] = nbtn;

        using NavTarget = std::pair<GtkStack*, const char*>;
        auto* pair = new NavTarget(GTK_STACK(stack), NAVS[i].id);
        g_signal_connect_data(
                nbtn, "toggled",
                G_CALLBACK((+[](GtkToggleButton* b, gpointer data) {
                    if (!gtk_toggle_button_get_active(b)) {
                        return;
                    }
                    auto* p = static_cast<NavTarget*>(data);
                    gtk_stack_set_visible_child_name(p->first, p->second);
                })),
                pair, +[](gpointer d, GClosure*) { delete static_cast<NavTarget*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(navRail), nbtn);
    }

    // =========================================================================
    // TAB 0: GÉNÉRAL
    // =========================================================================
    GtkWidget* genBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 11);
    gtk_widget_add_css_class(genBox, "sersif-modal-page");

    GtkWidget* topCards = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

    GtkWidget* fmtCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(fmtCard, "sersif-modal-card");
    gtk_widget_set_hexpand(fmtCard, true);
    gtk_box_append(GTK_BOX(fmtCard), createModalSectionLabel("📄", "Format de la page"));

    GtkWidget* pageFormatComboBox = gtk_combo_box_new();
    gtk_widget_add_css_class(pageFormatComboBox, "sersif-combo");
    PaperFormatUtils::fillPaperFormatDropDown(paperSizeMenuOptions, GTK_COMBO_BOX(pageFormatComboBox));
    gtk_combo_box_set_active(GTK_COMBO_BOX(pageFormatComboBox),
                             static_cast<gint>(getComboBoxIndexForPaperSize(selectedPageSize)));
    g_signal_connect(pageFormatComboBox, "changed", G_CALLBACK(changedPaperFormatTemplateCb),
                     const_cast<PageTypeSelectionPopover*>(this));
    g_signal_connect_object(this->comboBoxChangeSelectionAction.get(), "activate",
                            G_CALLBACK(+[](GSimpleAction*, GVariant* idx, gpointer cbPtr) {
                                gtk_combo_box_set_active(GTK_COMBO_BOX(cbPtr),
                                                         static_cast<gint>(getGVariantValue<guint32>(idx)));
                            }),
                            pageFormatComboBox, GConnectFlags(0));
    gtk_box_append(GTK_BOX(fmtCard), pageFormatComboBox);
    gtk_box_append(GTK_BOX(topCards), fmtCard);

    GtkWidget* orientCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(orientCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(orientCard), createModalSectionLabel("⊡", "Orientation"));
    GtkWidget* orientRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(orientRow),
                   createOrientationPill(prefOrient, GTK_ORIENTATION_VERTICAL, "xopp-orientation-portrait", "Portrait"));
    gtk_box_append(GTK_BOX(orientRow), createOrientationPill(prefOrient, GTK_ORIENTATION_HORIZONTAL,
                                                             "xopp-orientation-landscape", "Paysage"));
    gtk_box_append(GTK_BOX(orientCard), orientRow);
    gtk_box_append(GTK_BOX(topCards), orientCard);
    gtk_box_append(GTK_BOX(genBox), topCards);

    // Row 2: Couleur du Tableau / Page (6x2 Grand Grid de Tableaux Miniatures + Couleur Personnalisée en haut à droite!)
    GtkWidget* colorSection = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget* colorHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* colorLbl = createModalSectionLabel("🎨", "Couleur de la page / Tableau");
    gtk_widget_set_hexpand(colorLbl, true);
    gtk_box_append(GTK_BOX(colorHdrRow), colorLbl);
    gtk_box_append(GTK_BOX(colorSection), colorHdrRow);

    GtkWidget* boardGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(boardGrid), 7);
    gtk_grid_set_column_spacing(GTK_GRID(boardGrid), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(boardGrid), true);

    for (int i = 0; i < static_cast<int>(BOARD_COLOR_PRESETS.size()); ++i) {
        const auto& preset = BOARD_COLOR_PRESETS[static_cast<size_t>(i)];
        GtkWidget* card = createBoardCardButton(preset.color, preset.shortLabel, preset.tooltip, i, prefBoard.c_str());
        gtk_grid_attach(GTK_GRID(boardGrid), card, i % 5, i / 5, 1, 1);
    }

    // Custom Color Button placed cleanly in the header row so the 6x2 board grid stays symmetrical
    GtkWidget* customColorBtn = gtk_toggle_button_new();
    gtk_widget_add_css_class(customColorBtn, "sersif-modal-cfg-btn");
    gtk_widget_set_tooltip_text(customColorBtn, "Choisir une couleur de tableau personnalisée");

    GtkWidget* customRowBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* customOverlay = gtk_overlay_new();
    GtkWidget* customThumbBin = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(customThumbBin, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(customThumbBin), createBoardThumbnailImage(this->customBoardColor, true, 32, 20));
    gtk_container_add(GTK_CONTAINER(customOverlay), customThumbBin);

    GtkWidget* customCheck = gtk_label_new("✓");
    gtk_widget_add_css_class(customCheck, "sersif-modal-check-badge");
    gtk_widget_set_halign(customCheck, GTK_ALIGN_END);
    gtk_widget_set_valign(customCheck, GTK_ALIGN_START);
    gtk_widget_set_no_show_all(customCheck, true);
    gtk_widget_set_visible(customCheck,
                           static_cast<size_t>(this->selectedBoardIndex) >= BOARD_COLOR_PRESETS.size());
    gtk_overlay_add_overlay(GTK_OVERLAY(customOverlay), customCheck);
    g_signal_connect_object(customColorBtn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer badgePtr) {
                                gtk_widget_set_visible(GTK_WIDGET(badgePtr), gtk_toggle_button_get_active(b));
                            }),
                            customCheck, GConnectFlags(0));

    GtkWidget* customLbl = gtk_label_new("Personnalisé");
    gtk_widget_add_css_class(customLbl, "sersif-modal-paper-lbl");
    gtk_box_append(GTK_BOX(customRowBox), customOverlay);
    gtk_box_append(GTK_BOX(customRowBox), customLbl);
    gtk_button_set_child(GTK_BUTTON(customColorBtn), customRowBox);
    gtk_toggle_button_set_active(
            GTK_TOGGLE_BUTTON(customColorBtn),
            static_cast<size_t>(this->selectedBoardIndex) >= BOARD_COLOR_PRESETS.size());

    auto* customGuard = new bool(false);
    g_object_set_data_full(G_OBJECT(customColorBtn), "sersif-custom-guard", customGuard,
                           +[](gpointer p) { delete static_cast<bool*>(p); });

    g_signal_connect_object(
            this->boardColorAction.get(), "notify::state",
            G_CALLBACK(+[](GObject* act, GParamSpec*, gpointer btnPtr) {
                xoj::util::GVariantSPtr st(g_action_get_state(G_ACTION(act)), xoj::util::adopt);
                const int val = g_variant_get_int32(st.get());
                const bool isCustom = static_cast<size_t>(val) >= BOARD_COLOR_PRESETS.size();
                if (auto* g = static_cast<bool*>(g_object_get_data(G_OBJECT(btnPtr), "sersif-custom-guard"))) {
                    *g = true;
                    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btnPtr), isCustom);
                    *g = false;
                }
            }),
            customColorBtn, GConnectFlags(0));

    struct CustomColorCtx {
        const PageTypeSelectionPopover* self;
        GtkWindow* parentWin;
        GtkWidget* thumbBin;
        GtkWidget* checkBadge;
        bool* guard;
    };
    g_signal_connect_data(
            customColorBtn, "clicked",
            G_CALLBACK((+[](GtkButton* btn, gpointer ctxPtr) {
                auto* ctx = static_cast<CustomColorCtx*>(ctxPtr);
                if (*(ctx->guard)) {
                    return;
                }
                auto* self = const_cast<PageTypeSelectionPopover*>(ctx->self);
                GtkWidget* dlg = gtk_color_chooser_dialog_new("Couleur du tableau", ctx->parentWin);
                GdkRGBA initial = Util::rgb_to_GdkRGBA(
                        boardColorFromSelection(self->selectedBoardIndex, self->customBoardColor));
                gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(dlg), &initial);
                const int resp = gtk_dialog_run(GTK_DIALOG(dlg));
                if (resp == GTK_RESPONSE_OK) {
                    GdkRGBA rgba{};
                    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(dlg), &rgba);
                    self->customBoardColor = Util::GdkRGBA_to_rgb(rgba);
                    GList* ch = gtk_container_get_children(GTK_CONTAINER(ctx->thumbBin));
                    for (GList* it = ch; it != nullptr; it = it->next) {
                        gtk_widget_destroy(GTK_WIDGET(it->data));
                    }
                    g_list_free(ch);
                    GtkWidget* freshThumb = createBoardThumbnailImage(self->customBoardColor, true, 32, 20);
                    gtk_box_append(GTK_BOX(ctx->thumbBin), freshThumb);
                    gtk_widget_show(freshThumb);
                    g_action_change_state(G_ACTION(self->boardColorAction.get()),
                                          g_variant_new_int32(static_cast<gint>(BOARD_COLOR_PRESETS.size())));
                    gtk_widget_set_visible(ctx->checkBadge, true);
                } else {
                    const bool isCustom =
                            static_cast<size_t>(self->selectedBoardIndex) >= BOARD_COLOR_PRESETS.size();
                    *(ctx->guard) = true;
                    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), isCustom);
                    *(ctx->guard) = false;
                }
                gtk_widget_destroy(dlg);
            })),
            new CustomColorCtx{this, GTK_WINDOW(modal), customThumbBin, customCheck, customGuard},
            +[](gpointer d, GClosure*) { delete static_cast<CustomColorCtx*>(d); }, GConnectFlags(0));

    gtk_box_append(GTK_BOX(colorHdrRow), customColorBtn);
    gtk_box_append(GTK_BOX(colorSection), boardGrid);
    gtk_box_append(GTK_BOX(genBox), colorSection);

    // Row 3: Trame & Papier header + "Voir les 19 réglures ➔" + 6x2 preview cards
    GtkWidget* paperSection = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    GtkWidget* paperHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* paperLbl = createModalSectionLabel("⊞", "Trame & Papier");
    gtk_widget_set_hexpand(paperLbl, true);
    gtk_box_append(GTK_BOX(paperHdrRow), paperLbl);
    GtkWidget* allGridBtn = gtk_button_new_with_label("Toutes les réglures (19) ➔");
    gtk_widget_add_css_class(allGridBtn, "sersif-modal-cfg-btn");
    g_signal_connect_swapped(allGridBtn, "clicked", G_CALLBACK(gtk_toggle_button_set_active), navButtons[1]);
    gtk_box_append(GTK_BOX(paperHdrRow), allGridBtn);
    gtk_box_append(GTK_BOX(paperSection), paperHdrRow);

    gtk_box_append(GTK_BOX(paperSection),
                   createPaperGridSubset(types->getPageTypes(), 12, prefPageType, PAGE_TYPES_PER_ROW, 82, 50));
    gtk_box_append(GTK_BOX(genBox), paperSection);

    // Row 4: En-tête & Filigrane Switch + Configurer pills
    GtkWidget* togglesRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

    auto buildFeatureCard = [&](const char* ico, const char* titleTxt, int currentStyle, GSimpleAction* act,
                                GtkWidget* targetNavBtn) {
        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_add_css_class(card, "sersif-modal-card");
        gtk_widget_set_hexpand(card, true);

        GtkWidget* lblBox = createModalSectionLabel(ico, titleTxt);
        gtk_widget_set_hexpand(lblBox, true);
        gtk_box_append(GTK_BOX(card), lblBox);

        GtkWidget* sw = gtk_switch_new();
        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
        gtk_switch_set_active(GTK_SWITCH(sw), currentStyle > 0);

        auto* swFlag = new bool(false);
        g_object_set_data_full(G_OBJECT(sw), "sersif-sw-guard", swFlag,
                               +[](gpointer p) { delete static_cast<bool*>(p); });

        struct SwData {
            GSimpleAction* action;
            bool* guard;
        };
        g_signal_connect_data(
                sw, "notify::active",
                G_CALLBACK(+[](GObject* s, GParamSpec*, gpointer d) {
                    auto* sd = static_cast<SwData*>(d);
                    if (*(sd->guard)) {
                        return;
                    }
                    const gboolean active = gtk_switch_get_active(GTK_SWITCH(s));
                    g_action_change_state(G_ACTION(sd->action), g_variant_new_int32(active ? 1 : 0));
                }),
                new SwData{act, swFlag},
                +[](gpointer d, GClosure*) { delete static_cast<SwData*>(d); }, GConnectFlags(0));

        g_signal_connect_object(
                act, "notify::state",
                G_CALLBACK(+[](GObject* a, GParamSpec*, gpointer swPtr) {
                    xoj::util::GVariantSPtr st(g_action_get_state(G_ACTION(a)), xoj::util::adopt);
                    const int val = g_variant_get_int32(st.get());
                    if (auto* guard = static_cast<bool*>(g_object_get_data(G_OBJECT(swPtr), "sersif-sw-guard"))) {
                        *guard = true;
                        gtk_switch_set_active(GTK_SWITCH(swPtr), val > 0);
                        *guard = false;
                    }
                }),
                sw, GConnectFlags(0));

        GtkWidget* cfgBtn = gtk_button_new_with_label("✎ Configurer");
        gtk_widget_add_css_class(cfgBtn, "sersif-modal-cfg-btn");
        g_signal_connect_swapped(cfgBtn, "clicked", G_CALLBACK(gtk_toggle_button_set_active), targetNavBtn);

        gtk_box_append(GTK_BOX(card), sw);
        gtk_box_append(GTK_BOX(card), cfgBtn);
        return card;
    };

    gtk_box_append(GTK_BOX(togglesRow),
                   buildFeatureCard("📄", "En-tête / Pied de page", selectedHeaderStyle, headerStyleAction.get(),
                                    navButtons[2]));
    gtk_box_append(GTK_BOX(togglesRow),
                   buildFeatureCard("💧", "Filigrane (Watermark)", selectedWmStyle, wmStyleAction.get(),
                                    navButtons[3]));
    gtk_box_append(GTK_BOX(genBox), togglesRow);

    gtk_stack_add_named(GTK_STACK(stack), genBox, "general");

    // =========================================================================
    // TAB 1: TRAME & PAPIER (Full 19 classroom ruling styles)
    // =========================================================================
    GtkWidget* gridPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(gridPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(gridPage),
                   createModalSectionLabel("⊞", "Tous les modèles de papier & réglures scolaires"));
    GtkWidget* gridHint = gtk_label_new(
            "Lignées prima/lycée, marges droite (Arabe) et gauche, cahier Seyès, papier millimétré, points, isométrie…");
    gtk_widget_set_halign(gridHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(gridHint, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(gridPage), gridHint);

    GtkWidget* gridScroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(gridScroll, true);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(gridScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(gridScroll),
                                  createPaperGridSubset(types->getPageTypes(), 0, prefPageType, 5, 92, 60));
    gtk_box_append(GTK_BOX(gridPage), gridScroll);
    gtk_stack_add_named(GTK_STACK(stack), gridPage, "grid");

    // =========================================================================
    // TAB 2: EN-TÊTE & PIED DE PAGE (9 Full-Page Miniature Previews!)
    // =========================================================================
    auto* sp = control->getGladeSearchPath();
    GtkWidget* hdrPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(hdrPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(hdrPage),
                   createModalSectionLabel("▤", "Modèles d'En-tête — Aperçu réel sur la page"));
    GtkWidget* hdrHint = gtk_label_new(
            "Visualisez exactement comment chaque en-tête s'affiche en haut de votre feuille de cours.");
    gtk_widget_set_halign(hdrHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(hdrHint, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(hdrPage), hdrHint);

    GtkWidget* hdrScroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(hdrScroll, true);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(hdrScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget* hdrGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(hdrGrid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(hdrGrid), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(hdrGrid), true);

    const char* hdrNames[9] = {"Aucun en-tête", "1. Officiel Pills", "2. Ligne Pro",      "3. Bandeau Émeraude",
                               "4. Discret Coin", "5. Série / TD",    "6. Double Cartouche", "7. Bilingue Arabe",
                               "8. Double Filet"};
    const char* hdrDescs[9] = {"Feuille vierge", "Ampoule + Contacts", "Minimaliste épuré", "Bannière émeraude",
                               "Compact + Contacts", "Cadre Bordeau",  "Logo + Contacts",    "Arabe RTL + Contacts",
                               "Classique Lisible"};
    for (int i = 0; i <= 8; ++i) {
        GtkWidget* card =
                createBrandingPageCard(sp, false, hdrNames[i], hdrDescs[i], i, prefHdr.c_str());
        gtk_grid_attach(GTK_GRID(hdrGrid), card, i % 3, i / 3, 1, 1);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(hdrScroll), hdrGrid);
    gtk_box_append(GTK_BOX(hdrPage), hdrScroll);
    gtk_stack_add_named(GTK_STACK(stack), hdrPage, "header");

    // =========================================================================
    // TAB 3: FILIGRANE / WATERMARK (9 Full-Page Miniature Previews!)
    // =========================================================================
    GtkWidget* wmPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(wmPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(wmPage),
                   createModalSectionLabel("💧", "Filigranes (Watermark) — Aperçu réel sur la page"));
    GtkWidget* wmHint = gtk_label_new(
            "Visualisez l'emplacement réel de chaque filigrane sur votre page avant de l'appliquer.");
    gtk_widget_set_halign(wmHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(wmHint, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(wmPage), wmHint);

    GtkWidget* wmScroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(wmScroll, true);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(wmScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget* wmGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(wmGrid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(wmGrid), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(wmGrid), true);

    const char* wmNames[9] = {"Sans filigrane", "1. Centre 26°",  "2. Mosaïque",      "3. Marge Droite",
                              "4. Sceau Coin",  "5. Logo Pur",    "6. Double Bande",  "7. Pied de Page",
                              "8. Cadre Or"};
    const char* wmDescs[9] = {"Libre de marque", "Diagonal doux",  "Anti-copie x9",    "Bordure verticale",
                              "Cachet bas-droit","Emblème centré", "Lignes dorées",    "Mention bas",
                              "Bordure + Logo"};
    for (int i = 0; i <= 8; ++i) {
        GtkWidget* card =
                createBrandingPageCard(sp, true, wmNames[i], wmDescs[i], i, prefWm.c_str());
        gtk_grid_attach(GTK_GRID(wmGrid), card, i % 3, i / 3, 1, 1);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(wmScroll), wmGrid);
    gtk_box_append(GTK_BOX(wmPage), wmScroll);
    gtk_stack_add_named(GTK_STACK(stack), wmPage, "watermark");

    // =========================================================================
    // TAB 4: ARRIÈRE-PLAN SPÉCIAL
    // =========================================================================
    GtkWidget* bgPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(bgPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(bgPage), createModalSectionLabel("🖼", "Arrière-plan spécial & Import"));
    GtkWidget* bgHint = gtk_label_new(
            "Importez un sujet PDF, une image d'exercice ou dupliquez exactement la mise en page actuelle.");
    gtk_widget_set_halign(bgHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(bgHint, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(bgPage), bgHint);

    GtkWidget* specialCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    auto makeSpecialBtn = [&](const char* title, size_t idx) {
        GtkWidget* btn = gtk_toggle_button_new_with_label(title);
        gtk_widget_add_css_class(btn, "sersif-modal-special-row");
        gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), prefPageType.c_str());
        gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), xoj::util::makeGVariantSPtr(idx).get());
        xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));
        return btn;
    };
    gtk_box_append(GTK_BOX(specialCol), makeSpecialBtn("📋  Copier l'arrière-plan de la page actuelle", npos));
    size_t spIdx = types->getPageTypes().size();
    for (const auto& pageInfo: types->getSpecialPageTypes()) {
        gtk_box_append(GTK_BOX(specialCol), makeSpecialBtn(("📎  " + pageInfo->name).c_str(), spIdx++));
    }
    gtk_box_append(GTK_BOX(bgPage), specialCol);
    gtk_stack_add_named(GTK_STACK(stack), bgPage, "bg");

    // =========================================================================
    // 3. FOOTER BAR
    // =========================================================================
    GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(footer, "sersifModalFooter");

    GtkWidget* applyToLbl = gtk_label_new("Appliquer à");
    gtk_widget_add_css_class(applyToLbl, "sersif-pop-inline-lbl");
    gtk_box_append(GTK_BOX(footer), applyToLbl);

    GtkWidget* applyScopeCombo = gtk_combo_box_text_new();
    gtk_widget_add_css_class(applyScopeCombo, "sersif-combo");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(applyScopeCombo), "current", "Page actuelle");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(applyScopeCombo), "all", "Toutes les pages");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(applyScopeCombo), "future", "Nouvelles pages uniquement");
    gtk_combo_box_set_active(GTK_COMBO_BOX(applyScopeCombo), 0);
    gtk_box_append(GTK_BOX(footer), applyScopeCombo);

    GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, true);
    gtk_box_append(GTK_BOX(footer), spacer);

    GtkWidget* cancelBtn = gtk_button_new_with_label("✕  Annuler");
    gtk_widget_add_css_class(cancelBtn, "sersif-modal-btn-cancel");
    g_signal_connect_swapped(cancelBtn, "clicked", G_CALLBACK(gtk_widget_destroy), modal);
    gtk_box_append(GTK_BOX(footer), cancelBtn);

    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(navButtons[0]), TRUE);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "general");

    GtkWidget* applyBtn = gtk_button_new_with_label("✓  Appliquer");
    gtk_widget_add_css_class(applyBtn, "sersif-pop-btn-primary");

    struct ApplyCtx {
        const PageTypeSelectionPopover* self;
        GtkComboBox* scopeCombo;
        GtkWidget* modalWin;
    };
    g_signal_connect_data(
            applyBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) {
                auto* ctx = static_cast<ApplyCtx*>(data);
                auto* self = ctx->self;
                const int scope = gtk_combo_box_get_active(ctx->scopeCombo);
                const size_t curPageIdx = self->control->getCurrentPageNo();
                const PageRef currentPage = self->control->getCurrentPage();
                Color boardColor = boardColorFromSelection(self->selectedBoardIndex, self->customBoardColor);
                const auto selectedPTCopy = self->selectedPT;
                const auto selectedSizeCopy = self->selectedPageSize;
                const int hdrStyle = self->selectedHeaderStyle;
                const int wmStyle = self->selectedWmStyle;
                gtk_widget_destroy(ctx->modalWin);

                if (scope == 1) {
                    PageType pt = selectedPTCopy.value_or(currentPage ? currentPage->getBackgroundType() :
                                                                        PageType(PageTypeFormat::Plain));
                    self->controller->applyBackgroundToAllPages(pt);
                    if (!pt.isSpecial()) {
                        PaperSize fallbackSize =
                                currentPage ? PaperSize(currentPage->getWidth(), currentPage->getHeight()) :
                                              PaperSize(self->settings->getPageTemplateSettings());
                        self->controller->applyPageSizeToAllPages(selectedSizeCopy.value_or(fallbackSize));
                    }
                    self->controller->applyBoardColorToAllPages(boardColor);
                    self->controller->applySersifBrandingToAllPages(hdrStyle, wmStyle);
                } else if (scope == 2) {
                    self->controller->setPageTypeForNewPages(selectedPTCopy);
                    self->controller->setPaperSizeForNewPages(selectedSizeCopy);
                    self->controller->setBoardColorForNewPages(boardColor);
                    self->controller->setHeaderStyleForNewPages(hdrStyle);
                    self->controller->setWmStyleForNewPages(wmStyle);
                } else {
                    if (selectedPTCopy) {
                        self->controller->changeCurrentPageBackground(selectedPTCopy.value());
                    }
                    if (selectedSizeCopy && (!selectedPTCopy.has_value() || !selectedPTCopy->isSpecial())) {
                        self->controller->changeCurrentPageSize(selectedSizeCopy.value());
                    }
                    self->controller->applyBoardColorToPage(curPageIdx, boardColor);
                    self->controller->applySersifBrandingToPage(curPageIdx, hdrStyle, wmStyle);
                }
            }),
            new ApplyCtx{this, GTK_COMBO_BOX(applyScopeCombo), modal},
            +[](gpointer d, GClosure*) { delete static_cast<ApplyCtx*>(d); }, GConnectFlags(0));

    gtk_box_append(GTK_BOX(footer), applyBtn);
    gtk_box_append(GTK_BOX(outer), footer);

    gtk_widget_show_all(modal);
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
    self->controller->setBoardColorForNewPages(
            boardColorFromSelection(self->selectedBoardIndex, self->customBoardColor));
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

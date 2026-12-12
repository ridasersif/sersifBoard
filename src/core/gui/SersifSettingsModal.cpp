#include "SersifSettingsModal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdkkeysyms.h>

#include "config-features.h"

#ifdef ENABLE_AUDIO
#include "audio/DeviceInfo.h"
#include "control/AudioController.h"
#endif

#include "control/Control.h"
#include "control/ToolHandler.h"
#include "control/actions/ActionDatabase.h"
#include "control/settings/Settings.h"
#include "control/settings/SettingsEnums.h"
#include "control/tools/StrokeStabilizerEnum.h"
#include "extensions/MarketplaceClient.h"
#include "filesystem.h"
#include "gui/GladeSearchpath.h"
#include "gui/Layout.h"
#include "gui/MainWindow.h"
#include "gui/BoardView.h"
#include "gui/SersifCursor.h"
#include "gui/dialog/LanguageConfigGui.h"
#include "gui/dialog/LatexSettingsPanel.h"
#include "gui/dialog/SettingsDialogPaletteTab.h"
#include "gui/dialog/SrbOpenDlg.h"
#include "gui/inputdevices/HandRecognition.h"
#include "gui/sidebar/ExtensionsSidebarPage.h"
#include "gui/sidebar/Sidebar.h"
#include "gui/toolbarMenubar/ToolMenuHandler.h"
#include "gui/toolbarMenubar/ToolbarToolsCatalog.h"
#include "gui/toolbarMenubar/icon/ColorIcon.h"
#include "gui/widgets/ZoomCallib.h"
#include "util/Color.h"
#include "util/GtkUtil.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/raii/CStringWrapper.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"
#include "util/safe_casts.h"
#include "util/utf8_view.h"

namespace {
struct ThemeSpec {
    const char* id;
    const char* title;
    const char* badge;
    Color bg;
    Color headerBg;
    Color surface;
    Color surfaceAlt;
    Color pillWell;
    Color border;
    Color text;
    Color mutedText;
    Color accent;
    Color activeToolBg;
    Color activeToolBorder;
    Color activeRingOuter;
    Color activeRingInner;
    Color badgeBg;
    Color canvasSurroundBg;
    bool lightUi;
};

constexpr std::array<ThemeSpec, 6> SERSIF_THEMES = {{
        {"eclipse", N_("Éclipse (Dark Pro)"), N_("Dark Pro"), Color{0x141C29U}, Color{0x151F2BU}, Color{0x182231U},
         Color{0x111824U}, Color{0x0F1622U}, Color{0x2A374BU}, Color{0xF1F5F9U}, Color{0x94A3B8U}, Color{0x0189F9U},
         Color{0x0082FEU}, Color{0x38BDF8U}, Color{0xFFFFFFU}, Color{0x0189F9U}, Color{0x0E8BF4U}, Color{0x141C29U},
         false},
        {"light", N_("Clair Pro (Light)"), N_("Light"), Color{0xF5F8FDU}, Color{0xFAFBFDU}, Color{0xFFFFFFU},
         Color{0xEEF4FBU}, Color{0xE8F0FAU}, Color{0xD3DFECU}, Color{0x1E293BU}, Color{0x64748BU}, Color{0x038AFFU},
         Color{0xD7EEFEU}, Color{0x038AFFU}, Color{0x038AFFU}, Color{0xFFFFFFU}, Color{0x038AFFU}, Color{0xEEF4FBU},
         true},
        {"ocean", N_("Océan (Blue)"), N_("Blue"), Color{0x023F6BU}, Color{0x024570U}, Color{0x044C7AU},
         Color{0x01355AU}, Color{0x013152U}, Color{0x1B6799U}, Color{0xF8FAFCU}, Color{0xBAE6FDU}, Color{0x0098F8U},
         Color{0x008EFEU}, Color{0x56C2FFU}, Color{0xFFFFFFU}, Color{0x0098F8U}, Color{0x0F8BD3U}, Color{0x02375EU},
         false},
        {"forest", N_("Forêt (Green)"), N_("Green"), Color{0x003A21U}, Color{0x034D2AU}, Color{0x064E2DU},
         Color{0x02321CU}, Color{0x012B18U}, Color{0x186B45U}, Color{0xF0FDF4U}, Color{0xA7F3D0U}, Color{0x04AF49U},
         Color{0x08BC58U}, Color{0x34D399U}, Color{0xFFFFFFU}, Color{0x04AF49U}, Color{0x10B954U}, Color{0x02321CU},
         false},
        {"sand", N_("Sable (Warm)"), N_("Warm"), Color{0xFAF0E4U}, Color{0xFDF3E9U}, Color{0xFFF7EEU},
         Color{0xF4E7D7U}, Color{0xEFE0CEU}, Color{0xDCC5ACU}, Color{0x3B2412U}, Color{0x7C5E44U}, Color{0xA1642DU},
         Color{0xF5D6ACU}, Color{0xA1642DU}, Color{0x78350FU}, Color{0xFFFFFFU}, Color{0xA1642DU}, Color{0xF4E7D7U},
         true},
        {"lavender", N_("Lavande (Purple)"), N_("Purple"), Color{0xEDE5FDU}, Color{0xEEE4FCU}, Color{0xF5EEFFU},
         Color{0xE4D7FBU}, Color{0xDFCFF9U}, Color{0xC7B1EEU}, Color{0x2E1A47U}, Color{0x6D5494U}, Color{0x7856E0U},
         Color{0xD8B4FEU}, Color{0x7856E0U}, Color{0x5B21B6U}, Color{0xFFFFFFU}, Color{0x7856E0U}, Color{0xE5D9FBU},
         true},
}};

std::string normalizeSersifThemeId(const std::string& rawId) {
    for (const auto& t: SERSIF_THEMES) {
        if (rawId == t.id) {
            return t.id;
        }
    }
    return "eclipse";
}

bool isLightSersifTheme(const std::string& themeId) {
    return themeId == "light" || themeId == "sand" || themeId == "lavender";
}

void applyModalThemeClass(GtkWidget* w, const std::string& rawId) {
    if (!w) {
        return;
    }
    const std::string tId = normalizeSersifThemeId(rawId);
    GtkStyleContext* sctx = gtk_widget_get_style_context(w);
    for (const char* cls: {"sersif-theme-eclipse", "sersif-theme-light", "sersif-theme-ocean", "sersif-theme-forest",
                           "sersif-theme-sand", "sersif-theme-lavender", "sersif-theme-dark", "sersif-is-dark",
                           "sersif-is-light"}) {
        gtk_style_context_remove_class(sctx, cls);
    }
    gtk_style_context_add_class(sctx, ("sersif-theme-" + tId).c_str());
    gtk_style_context_add_class(sctx, isLightSersifTheme(tId) ? "sersif-is-light" : "sersif-is-dark");
}

void appendRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r) {
    const double rad = std::min(r, std::min(w, h) * 0.5);
    constexpr double deg = 0.017453292519943295;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -90.0 * deg, 0.0 * deg);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0 * deg, 90.0 * deg);
    cairo_arc(cr, x + rad, y + h - rad, rad, 90.0 * deg, 180.0 * deg);
    cairo_arc(cr, x + rad, y + rad, rad, 180.0 * deg, 270.0 * deg);
    cairo_close_path(cr);
}

GtkWidget* createThemePreviewImage(const ThemeSpec& t, int w = 156, int h = 80) {
    constexpr int SCALE = 2;
    srb::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     srb::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);

    // Canvas surround / window background
    Util::cairo_set_source_rgbi(cr.get(), t.canvasSurroundBg);
    cairo_rectangle(cr.get(), 0.0, 0.0, w, h);
    cairo_fill(cr.get());

    // HeaderBar
    Util::cairo_set_source_rgbi(cr.get(), t.headerBg);
    cairo_rectangle(cr.get(), 0.0, 0.0, w, 14.0);
    cairo_fill(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.8);
    cairo_move_to(cr.get(), 0.0, 14.0);
    cairo_line_to(cr.get(), w, 14.0);
    cairo_stroke(cr.get());

    // 'S' badge in HeaderBar
    appendRoundedRect(cr.get(), 5.0, 3.0, 8.0, 8.0, 2.0);
    Util::cairo_set_source_rgbi(cr.get(), t.badgeBg);
    cairo_fill(cr.get());
    cairo_save(cr.get());
    cairo_select_font_face(cr.get(), "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr.get(), 6.0);
    cairo_text_extents_t te{};
    cairo_text_extents(cr.get(), "S", &te);
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_move_to(cr.get(), 9.0 - (te.width * 0.5 + te.x_bearing), 7.0 - (te.height * 0.5 + te.y_bearing));
    cairo_show_text(cr.get(), "S");
    cairo_restore(cr.get());

    // Title & menu hints in HeaderBar
    appendRoundedRect(cr.get(), 16.0, 5.4, 15.0, 3.2, 1.4);
    Util::cairo_set_source_rgbi(cr.get(), t.text, 0.80);
    cairo_fill(cr.get());
    for (int m = 0; m < 4; ++m) {
        appendRoundedRect(cr.get(), 35.0 + m * 8.0, 5.8, 5.5, 2.4, 1.0);
        Util::cairo_set_source_rgbi(cr.get(), t.mutedText, 0.65);
        cairo_fill(cr.get());
    }
    for (int q = 0; q < 3; ++q) {
        cairo_arc(cr.get(), 74.0 + q * 6.5, 7.0, 1.6, 0.0, 6.28318);
        Util::cairo_set_source_rgbi(cr.get(), t.mutedText, 0.70);
        cairo_fill(cr.get());
    }

    // Export PDF accent button
    appendRoundedRect(cr.get(), w - 27.0, 3.0, 22.0, 8.0, 2.5);
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_fill(cr.get());
    appendRoundedRect(cr.get(), w - 22.5, 6.2, 13.0, 1.6, 0.8);
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.92);
    cairo_fill(cr.get());

    // Toolbar2 surface
    appendRoundedRect(cr.get(), 4.0, 16.0, w - 8.0, 13.0, 3.0);
    Util::cairo_set_source_rgbi(cr.get(), t.surface);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.75);
    cairo_stroke(cr.get());

    // Writing tool pill well + active pen pill
    appendRoundedRect(cr.get(), 7.0, 18.0, 38.0, 9.0, 4.5);
    Util::cairo_set_source_rgbi(cr.get(), t.pillWell);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.65);
    cairo_stroke(cr.get());

    appendRoundedRect(cr.get(), 8.5, 19.0, 11.0, 7.0, 2.5);
    Util::cairo_set_source_rgbi(cr.get(), t.activeToolBg);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.activeToolBorder);
    cairo_set_line_width(cr.get(), 0.8);
    cairo_stroke(cr.get());

    // Active pen nib glyph
    cairo_set_source_rgb(cr.get(), 0.98, 0.80, 0.08);
    cairo_set_line_width(cr.get(), 1.5);
    cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr.get(), 12.2, 24.0);
    cairo_line_to(cr.get(), 15.8, 20.8);
    cairo_stroke(cr.get());

    // Adjacent tool indicators (eraser, highlighter, laser)
    const double toolDots[3][3] = {{0.96, 0.45, 0.71}, {0.98, 0.80, 0.08}, {0.94, 0.27, 0.27}};
    for (int i = 0; i < 3; ++i) {
        cairo_set_source_rgb(cr.get(), toolDots[i][0], toolDots[i][1], toolDots[i][2]);
        cairo_arc(cr.get(), 24.5 + i * 7.5, 22.5, 1.9, 0.0, 6.28318);
        cairo_fill(cr.get());
    }

    // Middle tool strip
    for (int m = 0; m < 4; ++m) {
        appendRoundedRect(cr.get(), 49.0 + m * 6.5, 21.0, 4.2, 3.0, 1.0);
        Util::cairo_set_source_rgbi(cr.get(), t.mutedText, 0.72);
        cairo_fill(cr.get());
    }

    // Color palette pill well
    appendRoundedRect(cr.get(), 77.0, 18.0, 72.0, 9.0, 4.5);
    Util::cairo_set_source_rgbi(cr.get(), t.pillWell);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.65);
    cairo_stroke(cr.get());

    const double dotCols[6][3] = {
            {0.07, 0.09, 0.15}, {1.00, 1.00, 1.00}, {0.05, 0.65, 0.91},
            {0.13, 0.77, 0.37}, {0.98, 0.75, 0.14}, {0.94, 0.27, 0.27},
    };
    for (int d = 0; d < 6; ++d) {
        const double cx = 84.5 + d * 9.5;
        const double cy = 22.5;
        if (d == 2) {
            cairo_arc(cr.get(), cx, cy, 3.5, 0.0, 6.28318);
            Util::cairo_set_source_rgbi(cr.get(), t.activeRingOuter);
            cairo_set_line_width(cr.get(), 1.2);
            cairo_stroke(cr.get());

            cairo_arc(cr.get(), cx, cy, 2.7, 0.0, 6.28318);
            Util::cairo_set_source_rgbi(cr.get(), t.activeRingInner);
            cairo_set_line_width(cr.get(), 0.9);
            cairo_stroke(cr.get());
        }
        cairo_set_source_rgb(cr.get(), dotCols[d][0], dotCols[d][1], dotCols[d][2]);
        cairo_arc(cr.get(), cx, cy, 2.2, 0.0, 6.28318);
        cairo_fill(cr.get());
    }

    // Rainbow color-wheel dot at end of palette
    {
        const double wx = 141.5;
        const double wy = 22.5;
        const double segCols[4][3] = {{0.94, 0.27, 0.27}, {0.98, 0.80, 0.08}, {0.13, 0.77, 0.37}, {0.23, 0.51, 0.96}};
        for (int s = 0; s < 4; ++s) {
            cairo_move_to(cr.get(), wx, wy);
            cairo_arc(cr.get(), wx, wy, 2.3, s * 1.5708, (s + 1) * 1.5708);
            cairo_close_path(cr.get());
            cairo_set_source_rgb(cr.get(), segCols[s][0], segCols[s][1], segCols[s][2]);
            cairo_fill(cr.get());
        }
    }

    // Activity strip + Sidebar
    appendRoundedRect(cr.get(), 4.0, 32.0, 7.0, 34.0, 2.0);
    Util::cairo_set_source_rgbi(cr.get(), t.surfaceAlt);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.65);
    cairo_stroke(cr.get());

    appendRoundedRect(cr.get(), 5.3, 34.5, 4.4, 5.0, 1.2);
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_fill(cr.get());

    appendRoundedRect(cr.get(), 12.5, 32.0, 20.5, 34.0, 2.0);
    Util::cairo_set_source_rgbi(cr.get(), t.surfaceAlt);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.65);
    cairo_stroke(cr.get());

    // Sidebar page thumbnails
    appendRoundedRect(cr.get(), 15.5, 35.0, 14.5, 11.0, 1.2);
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_stroke(cr.get());

    appendRoundedRect(cr.get(), 15.5, 49.0, 14.5, 11.0, 1.2);
    cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.90);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.7);
    cairo_stroke(cr.get());

    // Canvas page shadow + white sheet
    appendRoundedRect(cr.get(), 38.5, 33.5, w - 43.0, 34.0, 2.0);
    cairo_set_source_rgba(cr.get(), 0.0, 0.0, 0.0, t.lightUi ? 0.10 : 0.28);
    cairo_fill(cr.get());

    appendRoundedRect(cr.get(), 37.0, 32.0, w - 43.0, 34.0, 2.0);
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.75);
    cairo_stroke(cr.get());

    // Canvas stroke sample in theme accent
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_set_line_width(cr.get(), 1.6);
    cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr.get(), 48.0, 50.0);
    cairo_curve_to(cr.get(), 68.0, 38.0, 88.0, 60.0, 116.0, 44.0);
    cairo_stroke(cr.get());

    Util::cairo_set_source_rgbi(cr.get(), t.mutedText, 0.35);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_move_to(cr.get(), 48.0, 57.0);
    cairo_line_to(cr.get(), 96.0, 57.0);
    cairo_stroke(cr.get());

    // Bottom Bar
    appendRoundedRect(cr.get(), 4.0, h - 11.0, w - 8.0, 8.0, 2.5);
    Util::cairo_set_source_rgbi(cr.get(), t.surfaceAlt);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.65);
    cairo_stroke(cr.get());

    appendRoundedRect(cr.get(), 7.0, h - 9.0, 16.0, 4.0, 1.4);
    Util::cairo_set_source_rgbi(cr.get(), t.surface);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 0.6);
    cairo_stroke(cr.get());

    for (int b = 0; b < 3; ++b) {
        cairo_arc(cr.get(), 30.0 + b * 6.5, h - 7.0, 1.3, 0.0, 6.28318);
        Util::cairo_set_source_rgbi(cr.get(), t.mutedText, 0.70);
        cairo_fill(cr.get());
    }

    // Bottom Bar zoom slider
    appendRoundedRect(cr.get(), w - 34.0, h - 7.8, 23.0, 1.6, 0.8);
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_fill(cr.get());
    appendRoundedRect(cr.get(), w - 34.0, h - 7.8, 13.0, 1.6, 0.8);
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_fill(cr.get());
    cairo_arc(cr.get(), w - 21.0, h - 7.0, 2.0, 0.0, 6.28318);
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_set_line_width(cr.get(), 0.85);
    cairo_stroke(cr.get());

    // Outer frame border
    Util::cairo_set_source_rgbi(cr.get(), t.border);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_rectangle(cr.get(), 0.5, 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

void setDirXAlign(GtkWidget* lbl) {
    if (!lbl) {
        return;
    }
    gtk_label_set_xalign(GTK_LABEL(lbl), gtk_widget_get_direction(lbl) == GTK_TEXT_DIR_RTL ? 1.0f : 0.0f);
}

GtkWidget* makeSecLbl(const char* title) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    setDirXAlign(lbl);
    gtk_widget_add_css_class(lbl, "sersif-modal-sec-lbl");
    gtk_box_append(GTK_BOX(row), lbl);
    return row;
}

GtkWidget* makeCardTitle(const char* title) {
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    setDirXAlign(lbl);
    gtk_widget_add_css_class(lbl, "sersif-pop-inline-lbl");
    return lbl;
}

GtkWidget* makeSubHint(const char* hint) {
    GtkWidget* sub = gtk_label_new(hint);
    gtk_widget_set_halign(sub, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(sub), TRUE);
    setDirXAlign(sub);
    gtk_widget_add_css_class(sub, "sersif-pen-sub");
    return sub;
}

GtkWidget* makeSwitchRow(const char* title, const char* hint, bool initialVal, std::function<void(bool)> onToggle,
                         GtkWidget** outSwitch = nullptr) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* textCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(textCol, TRUE);

    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    setDirXAlign(lbl);
    gtk_widget_add_css_class(lbl, "sersif-pop-inline-lbl");
    gtk_box_append(GTK_BOX(textCol), lbl);

    if (hint && hint[0] != '\0') {
        gtk_box_append(GTK_BOX(textCol), makeSubHint(hint));
    }

    GtkWidget* sw = gtk_switch_new();
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    gtk_switch_set_active(GTK_SWITCH(sw), initialVal ? TRUE : FALSE);
    if (outSwitch) {
        *outSwitch = sw;
    }
    if (onToggle) {
        using FnPtr = std::function<void(bool)>;
        auto* fnCopy = new FnPtr(std::move(onToggle));
        g_signal_connect_data(
                sw, "notify::active",
                G_CALLBACK(+[](GObject* s, GParamSpec*, gpointer d) {
                    if (auto* cb = static_cast<FnPtr*>(d); cb && *cb) {
                        (*cb)(gtk_switch_get_active(GTK_SWITCH(s)) == TRUE);
                    }
                }),
                fnCopy, +[](gpointer d, GClosure*) { delete static_cast<FnPtr*>(d); }, GConnectFlags(0));
    }

    gtk_box_append(GTK_BOX(row), textCol);
    gtk_box_append(GTK_BOX(row), sw);
    return row;
}

GtkWidget* makeLabeledRow(const char* title, GtkWidget* controlWidget) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_hexpand(lbl, TRUE);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    setDirXAlign(lbl);
    gtk_widget_add_css_class(lbl, "sersif-pop-inline-lbl");
    gtk_widget_set_valign(controlWidget, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), lbl);
    gtk_box_append(GTK_BOX(row), controlWidget);
    return row;
}

GtkWidget* makeShortcutRow(const char* keys, const char* desc) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(row, "sersif-shortcut-row");
    GtkWidget* lbl = gtk_label_new(desc);
    gtk_widget_set_hexpand(lbl, TRUE);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    setDirXAlign(lbl);
    gtk_widget_add_css_class(lbl, "sersif-pop-inline-lbl");
    GtkWidget* k = gtk_label_new(keys);
    gtk_widget_set_valign(k, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(k, "sersif-shortcut-key");
    gtk_box_append(GTK_BOX(row), lbl);
    gtk_box_append(GTK_BOX(row), k);
    return row;
}

struct SettingsSnapshot {
    Color selectionColor{};
    bool verticalSpace = false;
    int verticalSpaceAmountAbove = 0;
    int verticalSpaceAmountBelow = 0;
    bool horizontalSpace = false;
    int horizontalSpaceAmountRight = 0;
    int horizontalSpaceAmountLeft = 0;
    bool unlimitedScrolling = false;
    StylusCursorType stylusCursorType = STYLUS_CURSOR_DOT;
    bool highlightPosition = false;
    SidebarNumberingStyle sidebarStyle = SidebarNumberingStyle::DEFAULT;
    std::optional<fs::path> colorPaletteSetting;
    RecolorParameters recolorParameters{};
    std::string marketplaceCatalogUrl;
};

struct ToolRowEntry {
    std::string id;
    std::string categoryId;
    GtkWidget* rowWidget = nullptr;
    GtkWidget* statusLabel = nullptr;
    GtkWidget* switchWidget = nullptr;
    bool visibleOnToolbar = false;
};

struct ToolGroupSection {
    std::string categoryId;
    GtkWidget* headerWidget = nullptr;
    std::vector<size_t> toolIndices;
};

struct SearchableWidgetEntry {
    std::string categoryId;
    std::string searchBlob;
    GtkWidget* widget = nullptr;
};

struct CategoryPageMeta {
    std::string id;
    GtkWidget* pageWidget = nullptr;
    GtkWidget* searchCatHeader = nullptr;
    GtkWidget* navButton = nullptr;
    std::vector<GtkWidget*> browseOnlyWidgets;
};

enum class ToolFilterMode {
    ALL = 0,
    VISIBLE = 1,
    HIDDEN = 2,
};

struct ModalSessionState {
    GtkWidget* modal = nullptr;
    GtkWindow* parent = nullptr;
    Control* control = nullptr;
    Settings* settings = nullptr;
    SettingsSnapshot snapshot{};

    std::function<void(const std::string&)> onApplyTheme;
    std::function<void()> onOpenAbout;
    std::function<void()> onRefreshLayout;
    std::function<void(const std::string&)> onApplyIconPack;
    std::function<void()> onReloadToolbars;

    // Window maximize / restore state
    bool isMaximized = false;
    int preMaxX = 0;
    int preMaxY = 0;
    int preMaxW = 1200;
    int preMaxH = 800;
    GtkWidget* maxBtn = nullptr;
    GtkWidget* gearImg = nullptr;

    // Search & zero-reparenting page host
    GtkWidget* searchEntry = nullptr;
    GtkWidget* searchMatchBadge = nullptr;
    GtkWidget* pagesScroll = nullptr;
    GtkWidget* pagesHost = nullptr;
    GtkWidget* searchEmptyBox = nullptr;
    std::string activeCategoryId = "themes";
    bool navSyncGuard = false;
    std::vector<CategoryPageMeta> categories;
    std::vector<SearchableWidgetEntry> searchEntries;
    std::vector<std::pair<GtkWidget*, std::string>> navIcons;

    // Theme cards
    std::array<GtkWidget*, 6> themeButtons{};
    std::array<GtkWidget*, 6> themeBadges{};
    bool themeGuard = false;

    // Icon pack cards
    std::array<GtkWidget*, 5> iconPackButtons{};
    std::array<GtkWidget*, 5> iconPackBadges{};
    bool iconPackGuard = false;

    // Toolbar Tools Visibility Manager
    GtkWidget* toolsSummaryLbl = nullptr;
    std::array<GtkWidget*, 3> toolFilterBtns{};
    ToolFilterMode toolFilterMode = ToolFilterMode::ALL;
    std::vector<ToolRowEntry> toolRows;
    std::vector<ToolGroupSection> toolGroups;
    std::vector<std::pair<GtkWidget*, std::string>> toolPreviewImages;
    bool toolsSyncGuard = false;

    // Embedded legacy-compatible panels
    std::unique_ptr<LanguageConfigGui> languageConfig;
    std::unique_ptr<SettingsDialogPaletteTab> paletteTab;
    std::unique_ptr<LatexSettingsPanel> latexPanel;

    // Tab 1: Appearance & UI widgets
    GtkWidget* swMenubarVisible = nullptr;
    GtkWidget* swTitleFilepath = nullptr;
    GtkWidget* swTitlePageNum = nullptr;
    GtkWidget* swPageShadow = nullptr;
    GtkWidget* swCheckForUpdates = nullptr;
    GtkWidget* entryMarketplaceUrl = nullptr;
    GtkWidget* scaleSpotlightRadius = nullptr;
    GtkWidget* scaleSpotlightDim = nullptr;

    // Tab 2: Stylus & Input widgets
    std::array<GtkWidget*, 4> stabilizerPresetBtns{};
    GtkWidget* cbStabAvg = nullptr;
    GtkWidget* cbStabPre = nullptr;
    GtkWidget* spStabBuf = nullptr;
    GtkWidget* spStabSigma = nullptr;
    GtkWidget* spStabDeadzone = nullptr;
    GtkWidget* spStabDrag = nullptr;
    GtkWidget* spStabMass = nullptr;
    GtkWidget* swStabCusp = nullptr;
    GtkWidget* swStabFinalize = nullptr;
    bool stabilizerSyncGuard = false;

    GtkWidget* swPressureSens = nullptr;
    GtkWidget* swPressureInfer = nullptr;
    GtkWidget* scaleMinPressure = nullptr;
    GtkWidget* scalePressureMult = nullptr;
    GtkWidget* pressureScaleBox = nullptr;

    GtkWidget* swTouchDrawing = nullptr;
    GtkWidget* swHighlightPos = nullptr;
    GtkWidget* cbStylusCursor = nullptr;
    GtkWidget* cbEraserVis = nullptr;
    GtkWidget* swProInkSmoothing = nullptr;
    GtkWidget* swPredictiveInk = nullptr;
    GtkWidget* swCalligraphyTaper = nullptr;
    GtkWidget* swTiltSensitivity = nullptr;

    // Tab 3: Canvas & Palette widgets
    GtkWidget* callib = nullptr;
    GtkWidget* cbAutoDpi = nullptr;
    GtkWidget* sliderDpi = nullptr;
    int dpi = 72;

    GtkWidget* swUnlimitedScroll = nullptr;
    GtkWidget* swVertSpace = nullptr;
    GtkWidget* spVertAbove = nullptr;
    GtkWidget* spVertBelow = nullptr;
    GtkWidget* swHorizSpace = nullptr;
    GtkWidget* spHorizLeft = nullptr;
    GtkWidget* spHorizRight = nullptr;
    GtkWidget* cbAutoAppend = nullptr;

    // Tab 4: Save & Export widgets
    GtkWidget* swAutosave = nullptr;
    GtkWidget* swVscodeAutoSave = nullptr;
    GtkWidget* txtDefaultSaveName = nullptr;
    GtkWidget* txtDefaultPdfName = nullptr;
    GtkWidget* swAutoloadPdfXoj = nullptr;
    GtkWidget* swAutoloadMostRecent = nullptr;
    GtkWidget* spPdfRerender = nullptr;
    GtkWidget* swForceZoomFit = nullptr;

    // Tab 5: Audio & LaTeX widgets
#ifdef ENABLE_AUDIO
    fs::path audioRecordingsFolder;
    std::vector<DeviceInfo> audioInputDevices;
    std::vector<DeviceInfo> audioOutputDevices;
    GtkWidget* swDisableAudio = nullptr;
    GtkWidget* audioOptionsBox = nullptr;
    GtkWidget* cbAudioInput = nullptr;
    GtkWidget* cbAudioOutput = nullptr;
    GtkWidget* cbAudioSampleRate = nullptr;
    GtkWidget* spAudioGain = nullptr;
    GtkWidget* spDefaultSeekTime = nullptr;
    GtkWidget* btnAudioFolder = nullptr;
#endif

    bool committed = false;
};

void deleteModalState(gpointer p) { delete static_cast<ModalSessionState*>(p); }

void updatePressureSensitivityUi(ModalSessionState* state) {
    if (!state || !state->pressureScaleBox) {
        return;
    }
    const bool hasPressure =
            (state->swPressureSens && gtk_switch_get_active(GTK_SWITCH(state->swPressureSens)) == TRUE) ||
            (state->swPressureInfer && gtk_switch_get_active(GTK_SWITCH(state->swPressureInfer)) == TRUE);
    gtk_widget_set_sensitive(state->pressureScaleBox, hasPressure ? TRUE : FALSE);
}

void updateSpacingSensitivityUi(ModalSessionState* state) {
    if (!state) {
        return;
    }
    const bool unlimited =
            state->swUnlimitedScroll && gtk_switch_get_active(GTK_SWITCH(state->swUnlimitedScroll)) == TRUE;
    if (state->swVertSpace) {
        gtk_widget_set_sensitive(state->swVertSpace, !unlimited);
    }
    if (state->swHorizSpace) {
        gtk_widget_set_sensitive(state->swHorizSpace, !unlimited);
    }
    const bool vertOn =
            !unlimited && state->swVertSpace && gtk_switch_get_active(GTK_SWITCH(state->swVertSpace)) == TRUE;
    const bool horizOn =
            !unlimited && state->swHorizSpace && gtk_switch_get_active(GTK_SWITCH(state->swHorizSpace)) == TRUE;
    if (state->spVertAbove) {
        gtk_widget_set_sensitive(state->spVertAbove, vertOn);
    }
    if (state->spVertBelow) {
        gtk_widget_set_sensitive(state->spVertBelow, vertOn);
    }
    if (state->spHorizLeft) {
        gtk_widget_set_sensitive(state->spHorizLeft, horizOn);
    }
    if (state->spHorizRight) {
        gtk_widget_set_sensitive(state->spHorizRight, horizOn);
    }
}

void updateStabilizerOptionsUi(ModalSessionState* state) {
    if (!state || !state->cbStabAvg || !state->cbStabPre) {
        return;
    }
    const auto avg = static_cast<StrokeStabilizer::AveragingMethod>(
            gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbStabAvg)));
    const auto pre =
            static_cast<StrokeStabilizer::Preprocessor>(gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbStabPre)));

    const bool showArithmetic = (avg == StrokeStabilizer::AveragingMethod::ARITHMETIC);
    const bool showSigma = (avg == StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN);
    const bool showDeadzone = (pre == StrokeStabilizer::Preprocessor::DEADZONE);
    const bool showInertia = (pre == StrokeStabilizer::Preprocessor::INERTIA);

    if (state->spStabBuf) {
        gtk_widget_set_sensitive(state->spStabBuf, showArithmetic);
    }
    if (state->spStabSigma) {
        gtk_widget_set_sensitive(state->spStabSigma, showSigma);
    }
    if (state->spStabDeadzone) {
        gtk_widget_set_sensitive(state->spStabDeadzone, showDeadzone);
    }
    if (state->swStabCusp) {
        gtk_widget_set_sensitive(state->swStabCusp, showDeadzone);
    }
    if (state->spStabDrag) {
        gtk_widget_set_sensitive(state->spStabDrag, showInertia);
    }
    if (state->spStabMass) {
        gtk_widget_set_sensitive(state->spStabMass, showInertia);
    }
    if (state->swStabFinalize) {
        const bool anyActive =
                (avg != StrokeStabilizer::AveragingMethod::NONE) || (pre != StrokeStabilizer::Preprocessor::NONE);
        gtk_widget_set_sensitive(state->swStabFinalize, anyActive);
    }
}

#ifdef ENABLE_AUDIO
void updateAudioFolderLabel(ModalSessionState* state, fs::path folder) {
    if (!state || !state->btnAudioFolder) {
        return;
    }
    if (folder.empty()) {
        GtkWidget* lbl = gtk_label_new(nullptr);
        auto msg = _("Folder not set - Select a folder to enable recording");
        auto markup =
                srb::util::OwnedCString::assumeOwnership(g_markup_printf_escaped("<span style=\"italic\">%s</span>", msg));
        gtk_label_set_markup(GTK_LABEL(lbl), markup.get());
        gtk_button_set_child(GTK_BUTTON(state->btnAudioFolder), lbl);
        state->audioRecordingsFolder.clear();
    } else {
        if (!fs::is_directory(folder)) {
            g_warning("SersifSettingsModal: provided audio path is not a directory: %s",
                      char_cast(folder.u8string().c_str()));
            return;
        }
        gtk_button_set_label(GTK_BUTTON(state->btnAudioFolder), char_cast(folder.u8string().c_str()));
        state->audioRecordingsFolder = std::move(folder);
    }
}
#endif

void commitModalSettings(ModalSessionState* state) {
    if (!state || state->committed || !state->control || !state->settings) {
        return;
    }
    state->committed = true;

    Settings* settings = state->settings;
    Control* ctrl = state->control;
    const SettingsSnapshot& before = state->snapshot;

    settings->transactionStart();

    // Tab 1: Appearance & UI
    if (state->swMenubarVisible) {
        settings->setMenubarVisible(gtk_switch_get_active(GTK_SWITCH(state->swMenubarVisible)) == TRUE);
    }
    if (state->swTitleFilepath) {
        settings->setFilepathInTitlebarShown(gtk_switch_get_active(GTK_SWITCH(state->swTitleFilepath)) == TRUE);
    }
    if (state->swTitlePageNum) {
        settings->setPageNumberInTitlebarShown(gtk_switch_get_active(GTK_SWITCH(state->swTitlePageNum)) == TRUE);
    }
    if (state->swPageShadow) {
        settings->setShowPageShadow(gtk_switch_get_active(GTK_SWITCH(state->swPageShadow)) == TRUE);
    }
    if (state->swCheckForUpdates) {
        settings->setCheckForUpdatesOnStartup(gtk_switch_get_active(GTK_SWITCH(state->swCheckForUpdates)) == TRUE);
    }
    if (state->entryMarketplaceUrl) {
        const char* txt = gtk_entry_get_text(GTK_ENTRY(state->entryMarketplaceUrl));
        std::string url = txt ? txt : "";
        while (!url.empty() && std::isspace(static_cast<unsigned char>(url.front())) != 0) {
            url.erase(url.begin());
        }
        while (!url.empty() && std::isspace(static_cast<unsigned char>(url.back())) != 0) {
            url.pop_back();
        }
        if (url.empty()) {
            url = std::string(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
        }
        settings->setMarketplaceCatalogUrl(url);
    }
    if (state->scaleSpotlightRadius) {
        settings->setSpotlightRadius(gtk_range_get_value(GTK_RANGE(state->scaleSpotlightRadius)));
    }
    if (state->scaleSpotlightDim) {
        settings->setSpotlightDimOpacity(gtk_range_get_value(GTK_RANGE(state->scaleSpotlightDim)));
    }
    if (state->languageConfig) {
        state->languageConfig->saveSettings();
    }

    // Tab 2: Stylus & Input
    if (state->swPressureSens) {
        settings->setPressureSensitivity(gtk_switch_get_active(GTK_SWITCH(state->swPressureSens)) == TRUE);
    }
    if (state->swPressureInfer) {
        settings->setPressureGuessingEnabled(gtk_switch_get_active(GTK_SWITCH(state->swPressureInfer)) == TRUE);
    }
    if (state->scaleMinPressure) {
        settings->setMinimumPressure(gtk_range_get_value(GTK_RANGE(state->scaleMinPressure)));
    }
    if (state->scalePressureMult) {
        settings->setPressureMultiplier(gtk_range_get_value(GTK_RANGE(state->scalePressureMult)));
    }

    if (state->cbStabAvg) {
        settings->setStabilizerAveragingMethod(static_cast<StrokeStabilizer::AveragingMethod>(
                gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbStabAvg))));
    }
    if (state->cbStabPre) {
        settings->setStabilizerPreprocessor(
                static_cast<StrokeStabilizer::Preprocessor>(gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbStabPre))));
    }
    if (state->spStabBuf) {
        settings->setStabilizerBuffersize(
                static_cast<size_t>(std::max(1, gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spStabBuf)))));
    }
    if (state->spStabSigma) {
        settings->setStabilizerSigma(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spStabSigma)));
    }
    if (state->spStabDeadzone) {
        settings->setStabilizerDeadzoneRadius(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spStabDeadzone)));
    }
    if (state->spStabDrag) {
        settings->setStabilizerDrag(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spStabDrag)));
    }
    if (state->spStabMass) {
        settings->setStabilizerMass(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spStabMass)));
    }
    if (state->swStabCusp) {
        settings->setStabilizerCuspDetection(gtk_switch_get_active(GTK_SWITCH(state->swStabCusp)) == TRUE);
    }
    if (state->swStabFinalize) {
        settings->setStabilizerFinalizeStroke(gtk_switch_get_active(GTK_SWITCH(state->swStabFinalize)) == TRUE);
    }

    if (state->swTouchDrawing) {
        settings->setTouchDrawingEnabled(gtk_switch_get_active(GTK_SWITCH(state->swTouchDrawing)) == TRUE);
    }
    if (state->swHighlightPos) {
        settings->setHighlightPosition(gtk_switch_get_active(GTK_SWITCH(state->swHighlightPos)) == TRUE);
    }
    if (state->swProInkSmoothing) {
        settings->setProInkSmoothingEnabled(gtk_switch_get_active(GTK_SWITCH(state->swProInkSmoothing)) == TRUE);
    }
    if (state->swPredictiveInk) {
        settings->setPredictiveInkEnabled(gtk_switch_get_active(GTK_SWITCH(state->swPredictiveInk)) == TRUE);
    }
    if (state->swCalligraphyTaper) {
        settings->setCalligraphyTaperEnabled(gtk_switch_get_active(GTK_SWITCH(state->swCalligraphyTaper)) == TRUE);
    }
    if (state->swTiltSensitivity) {
        settings->setTiltSensitivityEnabled(gtk_switch_get_active(GTK_SWITCH(state->swTiltSensitivity)) == TRUE);
    }
    if (state->cbStylusCursor) {
        switch (gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbStylusCursor))) {
            case 0:
                settings->setStylusCursorType(STYLUS_CURSOR_NONE);
                break;
            case 2:
                settings->setStylusCursorType(STYLUS_CURSOR_BIG);
                break;
            case 3:
                settings->setStylusCursorType(STYLUS_CURSOR_ARROW);
                break;
            case 1:
            default:
                settings->setStylusCursorType(STYLUS_CURSOR_DOT);
                break;
        }
    }
    if (state->cbEraserVis) {
        switch (gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbEraserVis))) {
            case 0:
                settings->setEraserVisibility(ERASER_VISIBILITY_NEVER);
                break;
            case 2:
                settings->setEraserVisibility(ERASER_VISIBILITY_HOVER);
                break;
            case 3:
                settings->setEraserVisibility(ERASER_VISIBILITY_TOUCH);
                break;
            case 1:
            default:
                settings->setEraserVisibility(ERASER_VISIBILITY_ALWAYS);
                break;
        }
    }

    // Tab 3: Canvas & Palette
    if (state->paletteTab) {
        const std::optional<fs::path> selectedPalette = state->paletteTab->getSelectedPalette();
        if (selectedPalette.has_value()) {
            settings->setColorPaletteSetting(selectedPalette.value());
        }
    }
    if (state->cbAutoDpi) {
        settings->setDisplayDpi(
                gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(state->cbAutoDpi)) == TRUE ? -1 : state->dpi);
    }
    if (state->swUnlimitedScroll) {
        settings->setUnlimitedScrolling(gtk_switch_get_active(GTK_SWITCH(state->swUnlimitedScroll)) == TRUE);
    }
    if (state->swVertSpace) {
        settings->setAddVerticalSpace(gtk_switch_get_active(GTK_SWITCH(state->swVertSpace)) == TRUE);
    }
    if (state->spVertAbove) {
        settings->setAddVerticalSpaceAmountAbove(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spVertAbove)));
    }
    if (state->spVertBelow) {
        settings->setAddVerticalSpaceAmountBelow(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spVertBelow)));
    }
    if (state->swHorizSpace) {
        settings->setAddHorizontalSpace(gtk_switch_get_active(GTK_SWITCH(state->swHorizSpace)) == TRUE);
    }
    if (state->spHorizLeft) {
        settings->setAddHorizontalSpaceAmountLeft(
                gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spHorizLeft)));
    }
    if (state->spHorizRight) {
        settings->setAddHorizontalSpaceAmountRight(
                gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spHorizRight)));
    }
    if (state->cbAutoAppend) {
        switch (gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbAutoAppend))) {
            case 1:
                settings->setEmptyLastPageAppend(EmptyLastPageAppendType::OnDrawOfLastPage);
                break;
            case 2:
                settings->setEmptyLastPageAppend(EmptyLastPageAppendType::OnScrollToEndOfLastPage);
                break;
            case 0:
            default:
                settings->setEmptyLastPageAppend(EmptyLastPageAppendType::Disabled);
                break;
        }
    }

    // Tab 4: Save & Export
    if (state->swAutosave) {
        settings->setAutosaveEnabled(gtk_switch_get_active(GTK_SWITCH(state->swAutosave)) == TRUE);
    }
    if (state->swVscodeAutoSave) {
        settings->setSersifVscodeAutoSave(gtk_switch_get_active(GTK_SWITCH(state->swVscodeAutoSave)) == TRUE);
    }
    if (state->txtDefaultSaveName) {
        settings->setDefaultSaveName(
                srb::util::utf8(gtk_editable_get_text(GTK_EDITABLE(state->txtDefaultSaveName))).str());
    }
    if (state->txtDefaultPdfName) {
        settings->setDefaultPdfExportName(
                srb::util::utf8(gtk_editable_get_text(GTK_EDITABLE(state->txtDefaultPdfName))).str());
    }
    if (state->swAutoloadPdfXoj) {
        settings->setAutoloadPdfXoj(gtk_switch_get_active(GTK_SWITCH(state->swAutoloadPdfXoj)) == TRUE);
    }
    if (state->swAutoloadMostRecent) {
        settings->setAutoloadMostRecent(gtk_switch_get_active(GTK_SWITCH(state->swAutoloadMostRecent)) == TRUE);
    }
    if (state->spPdfRerender) {
        settings->setPDFPageRerenderThreshold(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spPdfRerender)));
    }
    if (state->swForceZoomFit) {
        settings->setForceZoomToFitOnLoad(gtk_switch_get_active(GTK_SWITCH(state->swForceZoomFit)) == TRUE);
    }

    // Tab 5: Audio & LaTeX
#ifdef ENABLE_AUDIO
    if (state->swDisableAudio) {
        settings->setAudioDisabled(gtk_switch_get_active(GTK_SWITCH(state->swDisableAudio)) == TRUE);
    }
    settings->setAudioFolder(state->audioRecordingsFolder);
    if (state->cbAudioInput && ctrl->getAudioController()) {
        const gint idx = gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbAudioInput));
        if (idx <= 0) {
            settings->setAudioInputDevice(Settings::AUDIO_INPUT_SYSTEM_DEFAULT);
        } else if (static_cast<size_t>(idx - 1) < state->audioInputDevices.size()) {
            settings->setAudioInputDevice(state->audioInputDevices[static_cast<size_t>(idx - 1)].getIndex());
        }
    }
    if (state->cbAudioOutput && ctrl->getAudioController()) {
        const gint idx = gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbAudioOutput));
        if (idx <= 0) {
            settings->setAudioOutputDevice(Settings::AUDIO_OUTPUT_SYSTEM_DEFAULT);
        } else if (static_cast<size_t>(idx - 1) < state->audioOutputDevices.size()) {
            settings->setAudioOutputDevice(state->audioOutputDevices[static_cast<size_t>(idx - 1)].getIndex());
        }
    }
    if (state->cbAudioSampleRate) {
        switch (gtk_combo_box_get_active(GTK_COMBO_BOX(state->cbAudioSampleRate))) {
            case 0:
                settings->setAudioSampleRate(16000.0);
                break;
            case 2:
                settings->setAudioSampleRate(96000.0);
                break;
            case 3:
                settings->setAudioSampleRate(192000.0);
                break;
            case 1:
            default:
                settings->setAudioSampleRate(44100.0);
                break;
        }
    }
    if (state->spAudioGain) {
        settings->setAudioGain(gtk_spin_button_get_value(GTK_SPIN_BUTTON(state->spAudioGain)));
    }
    if (state->spDefaultSeekTime) {
        settings->setDefaultSeekTime(
                static_cast<unsigned int>(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(state->spDefaultSeekTime))));
    }
#endif
    if (state->latexPanel) {
        state->latexPanel->save(settings->latexSettings);
    }

    settings->transactionEnd();

    if (before.marketplaceCatalogUrl != settings->getMarketplaceCatalogUrl()) {
        ExtensionsSidebarPage::notifyMarketplaceUrlChanged();
    }

    // Apply runtime refresh hooks mirroring Control::showSettings() and SettingsDialog::save()
    MainWindow* win = ctrl->getWindow();
    if (!win) {
        return;
    }

    BoardView* boardView = win->getMainBoard();
    BoardView* pdfBoard = win->getPdfBoard();

    if (before.selectionColor != settings->getBorderColor()) {
        if (boardView) {
            boardView->forceUpdatePagenumbers();
        }
        if (pdfBoard) {
            pdfBoard->forceUpdatePagenumbers();
        }
    }

    if (!settings->getUnlimitedScrolling() &&
        (before.verticalSpace != settings->getAddVerticalSpace() ||
         before.horizontalSpace != settings->getAddHorizontalSpace() ||
         before.verticalSpaceAmountAbove != settings->getAddVerticalSpaceAmountAbove() ||
         before.horizontalSpaceAmountRight != settings->getAddHorizontalSpaceAmountRight() ||
         before.verticalSpaceAmountBelow != settings->getAddVerticalSpaceAmountBelow() ||
         before.horizontalSpaceAmountLeft != settings->getAddHorizontalSpaceAmountLeft())) {
        if (boardView) {
            boardView->layoutPages();
        }
        if (pdfBoard) {
            pdfBoard->layoutPages();
        }
        if (auto* layout = win->getLayout()) {
            const double xChange = (settings->getAddHorizontalSpace() ? settings->getAddHorizontalSpaceAmountLeft() : 0) -
                                   (before.horizontalSpace ? before.horizontalSpaceAmountLeft : 0);
            const double yChange = (settings->getAddVerticalSpace() ? settings->getAddVerticalSpaceAmountAbove() : 0) -
                                   (before.verticalSpace ? before.verticalSpaceAmountAbove : 0);
            layout->scrollRelative(xChange, yChange);
        }
    }

    if (before.unlimitedScrolling != settings->getUnlimitedScrolling()) {
        if (auto* layout = win->getLayout()) {
            const int xUnlimited = static_cast<int>(layout->getVisibleRect().width);
            const int yUnlimited = static_cast<int>(layout->getVisibleRect().height);
            const double xChange =
                    before.unlimitedScrolling ?
                            -xUnlimited + (before.horizontalSpace ? before.horizontalSpaceAmountLeft : 0) :
                            xUnlimited - (before.horizontalSpace ? before.horizontalSpaceAmountLeft : 0);
            const double yChange =
                    before.unlimitedScrolling ?
                            -yUnlimited + (before.verticalSpace ? before.verticalSpaceAmountAbove : 0) :
                            yUnlimited - (before.verticalSpace ? before.verticalSpaceAmountAbove : 0);
            if (boardView) {
                boardView->layoutPages();
            }
            if (pdfBoard) {
                pdfBoard->layoutPages();
            }
            layout->scrollRelative(xChange, yChange);
        }
    }

    if (before.stylusCursorType != settings->getStylusCursorType() ||
        before.highlightPosition != settings->isHighlightPosition()) {
        if (auto* cursor = ctrl->getCursor()) {
            cursor->updateCursor();
        }
        if (pdfBoard && pdfBoard->getControl() && pdfBoard->getControl()->getCursor()) {
            pdfBoard->getControl()->getCursor()->updateCursor();
        }
    }

    bool reloadToolbars = false;
    if (before.colorPaletteSetting.has_value() &&
        before.colorPaletteSetting.value() != settings->getColorPaletteSetting()) {
        ctrl->loadPaletteFromSettings();
        if (auto* tmh = win->getToolMenuHandler()) {
            tmh->updateColorToolItems(ctrl->getPalette());
        }
        reloadToolbars = true;
    }

    if (before.recolorParameters != settings->getRecolorParameters()) {
        if (auto* tmh = win->getToolMenuHandler()) {
            tmh->updateColorToolItemsRecoloring(
                    settings->getRecolorParameters().recolorizeMainView ?
                            std::make_optional(settings->getRecolorParameters().recolor) :
                            std::nullopt);
        }
        reloadToolbars = true;
    }

    if (reloadToolbars) {
        win->reloadToolbars();
    }

    if (auto* sb = ctrl->getSidebar()) {
        sb->saveSize();
        if (before.sidebarStyle != settings->getSidebarNumberingStyle()) {
            sb->layout();
        }
    }
    win->updateScrollbarSidebarPosition();
    ctrl->updateWindowTitle();
    ctrl->enableAutosave(settings->isAutosaveEnabled());
    win->setDPI();

    if (boardView) {
        if (auto* hr = boardView->getHandRecognition()) {
            hr->reload();
        }
    }
    if (pdfBoard) {
        if (auto* hr = pdfBoard->getHandRecognition()) {
            hr->reload();
        }
    }
    win->updateColorscheme();

    if (auto* adb = ctrl->getActionDatabase()) {
        adb->setActionState(Action::TOGGLE_TOUCH_DRAWING, settings->getTouchDrawingEnabled());
    }
    win->setGtkTouchscreenScrollingForDeviceMapping();
    if (auto* th = ctrl->getToolHandler()) {
        th->loadButtonSettings();
    }
    if (boardView) {
        boardView->onSettingsChanged();
    }
    if (pdfBoard) {
        pdfBoard->onSettingsChanged();
    }
}

void commitAndCloseModal(ModalSessionState* state) {
    if (!state) {
        return;
    }
    commitModalSettings(state);
    if (state->modal) {
        gtk_widget_destroy(state->modal);
    }
}

std::string toLowerUtf8(std::string_view sv) {
    if (sv.empty()) {
        return {};
    }
    srb::util::OwnedCString folded =
            srb::util::OwnedCString::assumeOwnership(g_utf8_casefold(sv.data(), static_cast<gssize>(sv.size())));
    return folded ? std::string(folded.get()) : std::string(sv);
}

std::vector<std::string> tokenizeSearchQuery(std::string_view query) {
    std::string folded = toLowerUtf8(query);
    std::vector<std::string> tokens;
    std::string cur;
    const char* p = folded.c_str();
    while (*p != '\0') {
        const gunichar ch = g_utf8_get_char(p);
        const char* next = g_utf8_next_char(p);
        if (g_unichar_isspace(ch)) {
            if (!cur.empty()) {
                tokens.push_back(std::move(cur));
                cur.clear();
            }
        } else {
            cur.append(p, static_cast<size_t>(next - p));
        }
        p = next;
    }
    if (!cur.empty()) {
        tokens.push_back(std::move(cur));
    }
    return tokens;
}

GdkRectangle getMonitorWorkarea(GtkWidget* widget, GtkWindow* fallbackParent) {
    GdkRectangle area{0, 0, 1240, 820};
    GdkDisplay* display = nullptr;
    GdkMonitor* monitor = nullptr;

    auto resolveFromWidget = [&](GtkWidget* w) {
        if (!w) {
            return;
        }
        if (GdkWindow* gdkWin = gtk_widget_get_window(w)) {
            display = gdk_window_get_display(gdkWin);
            if (display) {
                monitor = gdk_display_get_monitor_at_window(display, gdkWin);
            }
        }
    };

    resolveFromWidget(widget);
    if (!monitor && fallbackParent) {
        resolveFromWidget(GTK_WIDGET(fallbackParent));
    }
    if (!display) {
        display = gdk_display_get_default();
    }
    if (!monitor && display) {
        monitor = gdk_display_get_primary_monitor(display);
        if (!monitor && gdk_display_get_n_monitors(display) > 0) {
            monitor = gdk_display_get_monitor(display, 0);
        }
    }
    if (monitor) {
        GdkRectangle monArea{};
        gdk_monitor_get_workarea(monitor, &monArea);
        if (monArea.width > 0 && monArea.height > 0) {
            area = monArea;
        }
    }
    return area;
}

void toggleModalMaximize(ModalSessionState* state) {
    if (!state || !state->modal) {
        return;
    }
    const GdkRectangle workarea = getMonitorWorkarea(state->modal, state->parent);
    if (!state->isMaximized) {
        gtk_window_get_position(GTK_WINDOW(state->modal), &state->preMaxX, &state->preMaxY);
        gtk_window_get_size(GTK_WINDOW(state->modal), &state->preMaxW, &state->preMaxH);
        state->isMaximized = true;
        gtk_widget_add_css_class(state->modal, "sersif-modal-maximized");
        gtk_window_move(GTK_WINDOW(state->modal), workarea.x, workarea.y);
        gtk_window_resize(GTK_WINDOW(state->modal), workarea.width, workarea.height);
        if (state->maxBtn) {
            gtk_button_set_label(GTK_BUTTON(state->maxBtn), "❐");
            gtk_widget_set_tooltip_text(state->maxBtn, _("Restore Window (F11)"));
        }
    } else {
        state->isMaximized = false;
        gtk_widget_remove_css_class(state->modal, "sersif-modal-maximized");
        const int minW = std::min(960, std::max(480, workarea.width - 40));
        const int minH = std::min(640, std::max(400, workarea.height - 40));
        const int restoreW = std::clamp(state->preMaxW, minW, workarea.width);
        const int restoreH = std::clamp(state->preMaxH, minH, workarea.height);
        const int maxX = workarea.x + std::max(0, workarea.width - restoreW);
        const int maxY = workarea.y + std::max(0, workarea.height - restoreH);
        const int restoreX = std::clamp(state->preMaxX, workarea.x, maxX);
        const int restoreY = std::clamp(state->preMaxY, workarea.y, maxY);
        gtk_window_resize(GTK_WINDOW(state->modal), restoreW, restoreH);
        gtk_window_move(GTK_WINDOW(state->modal), restoreX, restoreY);
        if (state->maxBtn) {
            gtk_button_set_label(GTK_BUTTON(state->maxBtn), "⛶");
            gtk_widget_set_tooltip_text(state->maxBtn, _("Maximize (F11)"));
        }
    }
}

GtkWidget* loadIconPackPreviewWidget(const GladeSearchpath* sp, const std::string& packId, const char* iconName) {
    if (sp && iconName) {
        const fs::path uiRoot = sp->getFirstSearchPath();
        const fs::path svgPath = (packId == "emoji") ?
                                         (uiRoot / "icons" / "hicolor" / "scalable" / "actions" /
                                          (std::string(iconName) + ".svg")) :
                                         (uiRoot / "icon-packs" / packId / "hicolor" / "scalable" / "actions" /
                                          (std::string(iconName) + ".svg"));
        std::error_code ec;
        if (fs::exists(svgPath, ec)) {
            const std::string pathStr = char_cast(svgPath.u8string().c_str());
            srb::util::GObjectSPtr<GdkPixbuf> pb(
                    gdk_pixbuf_new_from_file_at_scale(pathStr.c_str(), 22, 22, TRUE, nullptr), srb::util::adopt);
            if (pb) {
                GtkWidget* img = gtk_image_new_from_pixbuf(pb.get());
                gtk_widget_set_size_request(img, 22, 22);
                return img;
            }
        }
    }
    GtkWidget* fallback = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(fallback), 22);
    return fallback;
}

void refreshModalIcons(ModalSessionState* state) {
    if (!state) {
        return;
    }
    if (state->gearImg && GTK_IS_IMAGE(state->gearImg)) {
        gtk_image_set_from_icon_name(GTK_IMAGE(state->gearImg), "sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR);
        gtk_image_set_pixel_size(GTK_IMAGE(state->gearImg), 24);
    }
    for (auto& [img, iconName]: state->navIcons) {
        if (img && GTK_IS_IMAGE(img)) {
            gtk_image_set_from_icon_name(GTK_IMAGE(img), iconName.c_str(), GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_image_set_pixel_size(GTK_IMAGE(img), 20);
        }
    }
    for (auto& [img, iconName]: state->toolPreviewImages) {
        if (img && GTK_IS_IMAGE(img)) {
            gtk_image_set_from_icon_name(GTK_IMAGE(img), iconName.c_str(), GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
        }
    }
    if (state->modal) {
        gtk_widget_queue_draw(state->modal);
    }
}

void updateToolRowStatusBadge(ToolRowEntry& entry, bool visible) {
    entry.visibleOnToolbar = visible;
    if (!entry.statusLabel || !GTK_IS_LABEL(entry.statusLabel)) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(entry.statusLabel), visible ? _("Visible") : _("Hidden"));
    if (visible) {
        gtk_widget_remove_css_class(entry.statusLabel, "sersif-tool-status-off");
        gtk_widget_add_css_class(entry.statusLabel, "sersif-tool-status-on");
    } else {
        gtk_widget_remove_css_class(entry.statusLabel, "sersif-tool-status-on");
        gtk_widget_add_css_class(entry.statusLabel, "sersif-tool-status-off");
    }
}

void updateToolsSummaryLabel(ModalSessionState* state) {
    if (!state || !state->toolsSummaryLbl) {
        return;
    }
    size_t visibleCount = 0;
    for (const auto& row: state->toolRows) {
        if (row.visibleOnToolbar) {
            ++visibleCount;
        }
    }
    const std::string text =
            FS(_F("Visible on toolbar: {1} / {2} tools") % visibleCount % state->toolRows.size());
    gtk_label_set_text(GTK_LABEL(state->toolsSummaryLbl), text.c_str());
}

void applyToolsBrowseFilter(ModalSessionState* state) {
    if (!state) {
        return;
    }
    for (const auto& group: state->toolGroups) {
        bool anyVisibleInGroup = false;
        for (size_t idx: group.toolIndices) {
            if (idx >= state->toolRows.size()) {
                continue;
            }
            const auto& row = state->toolRows[idx];
            bool show = true;
            if (state->toolFilterMode == ToolFilterMode::VISIBLE) {
                show = row.visibleOnToolbar;
            } else if (state->toolFilterMode == ToolFilterMode::HIDDEN) {
                show = !row.visibleOnToolbar;
            }
            if (row.rowWidget) {
                gtk_widget_set_visible(row.rowWidget, show ? TRUE : FALSE);
            }
            if (show) {
                anyVisibleInGroup = true;
            }
        }
        if (group.headerWidget) {
            gtk_widget_set_visible(group.headerWidget, anyVisibleInGroup ? TRUE : FALSE);
        }
    }
}

void applySettingsSearch(ModalSessionState* state) {
    if (!state || !state->searchEntry) {
        return;
    }
    const char* rawText = gtk_editable_get_text(GTK_EDITABLE(state->searchEntry));
    const std::vector<std::string> tokens = tokenizeSearchQuery(rawText ? rawText : "");
    const bool searchActive = !tokens.empty();

    if (!searchActive) {
        for (auto& cat: state->categories) {
            const bool isActiveCat = (cat.id == state->activeCategoryId);
            if (cat.searchCatHeader) {
                gtk_widget_set_visible(cat.searchCatHeader, FALSE);
            }
            for (GtkWidget* w: cat.browseOnlyWidgets) {
                if (w) {
                    gtk_widget_set_visible(w, TRUE);
                }
            }
            if (cat.pageWidget) {
                gtk_widget_set_visible(cat.pageWidget, isActiveCat ? TRUE : FALSE);
            }
        }
        for (auto& entry: state->searchEntries) {
            if (entry.widget) {
                gtk_widget_set_visible(entry.widget, TRUE);
            }
        }
        applyToolsBrowseFilter(state);
        if (state->searchMatchBadge) {
            gtk_widget_set_visible(state->searchMatchBadge, FALSE);
        }
        if (state->searchEmptyBox) {
            gtk_widget_set_visible(state->searchEmptyBox, FALSE);
        }
        return;
    }

    size_t totalMatches = 0;
    for (auto& cat: state->categories) {
        if (cat.id == "tools") {
            for (const auto& group: state->toolGroups) {
                if (group.headerWidget) {
                    gtk_widget_set_visible(group.headerWidget, FALSE);
                }
            }
        }
        for (GtkWidget* w: cat.browseOnlyWidgets) {
            if (w) {
                gtk_widget_set_visible(w, FALSE);
            }
        }

        size_t catMatches = 0;
        for (const auto& entry: state->searchEntries) {
            if (entry.categoryId != cat.id) {
                continue;
            }
            bool matched = true;
            for (const auto& tok: tokens) {
                if (entry.searchBlob.find(tok) == std::string::npos) {
                    matched = false;
                    break;
                }
            }
            if (entry.widget) {
                gtk_widget_set_visible(entry.widget, matched ? TRUE : FALSE);
            }
            if (matched) {
                ++catMatches;
            }
        }

        if (cat.searchCatHeader) {
            gtk_widget_set_visible(cat.searchCatHeader, catMatches > 0 ? TRUE : FALSE);
        }
        if (cat.pageWidget) {
            gtk_widget_set_visible(cat.pageWidget, catMatches > 0 ? TRUE : FALSE);
        }
        totalMatches += catMatches;
    }

    if (state->searchMatchBadge) {
        const std::string badgeTxt =
                (totalMatches == 1) ? std::string(_("1 match")) : FS(_F("{1} matches") % totalMatches);
        gtk_label_set_text(GTK_LABEL(state->searchMatchBadge), badgeTxt.c_str());
        gtk_widget_set_visible(state->searchMatchBadge, TRUE);
    }
    if (state->searchEmptyBox) {
        gtk_widget_set_visible(state->searchEmptyBox, totalMatches == 0 ? TRUE : FALSE);
    }
}

void registerSearchEntry(ModalSessionState* state, const std::string& categoryId, GtkWidget* widget,
                         const std::string& keywords) {
    if (!state || !widget) {
        return;
    }
    state->searchEntries.push_back(SearchableWidgetEntry{categoryId, toLowerUtf8(keywords), widget});
}

GtkWidget* makeSearchCatHeader(const char* labelText) {
    GtkWidget* lbl = gtk_label_new(labelText);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-search-cat-hdr");
    gtk_widget_set_no_show_all(lbl, TRUE);
    gtk_widget_set_visible(lbl, FALSE);
    return lbl;
}
}  // namespace

void SersifSettingsModal::show(GtkWindow* parent, Control* control,
                               std::function<void(const std::string&)> onApplyTheme,
                               std::function<void()> /*onOpenSystemPrefs*/, std::function<void()> onOpenAbout,
                               std::function<void()> onRefreshLayout,
                               std::function<void(const std::string&)> onApplyIconPack,
                               std::function<void()> onReloadToolbars) {
    if (!control) {
        return;
    }
    Settings* settings = control->getSettings();
    if (!settings) {
        return;
    }
    auto* sp = control->getGladeSearchPath();

    const GdkRectangle workarea = getMonitorWorkarea(nullptr, parent);
    const int minW = std::min(960, std::max(480, workarea.width - 40));
    const int minH = std::min(640, std::max(400, workarea.height - 40));
    const int targetW = std::clamp(static_cast<int>(workarea.width * 0.86),
                                   std::min(1120, std::max(640, workarea.width - 32)), 1440);
    const int targetH = std::clamp(static_cast<int>(workarea.height * 0.88),
                                   std::min(740, std::max(480, workarea.height - 32)), 940);

    GtkWidget* modal = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(modal, "sersifSettingsModal");
    gtk_window_set_title(GTK_WINDOW(modal), _("Settings — Sersif Board"));

    applyModalThemeClass(modal, settings->getSersifTheme());
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(modal), parent);
    }
    gtk_window_set_modal(GTK_WINDOW(modal), TRUE);
    gtk_window_set_position(GTK_WINDOW(modal), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_decorated(GTK_WINDOW(modal), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(modal), TRUE);
    gtk_widget_set_size_request(modal, minW, minH);
    gtk_window_set_default_size(GTK_WINDOW(modal), targetW, targetH);

    if (GdkScreen* screen = gtk_widget_get_screen(modal)) {
        if (GdkVisual* rgba = gdk_screen_get_rgba_visual(screen)) {
            gtk_widget_set_visual(modal, rgba);
        }
    }
    gtk_widget_set_app_paintable(modal, TRUE);

    auto* state = new ModalSessionState();
    state->modal = modal;
    state->parent = parent;
    state->control = control;
    state->settings = settings;
    state->preMaxW = targetW;
    state->preMaxH = targetH;
    state->onApplyTheme = std::move(onApplyTheme);
    state->onOpenAbout = std::move(onOpenAbout);
    state->onRefreshLayout = std::move(onRefreshLayout);
    state->onApplyIconPack = std::move(onApplyIconPack);
    state->onReloadToolbars = std::move(onReloadToolbars);
    state->snapshot = {
            settings->getBorderColor(),
            settings->getAddVerticalSpace(),
            settings->getAddVerticalSpaceAmountAbove(),
            settings->getAddVerticalSpaceAmountBelow(),
            settings->getAddHorizontalSpace(),
            settings->getAddHorizontalSpaceAmountRight(),
            settings->getAddHorizontalSpaceAmountLeft(),
            settings->getUnlimitedScrolling(),
            settings->getStylusCursorType(),
            settings->isHighlightPosition(),
            settings->getSidebarNumberingStyle(),
            settings->getColorPaletteSetting(),
            settings->getRecolorParameters(),
            settings->getMarketplaceCatalogUrl(),
    };
    g_object_set_data_full(G_OBJECT(modal), "sersif-modal-state", state, deleteModalState);

    g_signal_connect(modal, "key-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer d) -> gboolean {
                         auto* st = static_cast<ModalSessionState*>(d);
                         if (ev && ev->keyval == GDK_KEY_Escape) {
                             if (st && st->languageConfig && st->languageConfig->isPopoverVisible()) {
                                 st->languageConfig->popdownPopover();
                                 return TRUE;
                             }
                             commitAndCloseModal(st);
                             return TRUE;
                         }
                         if (ev && ev->keyval == GDK_KEY_F11) {
                             toggleModalMaximize(st);
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     state);

    g_signal_connect(modal, "delete-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                         commitModalSettings(static_cast<ModalSessionState*>(d));
                         return FALSE;
                     }),
                     state);

    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(outer, "sersif-modal-root");
    gtk_container_add(GTK_CONTAINER(modal), outer);

    // 1. HEADER BANNER
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_name(hdr, "sersifModalHeader");

    GtkWidget* hdrIco = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(hdrIco, "sersif-modal-hdr-ico");
    GtkWidget* gearImg = gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_image_set_pixel_size(GTK_IMAGE(gearImg), 24);
    state->gearImg = gearImg;
    gtk_box_append(GTK_BOX(hdrIco), gearImg);
    gtk_box_append(GTK_BOX(hdr), hdrIco);

    GtkWidget* hdrTitles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(hdrTitles, TRUE);
    GtkWidget* tLbl = gtk_label_new(_("Sersif Board Settings"));
    gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
    setDirXAlign(tLbl);
    gtk_widget_add_css_class(tLbl, "sersif-modal-title");
    GtkWidget* sLbl = gtk_label_new(
            _("Appearance, icon packs, toolbar tools, stylus calibration, canvas & palettes, autosave, audio, LaTeX, and shortcuts"));
    gtk_widget_set_halign(sLbl, GTK_ALIGN_START);
    setDirXAlign(sLbl);
    gtk_widget_add_css_class(sLbl, "sersif-modal-subtitle");
    gtk_box_append(GTK_BOX(hdrTitles), tLbl);
    gtk_box_append(GTK_BOX(hdrTitles), sLbl);
    gtk_box_append(GTK_BOX(hdr), hdrTitles);

    GtkWidget* maxBtn = gtk_button_new_with_label("⛶");
    gtk_widget_set_name(maxBtn, "sersifModalMaxBtn");
    gtk_widget_set_tooltip_text(maxBtn, _("Maximize (F11)"));
    gtk_widget_set_valign(maxBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_can_focus(maxBtn, FALSE);
    state->maxBtn = maxBtn;
    g_signal_connect_swapped(maxBtn, "clicked", G_CALLBACK(toggleModalMaximize), state);
    gtk_box_append(GTK_BOX(hdr), maxBtn);

    GtkWidget* closeX = gtk_button_new_with_label("✕");
    gtk_widget_set_name(closeX, "sersifModalCloseBtn");
    gtk_widget_set_tooltip_text(closeX, _("Close (Esc)"));
    gtk_widget_set_valign(closeX, GTK_ALIGN_CENTER);
    gtk_widget_set_can_focus(closeX, FALSE);
    g_signal_connect_swapped(closeX, "clicked", G_CALLBACK(commitAndCloseModal), state);
    gtk_box_append(GTK_BOX(hdr), closeX);
    gtk_box_append(GTK_BOX(outer), hdr);

    // 1B. TOP LIVE SEARCH BAR
    GtkWidget* searchBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_name(searchBar, "sersifModalSearchBar");

    GtkWidget* searchEntry = gtk_search_entry_new();
    gtk_widget_set_name(searchEntry, "sersifSettingsSearchEntry");
    gtk_widget_set_hexpand(searchEntry, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(searchEntry), _("Search settings and tools..."));
    state->searchEntry = searchEntry;
    g_signal_connect_swapped(searchEntry, "search-changed", G_CALLBACK(applySettingsSearch), state);
    gtk_box_append(GTK_BOX(searchBar), searchEntry);

    GtkWidget* searchBadge = gtk_label_new("");
    gtk_widget_add_css_class(searchBadge, "sersif-search-badge");
    gtk_widget_set_valign(searchBadge, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(searchBadge, TRUE);
    gtk_widget_set_visible(searchBadge, FALSE);
    state->searchMatchBadge = searchBadge;
    gtk_box_append(GTK_BOX(searchBar), searchBadge);

    gtk_box_append(GTK_BOX(outer), searchBar);

    // 2. BODY: LEFT NAVIGATION RAIL + SCROLLABLE ZERO-REPARENTING PAGES HOST
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, TRUE);
    gtk_box_append(GTK_BOX(outer), body);

    GtkWidget* navRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(navRail, "sersifModalNav");
    gtk_widget_set_size_request(navRail, 248, -1);
    gtk_box_append(GTK_BOX(body), navRail);

    GtkWidget* pagesScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pagesScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(pagesScroll, TRUE);
    gtk_widget_set_vexpand(pagesScroll, TRUE);
    state->pagesScroll = pagesScroll;

    GtkWidget* pagesHost = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(pagesHost, "sersifModalPagesHost");
    gtk_widget_set_hexpand(pagesHost, TRUE);
    gtk_widget_set_vexpand(pagesHost, TRUE);
    state->pagesHost = pagesHost;
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pagesScroll), pagesHost);
    gtk_box_append(GTK_BOX(body), pagesScroll);

    struct NavDef {
        const char* id;
        const char* label;
        const char* iconName;
    };
    const std::array<NavDef, 7> navDefs = {{
            {"themes", N_("Appearance & UI"), "sersif-tab-boards"},
            {"tools", N_("Toolbar Tools"), "srb-toolbars-customize"},
            {"stylus", N_("Stylus & Input"), "srb-tool-pencil"},
            {"palette", N_("Canvas & Palette"), "sersif-sec-palette"},
            {"save", N_("Save & Export"), "srb-document-save"},
            {"media", N_("Audio & LaTeX"), "srb-tool-math-tex"},
            {"system", N_("Shortcuts & About"), "sersif-settings"},
    }};
    GtkRadioButton* navGroup = nullptr;
    std::array<GtkWidget*, 7> navBtns{};
    for (size_t i = 0; i < navDefs.size(); ++i) {
        GtkWidget* nb = gtk_radio_button_new_from_widget(navGroup);
        navGroup = GTK_RADIO_BUTTON(nb);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(nb), FALSE);
        gtk_widget_set_can_focus(nb, FALSE);
        gtk_widget_add_css_class(nb, "sersif-modal-nav-btn");

        GtkWidget* navRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* navIco = gtk_image_new_from_icon_name(navDefs[i].iconName, GTK_ICON_SIZE_LARGE_TOOLBAR);
        gtk_image_set_pixel_size(GTK_IMAGE(navIco), 20);
        state->navIcons.emplace_back(navIco, navDefs[i].iconName);
        GtkWidget* lbl = gtk_label_new(_(navDefs[i].label));
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(navRow), navIco);
        gtk_box_append(GTK_BOX(navRow), lbl);
        gtk_button_set_child(GTK_BUTTON(nb), navRow);

        struct NavCtx {
            ModalSessionState* state;
            const char* pageId;
        };
        g_signal_connect_data(
                nb, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (!gtk_toggle_button_get_active(b)) {
                        return;
                    }
                    auto* nc = static_cast<NavCtx*>(d);
                    if (!nc || !nc->state || nc->state->navSyncGuard) {
                        return;
                    }
                    ModalSessionState* st = nc->state;
                    st->activeCategoryId = nc->pageId;
                    if (st->searchEntry) {
                        const char* curSearch = gtk_editable_get_text(GTK_EDITABLE(st->searchEntry));
                        if (curSearch && curSearch[0] != '\0') {
                            gtk_editable_set_text(GTK_EDITABLE(st->searchEntry), "");
                        }
                    }
                    applySettingsSearch(st);
                    if (st->pagesScroll) {
                        if (GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(st->pagesScroll))) {
                            gtk_adjustment_set_value(vadj, 0.0);
                        }
                    }
                }),
                new NavCtx{state, navDefs[i].id}, +[](gpointer d, GClosure*) { delete static_cast<NavCtx*>(d); },
                GConnectFlags(0));
        gtk_box_append(GTK_BOX(navRail), nb);
        navBtns[i] = nb;
    }

    // =========================================================================
    // TAB 1: APPEARANCE & UI ("themes")
    // =========================================================================
    GtkWidget* themesPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(themesPage, "sersif-modal-page");
    GtkWidget* themesSearchHdr = makeSearchCatHeader(_("APPEARANCE & UI"));
    gtk_box_append(GTK_BOX(themesPage), themesSearchHdr);

    GtkWidget* themesSecBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget* themeHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* themeSec = makeSecLbl(_("Theme & Interface"));
    gtk_widget_set_hexpand(themeSec, TRUE);
    GtkWidget* livePill = gtk_label_new(_("Applies Live"));
    gtk_widget_add_css_class(livePill, "sersif-pop-badge");
    gtk_box_append(GTK_BOX(themeHdrRow), themeSec);
    gtk_box_append(GTK_BOX(themeHdrRow), livePill);
    gtk_box_append(GTK_BOX(themesSecBox), themeHdrRow);

    gtk_box_append(GTK_BOX(themesSecBox),
                   makeSubHint(_("Choose from 6 studio themes with instant live workspace preview.")));

    GtkWidget* themeGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(themeGrid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(themeGrid), 12);
    gtk_grid_set_column_homogeneous(GTK_GRID(themeGrid), TRUE);

    const std::string activeTheme = normalizeSersifThemeId(settings->getSersifTheme());

    for (size_t i = 0; i < SERSIF_THEMES.size(); ++i) {
        const auto& t = SERSIF_THEMES[i];
        const bool isActive = (activeTheme == t.id);

        GtkWidget* card = gtk_toggle_button_new();
        gtk_widget_set_can_focus(card, FALSE);
        gtk_widget_add_css_class(card, "sersif-theme-card");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(card), isActive ? TRUE : FALSE);

        GtkWidget* cv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        GtkWidget* ov = gtk_overlay_new();
        GtkWidget* previewImg = createThemePreviewImage(t, 196, 100);
        gtk_widget_set_halign(previewImg, GTK_ALIGN_CENTER);
        gtk_container_add(GTK_CONTAINER(ov), previewImg);

        GtkWidget* ck = gtk_label_new("✓");
        gtk_widget_add_css_class(ck, "sersif-modal-check-badge");
        gtk_widget_set_halign(ck, GTK_ALIGN_END);
        gtk_widget_set_valign(ck, GTK_ALIGN_START);
        gtk_widget_set_margin_top(ck, 6);
        gtk_widget_set_margin_end(ck, 6);
        gtk_widget_set_no_show_all(ck, TRUE);
        gtk_widget_set_visible(ck, isActive ? TRUE : FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), ck);

        GtkWidget* meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* titleLbl = gtk_label_new(_(t.title));
        gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
        setDirXAlign(titleLbl);
        gtk_widget_set_hexpand(titleLbl, TRUE);
        gtk_widget_add_css_class(titleLbl, "sersif-theme-title");
        GtkWidget* badgeLbl = gtk_label_new(_(t.badge));
        gtk_widget_set_valign(badgeLbl, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(badgeLbl, "sersif-theme-badge");
        gtk_box_append(GTK_BOX(meta), titleLbl);
        gtk_box_append(GTK_BOX(meta), badgeLbl);

        gtk_box_append(GTK_BOX(cv), ov);
        gtk_box_append(GTK_BOX(cv), meta);
        gtk_button_set_child(GTK_BUTTON(card), cv);

        state->themeButtons[i] = card;
        state->themeBadges[i] = ck;

        struct ClickCtx {
            ModalSessionState* state;
            size_t idx;
            const char* themeId;
        };
        g_signal_connect_data(
                card, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* cc = static_cast<ClickCtx*>(d);
                    if (!cc || !cc->state || cc->state->themeGuard) {
                        return;
                    }
                    if (!gtk_toggle_button_get_active(b)) {
                        cc->state->themeGuard = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        cc->state->themeGuard = false;
                        return;
                    }
                    cc->state->themeGuard = true;
                    for (size_t k = 0; k < cc->state->themeButtons.size(); ++k) {
                        const bool sel = (k == cc->idx);
                        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cc->state->themeButtons[k]), sel ? TRUE : FALSE);
                        gtk_widget_set_visible(cc->state->themeBadges[k], sel ? TRUE : FALSE);
                    }
                    cc->state->themeGuard = false;
                    applyModalThemeClass(cc->state->modal, cc->themeId);
                    if (cc->state->onApplyTheme) {
                        cc->state->onApplyTheme(cc->themeId);
                    }
                }),
                new ClickCtx{state, i, t.id}, +[](gpointer d, GClosure*) { delete static_cast<ClickCtx*>(d); },
                GConnectFlags(0));

        gtk_grid_attach(GTK_GRID(themeGrid), card, static_cast<gint>(i % 3), static_cast<gint>(i / 3), 1, 1);
    }
    gtk_box_append(GTK_BOX(themesSecBox), themeGrid);
    gtk_box_append(GTK_BOX(themesPage), themesSecBox);
    std::string themeKeywords =
            std::string("theme interface studio themes eclipse dark pro clair light ocean blue forest green sand "
                        "warm lavender purple color scheme ") +
            _("Appearance & UI") + " " + _("Theme & Interface") + " " +
            _("Choose from 6 studio themes with instant live workspace preview.");
    for (const auto& t: SERSIF_THEMES) {
        themeKeywords += std::string(" ") + _(t.title) + " " + _(t.badge);
    }
    registerSearchEntry(state, "themes", themesSecBox, themeKeywords);

    // 5-Option Toolbar Icon & Emoji Pack Switcher
    GtkWidget* iconPackSecBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget* iconHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* iconSec = makeSecLbl(_("Toolbar Icon & Emoji Pack"));
    gtk_widget_set_hexpand(iconSec, TRUE);
    GtkWidget* iconLivePill = gtk_label_new(_("Applies Live"));
    gtk_widget_add_css_class(iconLivePill, "sersif-pop-badge");
    gtk_box_append(GTK_BOX(iconHdrRow), iconSec);
    gtk_box_append(GTK_BOX(iconHdrRow), iconLivePill);
    gtk_box_append(GTK_BOX(iconPackSecBox), iconHdrRow);

    gtk_box_append(GTK_BOX(iconPackSecBox),
                   makeSubHint(_("Switch between crisp Apple SF Symbols-inspired icons, studio vector styles, and emoji packs.")));

    GtkWidget* iconPackGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(iconPackGrid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(iconPackGrid), 12);
    gtk_grid_set_column_homogeneous(GTK_GRID(iconPackGrid), TRUE);

    const auto& iconPacks = getSersifIconPacks();
    const std::string activePack = normalizeSersifIconPack(settings->getSersifIconPack());
    constexpr std::array<const char*, 5> PACK_PREVIEW_ICONS = {
            "srb-tool-pencil", "srb-tool-highlighter", "srb-tool-eraser", "srb-draw-rect", "sersif-settings"};

    std::string packKeywords = std::string("icon pack emoji toolbar style theme ") + _("Toolbar Icon & Emoji Pack") +
                               " " +
                               _("Switch between crisp Apple SF Symbols-inspired icons, studio vector styles, and emoji packs.") +
                               " ";
    for (size_t i = 0; i < iconPacks.size() && i < state->iconPackButtons.size(); ++i) {
        const auto& pack = iconPacks[i];
        const bool isActive = (activePack == pack.id);
        packKeywords += std::string(pack.id) + " " + pack.displayName + " " + pack.badge + " " + pack.description +
                        " " + _(pack.displayName) + " " + _(pack.badge) + " " + _(pack.description) + " ";

        GtkWidget* card = gtk_toggle_button_new();
        gtk_widget_set_can_focus(card, FALSE);
        gtk_widget_add_css_class(card, "sersif-iconpack-card");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(card), isActive ? TRUE : FALSE);

        GtkWidget* ov = gtk_overlay_new();
        GtkWidget* cv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

        GtkWidget* stripBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_add_css_class(stripBox, "sersif-iconpack-strip");
        gtk_widget_set_halign(stripBox, GTK_ALIGN_FILL);
        GtkWidget* stripInner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_halign(stripInner, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(stripInner, TRUE);
        for (const char* iconId: PACK_PREVIEW_ICONS) {
            gtk_box_append(GTK_BOX(stripInner), loadIconPackPreviewWidget(sp, pack.id, iconId));
        }
        gtk_box_append(GTK_BOX(stripBox), stripInner);

        GtkWidget* metaRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget* titleLbl = gtk_label_new(_(pack.displayName));
        gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
        setDirXAlign(titleLbl);
        gtk_widget_set_hexpand(titleLbl, TRUE);
        gtk_widget_add_css_class(titleLbl, "sersif-iconpack-title");
        GtkWidget* badgeLbl = gtk_label_new(_(pack.badge));
        gtk_widget_set_valign(badgeLbl, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(badgeLbl, "sersif-iconpack-badge");
        gtk_box_append(GTK_BOX(metaRow), titleLbl);
        gtk_box_append(GTK_BOX(metaRow), badgeLbl);

        GtkWidget* descLbl = makeSubHint(_(pack.description));

        gtk_box_append(GTK_BOX(cv), stripBox);
        gtk_box_append(GTK_BOX(cv), metaRow);
        gtk_box_append(GTK_BOX(cv), descLbl);
        gtk_container_add(GTK_CONTAINER(ov), cv);

        GtkWidget* ck = gtk_label_new("✓");
        gtk_widget_add_css_class(ck, "sersif-modal-check-badge");
        gtk_widget_set_halign(ck, GTK_ALIGN_END);
        gtk_widget_set_valign(ck, GTK_ALIGN_START);
        gtk_widget_set_margin_top(ck, 4);
        gtk_widget_set_margin_end(ck, 4);
        gtk_widget_set_no_show_all(ck, TRUE);
        gtk_widget_set_visible(ck, isActive ? TRUE : FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), ck);

        gtk_button_set_child(GTK_BUTTON(card), ov);
        state->iconPackButtons[i] = card;
        state->iconPackBadges[i] = ck;

        struct PackClickCtx {
            ModalSessionState* state;
            size_t idx;
            const char* packId;
        };
        g_signal_connect_data(
                card, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* pc = static_cast<PackClickCtx*>(d);
                    if (!pc || !pc->state || pc->state->iconPackGuard) {
                        return;
                    }
                    if (!gtk_toggle_button_get_active(b)) {
                        pc->state->iconPackGuard = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        pc->state->iconPackGuard = false;
                        return;
                    }
                    pc->state->iconPackGuard = true;
                    for (size_t k = 0; k < pc->state->iconPackButtons.size(); ++k) {
                        if (!pc->state->iconPackButtons[k]) {
                            continue;
                        }
                        const bool sel = (k == pc->idx);
                        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pc->state->iconPackButtons[k]),
                                                     sel ? TRUE : FALSE);
                        if (pc->state->iconPackBadges[k]) {
                            gtk_widget_set_visible(pc->state->iconPackBadges[k], sel ? TRUE : FALSE);
                        }
                    }
                    pc->state->iconPackGuard = false;
                    if (pc->state->onApplyIconPack) {
                        pc->state->onApplyIconPack(pc->packId);
                    } else if (pc->state->settings) {
                        pc->state->settings->setSersifIconPack(normalizeSersifIconPack(pc->packId));
                    }
                    refreshModalIcons(pc->state);
                }),
                new PackClickCtx{state, i, pack.id}, +[](gpointer d, GClosure*) { delete static_cast<PackClickCtx*>(d); },
                GConnectFlags(0));

        gtk_grid_attach(GTK_GRID(iconPackGrid), card, static_cast<gint>(i % 3), static_cast<gint>(i / 3), 1, 1);
    }
    gtk_box_append(GTK_BOX(iconPackSecBox), iconPackGrid);
    gtk_box_append(GTK_BOX(themesPage), iconPackSecBox);
    registerSearchEntry(state, "themes", iconPackSecBox, packKeywords);

    GtkWidget* uiLayoutCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(uiLayoutCard, "sersif-modal-card");
    gtk_box_append(
            GTK_BOX(uiLayoutCard),
            makeSwitchRow(_("Show Sidebar"), _("Toggle Explorer, page thumbnails, and layer controls."),
                          settings->isSidebarVisible(), [parent, settings](bool vis) {
                              if (parent && G_IS_ACTION_GROUP(parent)) {
                                  g_action_group_change_action_state(G_ACTION_GROUP(parent), "show-sidebar",
                                                                     g_variant_new_boolean(vis ? TRUE : FALSE));
                              } else {
                                  settings->setSidebarVisible(vis);
                              }
                          }));

    GtkWidget* posRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* posLbl = makeCardTitle(_("Sidebar Position"));
    gtk_widget_set_hexpand(posLbl, TRUE);
    gtk_box_append(GTK_BOX(posRow), posLbl);

    const bool sbRight = settings->isSidebarOnRight();
    GtkWidget* sbLeftBtn = gtk_radio_button_new_with_label(nullptr, _("Left"));
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(sbLeftBtn), FALSE);
    gtk_widget_set_can_focus(sbLeftBtn, FALSE);
    gtk_widget_add_css_class(sbLeftBtn, "sersif-pill-btn");
    GtkWidget* sbRightBtn = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(sbLeftBtn), _("Right"));
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(sbRightBtn), FALSE);
    gtk_widget_set_can_focus(sbRightBtn, FALSE);
    gtk_widget_add_css_class(sbRightBtn, "sersif-pill-btn");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sbRight ? sbRightBtn : sbLeftBtn), TRUE);

    struct SbSideCtx {
        ModalSessionState* state;
        bool rightSide;
    };
    for (auto [btn, rSide]: {std::pair{sbLeftBtn, false}, std::pair{sbRightBtn, true}}) {
        g_signal_connect_data(
                btn, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (gtk_toggle_button_get_active(b)) {
                        auto* ctx = static_cast<SbSideCtx*>(d);
                        if (ctx && ctx->state && ctx->state->settings) {
                            ctx->state->settings->setSidebarOnRight(ctx->rightSide);
                            if (ctx->state->onRefreshLayout) {
                                ctx->state->onRefreshLayout();
                            }
                        }
                    }
                }),
                new SbSideCtx{state, rSide}, +[](gpointer d, GClosure*) { delete static_cast<SbSideCtx*>(d); },
                GConnectFlags(0));
    }
    gtk_box_append(GTK_BOX(posRow), sbLeftBtn);
    gtk_box_append(GTK_BOX(posRow), sbRightBtn);
    gtk_box_append(GTK_BOX(uiLayoutCard), posRow);

    gtk_box_append(
            GTK_BOX(uiLayoutCard),
            makeSwitchRow(_("Show Annotation Toolbar"), _("Hide for a distraction-free board during presentations."),
                          settings->isToolbarVisible(), [parent, settings](bool vis) {
                              if (parent && G_IS_ACTION_GROUP(parent)) {
                                  g_action_group_change_action_state(G_ACTION_GROUP(parent), "show-toolbar",
                                                                     g_variant_new_boolean(vis ? TRUE : FALSE));
                              } else {
                                  settings->setToolbarVisible(vis);
                              }
                          }));
    gtk_box_append(GTK_BOX(uiLayoutCard),
                   makeSwitchRow(_("Show Menubar on Startup"), _("Display the top menu bar when launching Sersif Board."),
                                 settings->isMenubarVisible(), nullptr, &state->swMenubarVisible));
    gtk_box_append(GTK_BOX(uiLayoutCard),
                   makeSwitchRow(_("Show File Path in Titlebar"), nullptr, settings->isFilepathInTitlebarShown(), nullptr,
                                 &state->swTitleFilepath));
    gtk_box_append(GTK_BOX(uiLayoutCard),
                   makeSwitchRow(_("Show Page Number in Titlebar"), nullptr, settings->isPageNumberInTitlebarShown(),
                                 nullptr, &state->swTitlePageNum));
    gtk_box_append(GTK_BOX(uiLayoutCard),
                   makeSwitchRow(_("Show Page Drop Shadow"), _("Render subtle elevation around board pages."),
                                 settings->isShowPageShadow(), nullptr, &state->swPageShadow));
    gtk_box_append(GTK_BOX(themesPage), uiLayoutCard);
    registerSearchEntry(state, "themes", uiLayoutCard,
                        std::string("sidebar position left right annotation toolbar menubar startup filepath page number titlebar "
                                    "drop shadow ") +
                                _("Show Sidebar") + " " + _("Sidebar Position") + " " + _("Left") + " " + _("Right") +
                                " " + _("Show Annotation Toolbar") + " " + _("Show Menubar on Startup") + " " +
                                _("Show File Path in Titlebar") + " " + _("Show Page Number in Titlebar") + " " +
                                _("Show Page Drop Shadow"));

    GtkWidget* spotlightCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(spotlightCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(spotlightCard), makeCardTitle(_("Spotlight Mode (F8)")));
    gtk_box_append(GTK_BOX(spotlightCard),
                   makeSubHint(_("Focus audience attention with a soft radial spotlight following the pointer.")));
    state->scaleSpotlightRadius = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 60.0, 360.0, 5.0);
    gtk_widget_set_size_request(state->scaleSpotlightRadius, 210, -1);
    gtk_scale_set_digits(GTK_SCALE(state->scaleSpotlightRadius), 0);
    gtk_range_set_value(GTK_RANGE(state->scaleSpotlightRadius), settings->getSpotlightRadius());
    gtk_box_append(GTK_BOX(spotlightCard), makeLabeledRow(_("Spotlight Radius (px)"), state->scaleSpotlightRadius));

    state->scaleSpotlightDim = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.25, 0.92, 0.05);
    gtk_widget_set_size_request(state->scaleSpotlightDim, 210, -1);
    gtk_scale_set_digits(GTK_SCALE(state->scaleSpotlightDim), 2);
    gtk_range_set_value(GTK_RANGE(state->scaleSpotlightDim), settings->getSpotlightDimOpacity());
    gtk_box_append(GTK_BOX(spotlightCard), makeLabeledRow(_("Background Dim Opacity"), state->scaleSpotlightDim));
    gtk_box_append(GTK_BOX(themesPage), spotlightCard);
    registerSearchEntry(state, "themes", spotlightCard,
                        std::string("spotlight mode f8 radius dim opacity focus presentation pointer ") +
                                _("Spotlight Mode (F8)") + " " + _("Spotlight Radius (px)") + " " +
                                _("Background Dim Opacity"));

    GtkWidget* langCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(langCard, "sersif-modal-card");
    GtkWidget* langBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    state->languageConfig = std::make_unique<LanguageConfigGui>(GTK_BOX(langBox), settings);
    gtk_box_append(GTK_BOX(langCard), makeLabeledRow(_("Interface Language (restart to apply)"), langBox));
    gtk_box_append(GTK_BOX(themesPage), langCard);
    registerSearchEntry(state, "themes", langCard,
                        std::string("interface language locale translation arabic french english ") +
                                _("Interface Language (restart to apply)") + " " + _("System Default"));

    GtkWidget* updateCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(updateCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(updateCard),
                   makeSwitchRow(_("Automatically check for updates on startup"), nullptr,
                                 settings->isCheckForUpdatesOnStartup(), nullptr, &state->swCheckForUpdates));
    GtkWidget* checkUpdatesBtn = gtk_button_new_with_label(_("Check for Updates Now"));
    gtk_widget_set_can_focus(checkUpdatesBtn, FALSE);
    gtk_widget_set_halign(checkUpdatesBtn, GTK_ALIGN_START);
    gtk_widget_add_css_class(checkUpdatesBtn, "sersif-modal-cfg-btn");
    g_signal_connect(checkUpdatesBtn, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         Control* c = st ? st->control : nullptr;
                         commitAndCloseModal(st);
                         if (c) {
                             c->checkForUpdates(true);
                         }
                     }),
                     state);
    gtk_box_append(GTK_BOX(updateCard), checkUpdatesBtn);
    gtk_box_append(GTK_BOX(themesPage), updateCard);
    registerSearchEntry(state, "themes", updateCard,
                        std::string("updates check startup version release ") +
                                _("Automatically check for updates on startup") + " " + _("Check for Updates Now"));

    GtkWidget* mktCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(mktCard, "sersif-modal-card");
    const std::string defaultMktUrl(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
    const std::string currentMktUrl =
            settings->getMarketplaceCatalogUrl().empty() ? defaultMktUrl : settings->getMarketplaceCatalogUrl();
    GtkWidget* mktRowBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_hexpand(mktRowBox, TRUE);
    state->entryMarketplaceUrl = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(state->entryMarketplaceUrl), currentMktUrl.c_str());
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->entryMarketplaceUrl), defaultMktUrl.c_str());
    gtk_widget_set_hexpand(state->entryMarketplaceUrl, TRUE);
    gtk_box_append(GTK_BOX(mktRowBox), state->entryMarketplaceUrl);

    GtkWidget* resetMktBtn = gtk_button_new_with_label(_("Reset to Defaults"));
    gtk_widget_set_can_focus(resetMktBtn, FALSE);
    gtk_widget_add_css_class(resetMktBtn, "sersif-modal-cfg-btn");
    g_signal_connect(resetMktBtn, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* entry = GTK_ENTRY(d);
                         if (entry) {
                             const std::string defUrl(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
                             gtk_entry_set_text(entry, defUrl.c_str());
                         }
                     }),
                     state->entryMarketplaceUrl);
    gtk_box_append(GTK_BOX(mktRowBox), resetMktBtn);

    gtk_box_append(GTK_BOX(mktCard), makeLabeledRow(_("Sersif Marketplace Registry URL (VPS)"), mktRowBox));
    gtk_box_append(GTK_BOX(themesPage), mktCard);
    registerSearchEntry(state, "themes", mktCard,
                        std::string("extensions marketplace vps registry catalog url store ") +
                                _("Sersif Marketplace Registry URL (VPS)"));

    gtk_box_append(GTK_BOX(pagesHost), themesPage);
    state->categories.push_back(CategoryPageMeta{"themes", themesPage, themesSearchHdr, navBtns[0], {}});

    // =========================================================================
    // TAB 2: TOOLBAR TOOLS VISIBILITY MANAGER ("tools")
    // =========================================================================
    GtkWidget* toolsPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_add_css_class(toolsPage, "sersif-modal-page");
    GtkWidget* toolsSearchHdr = makeSearchCatHeader(_("TOOLBAR TOOLS"));
    gtk_box_append(GTK_BOX(toolsPage), toolsSearchHdr);

    GtkWidget* toolsSecHdr = makeSecLbl(_("Toolbar Tools Visibility"));
    gtk_box_append(GTK_BOX(toolsPage), toolsSecHdr);

    GtkWidget* toolsSummaryCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(toolsSummaryCard, "sersif-modal-card");

    GtkWidget* toolsTopRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* toolsInfoCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_hexpand(toolsInfoCol, TRUE);
    state->toolsSummaryLbl = gtk_label_new("");
    gtk_widget_set_halign(state->toolsSummaryLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(state->toolsSummaryLbl, "sersif-pop-inline-lbl");
    gtk_box_append(GTK_BOX(toolsInfoCol), state->toolsSummaryLbl);
    gtk_box_append(GTK_BOX(toolsInfoCol),
                   makeSubHint(_("Show or hide any tool on the toolbar live — including hidden geometry, snapping, "
                                 "shapes, text, and audio tools.")));
    gtk_box_append(GTK_BOX(toolsTopRow), toolsInfoCol);

    GtkWidget* resetToolsBtn = gtk_button_new_with_label(_("Reset to Defaults"));
    gtk_widget_set_can_focus(resetToolsBtn, FALSE);
    gtk_widget_set_valign(resetToolsBtn, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(resetToolsBtn, "sersif-modal-cfg-btn");
    gtk_box_append(GTK_BOX(toolsTopRow), resetToolsBtn);
    gtk_box_append(GTK_BOX(toolsSummaryCard), toolsTopRow);

    GtkWidget* filterRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* filterLbl = gtk_label_new(_("Filter:"));
    gtk_widget_add_css_class(filterLbl, "sersif-pen-sub");
    gtk_widget_set_valign(filterLbl, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(filterRow), filterLbl);

    const std::array<std::pair<const char*, ToolFilterMode>, 3> filterDefs = {{
            {N_("All"), ToolFilterMode::ALL},
            {N_("Visible"), ToolFilterMode::VISIBLE},
            {N_("Hidden"), ToolFilterMode::HIDDEN},
    }};
    GtkRadioButton* filterGroup = nullptr;
    for (size_t i = 0; i < filterDefs.size(); ++i) {
        GtkWidget* fb = gtk_radio_button_new_with_label_from_widget(filterGroup, _(filterDefs[i].first));
        filterGroup = GTK_RADIO_BUTTON(fb);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(fb), FALSE);
        gtk_widget_set_can_focus(fb, FALSE);
        gtk_widget_add_css_class(fb, "sersif-pill-btn");
        state->toolFilterBtns[i] = fb;
        if (i == 0) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fb), TRUE);
        }
        struct FilterCtx {
            ModalSessionState* state;
            ToolFilterMode mode;
        };
        g_signal_connect_data(
                fb, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (!gtk_toggle_button_get_active(b)) {
                        return;
                    }
                    auto* fc = static_cast<FilterCtx*>(d);
                    if (!fc || !fc->state) {
                        return;
                    }
                    fc->state->toolFilterMode = fc->mode;
                    applyToolsBrowseFilter(fc->state);
                }),
                new FilterCtx{state, filterDefs[i].second},
                +[](gpointer d, GClosure*) { delete static_cast<FilterCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(filterRow), fb);
    }
    gtk_box_append(GTK_BOX(toolsSummaryCard), filterRow);
    gtk_box_append(GTK_BOX(toolsPage), toolsSummaryCard);

    MainWindow* mainWin = control->getWindow();
    const ToolbarData* activeToolbarData = mainWin ? mainWin->getSelectedToolbar() : nullptr;
    const auto& allTools = ToolbarToolsCatalog::getAllTools();
    const bool audioEnabled = (control->getAudioController() != nullptr);

    std::string currentCatId;
    for (const auto& meta: allTools) {
        if (currentCatId != meta.categoryId) {
            currentCatId = meta.categoryId;
            GtkWidget* groupHdr = gtk_label_new(_(meta.categoryLabel));
            gtk_widget_set_halign(groupHdr, GTK_ALIGN_START);
            setDirXAlign(groupHdr);
            gtk_widget_add_css_class(groupHdr, "sersif-pop-section");
            gtk_widget_set_margin_top(groupHdr, 6);
            gtk_box_append(GTK_BOX(toolsPage), groupHdr);
            state->toolGroups.push_back(ToolGroupSection{currentCatId, groupHdr, {}});
        }

        const bool isVisible = ToolbarToolsCatalog::isToolVisibleOnToolbar(meta.id, activeToolbarData, settings);

        GtkWidget* rowCard = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
        gtk_widget_add_css_class(rowCard, "sersif-tool-row");

        GtkWidget* iconW = nullptr;
        if (meta.iconName == nullptr) {
            iconW = ColorIcon::newColorWheelGtkImage(Colors::gray, 24);
        } else {
            iconW = gtk_image_new_from_icon_name(meta.iconName, GTK_ICON_SIZE_LARGE_TOOLBAR);
            gtk_image_set_pixel_size(GTK_IMAGE(iconW), 24);
            state->toolPreviewImages.emplace_back(iconW, meta.iconName);
        }
        gtk_widget_set_valign(iconW, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(rowCard), iconW);

        GtkWidget* infoCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_hexpand(infoCol, TRUE);

        GtkWidget* titleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* nameLbl = gtk_label_new(_(meta.displayName));
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        setDirXAlign(nameLbl);
        gtk_widget_add_css_class(nameLbl, "sersif-pop-inline-lbl");
        gtk_box_append(GTK_BOX(titleRow), nameLbl);

        const char* barText = N_("Drawing Bar");
        if (std::string_view(meta.defaultToolbar) == "toolbarTop1") {
            barText = N_("Top Bar");
        } else if (std::string_view(meta.defaultToolbar) == "toolbarBottom1") {
            barText = N_("Bottom Bar");
        }
        GtkWidget* barPill = gtk_label_new(_(barText));
        gtk_widget_set_valign(barPill, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(barPill, "sersif-tool-badge");
        gtk_box_append(GTK_BOX(titleRow), barPill);

        GtkWidget* statusPill = gtk_label_new("");
        gtk_widget_set_valign(statusPill, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(titleRow), statusPill);

        if (meta.requiresAudio && !audioEnabled) {
            GtkWidget* audioPill = gtk_label_new(_("Audio Off"));
            gtk_widget_set_valign(audioPill, GTK_ALIGN_CENTER);
            gtk_widget_add_css_class(audioPill, "sersif-tool-badge");
            gtk_box_append(GTK_BOX(titleRow), audioPill);
        }

        gtk_box_append(GTK_BOX(infoCol), titleRow);
        gtk_box_append(GTK_BOX(infoCol), makeSubHint(_(meta.description)));
        gtk_box_append(GTK_BOX(rowCard), infoCol);

        GtkWidget* sw = gtk_switch_new();
        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
        gtk_switch_set_active(GTK_SWITCH(sw), isVisible ? TRUE : FALSE);
        gtk_box_append(GTK_BOX(rowCard), sw);

        const size_t rowIdx = state->toolRows.size();
        ToolRowEntry rowEntry{meta.id, meta.categoryId, rowCard, statusPill, sw, isVisible};
        updateToolRowStatusBadge(rowEntry, isVisible);
        state->toolRows.push_back(std::move(rowEntry));
        if (!state->toolGroups.empty()) {
            state->toolGroups.back().toolIndices.push_back(rowIdx);
        }

        struct ToolToggleCtx {
            ModalSessionState* state;
            size_t rowIdx;
        };
        g_signal_connect_data(
                sw, "notify::active",
                G_CALLBACK(+[](GObject* s, GParamSpec*, gpointer d) {
                    auto* tc = static_cast<ToolToggleCtx*>(d);
                    if (!tc || !tc->state || tc->state->toolsSyncGuard) {
                        return;
                    }
                    ModalSessionState* st = tc->state;
                    if (tc->rowIdx >= st->toolRows.size() || !st->settings) {
                        return;
                    }
                    const bool active = (gtk_switch_get_active(GTK_SWITCH(s)) == TRUE);
                    auto& entry = st->toolRows[tc->rowIdx];
                    st->settings->setToolbarToolVisibilityOverride(entry.id, active);
                    updateToolRowStatusBadge(entry, active);
                    updateToolsSummaryLabel(st);
                    if (st->onReloadToolbars) {
                        st->onReloadToolbars();
                    }
                }),
                new ToolToggleCtx{state, rowIdx},
                +[](gpointer d, GClosure*) { delete static_cast<ToolToggleCtx*>(d); }, GConnectFlags(0));

        gtk_box_append(GTK_BOX(toolsPage), rowCard);
        registerSearchEntry(state, "tools", rowCard,
                            std::string(meta.displayName) + " " + meta.description + " " + meta.categoryLabel + " " +
                                    meta.id + " " + _(meta.displayName) + " " + _(meta.description) + " " +
                                    _(meta.categoryLabel) + " " + _(barText) + " " + _("Toolbar Tools"));
    }

    updateToolsSummaryLabel(state);

    g_signal_connect(
            resetToolsBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                auto* st = static_cast<ModalSessionState*>(d);
                if (!st || !st->settings) {
                    return;
                }
                st->settings->resetToolbarToolVisibilityOverrides();
                MainWindow* win = st->control ? st->control->getWindow() : nullptr;
                const ToolbarData* activeTb = win ? win->getSelectedToolbar() : nullptr;
                st->toolsSyncGuard = true;
                for (auto& entry: st->toolRows) {
                    const bool vis = ToolbarToolsCatalog::isToolVisibleOnToolbar(entry.id, activeTb, st->settings);
                    if (entry.switchWidget) {
                        gtk_switch_set_active(GTK_SWITCH(entry.switchWidget), vis ? TRUE : FALSE);
                    }
                    updateToolRowStatusBadge(entry, vis);
                }
                st->toolsSyncGuard = false;
                updateToolsSummaryLabel(st);
                if (st->onReloadToolbars) {
                    st->onReloadToolbars();
                }
                applySettingsSearch(st);
            }),
            state);

    gtk_box_append(GTK_BOX(pagesHost), toolsPage);
    state->categories.push_back(
            CategoryPageMeta{"tools", toolsPage, toolsSearchHdr, navBtns[1], {toolsSecHdr, toolsSummaryCard}});

    // =========================================================================
    // TAB 3: STYLUS & INPUT ("stylus")
    // =========================================================================
    GtkWidget* penPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(penPage, "sersif-modal-page");
    GtkWidget* penSearchHdr = makeSearchCatHeader(_("STYLUS & INPUT"));
    gtk_box_append(GTK_BOX(penPage), penSearchHdr);
    GtkWidget* penSecHdr = makeSecLbl(_("Stroke Stabilizer & Pressure Sensitivity"));
    gtk_box_append(GTK_BOX(penPage), penSecHdr);

    GtkWidget* smoothCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(smoothCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(smoothCard), makeCardTitle(_("Stroke Smoothing Presets")));
    gtk_box_append(GTK_BOX(smoothCard),
                   makeSubHint(_("Select a smoothing preset or fine-tune stabilizer parameters below:")));

    GtkWidget* pillRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(pillRow), TRUE);
    struct SmoothPreset {
        const char* label;
        StrokeStabilizer::AveragingMethod avg;
        StrokeStabilizer::Preprocessor pre;
        size_t buf;
        double sigma;
        double deadzone;
        double drag;
        double mass;
        bool cusp;
        bool fin;
    };
    const std::array<SmoothPreset, 4> presets = {{
            {N_("Direct (Raw)"), StrokeStabilizer::AveragingMethod::NONE, StrokeStabilizer::Preprocessor::NONE, 2, 0.30,
             0.60, 0.25, 2.5, true, true},
            {N_("Smooth Writing"), StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN,
             StrokeStabilizer::Preprocessor::NONE, 3, 0.65, 0.80, 0.30, 3.2, true, true},
            {N_("Calligraphy"), StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN,
             StrokeStabilizer::Preprocessor::INERTIA, 7, 1.80, 1.00, 0.42, 4.0, true, true},
            {N_("Math & Diagrams"), StrokeStabilizer::AveragingMethod::ARITHMETIC, StrokeStabilizer::Preprocessor::NONE,
             2, 0.55, 0.70, 0.28, 3.0, true, true},
    }};
    size_t activePreset = 1;
    {
        const auto curAvg = settings->getStabilizerAveragingMethod();
        const auto curPre = settings->getStabilizerPreprocessor();
        if (curAvg == StrokeStabilizer::AveragingMethod::NONE && curPre == StrokeStabilizer::Preprocessor::NONE) {
            activePreset = 0;
        } else if (curAvg == StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN &&
                   curPre == StrokeStabilizer::Preprocessor::INERTIA) {
            activePreset = 2;
        } else if (curAvg == StrokeStabilizer::AveragingMethod::ARITHMETIC) {
            activePreset = 3;
        }
    }

    // Fine stabilizer widgets created before preset callbacks so preset selection updates them
    state->cbStabAvg = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabAvg), _("None"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabAvg), _("Arithmetic"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabAvg), _("Velocity Gaussian"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbStabAvg), static_cast<gint>(settings->getStabilizerAveragingMethod()));

    state->cbStabPre = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabPre), _("None"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabPre), _("Deadzone"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStabPre), _("Inertia"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbStabPre), static_cast<gint>(settings->getStabilizerPreprocessor()));

    state->spStabBuf = gtk_spin_button_new_with_range(1, 50, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spStabBuf), static_cast<double>(settings->getStabilizerBuffersize()));
    state->spStabSigma = gtk_spin_button_new_with_range(0.1, 10.0, 0.1);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spStabSigma), 2);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spStabSigma), settings->getStabilizerSigma());
    state->spStabDeadzone = gtk_spin_button_new_with_range(0.1, 20.0, 0.1);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spStabDeadzone), 2);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spStabDeadzone), settings->getStabilizerDeadzoneRadius());
    state->spStabDrag = gtk_spin_button_new_with_range(0.0, 1.0, 0.05);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spStabDrag), 2);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spStabDrag), settings->getStabilizerDrag());
    state->spStabMass = gtk_spin_button_new_with_range(0.5, 30.0, 0.5);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spStabMass), 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spStabMass), settings->getStabilizerMass());

    GtkRadioButton* smoothGroup = nullptr;
    for (size_t i = 0; i < presets.size(); ++i) {
        GtkWidget* pb = gtk_radio_button_new_with_label_from_widget(smoothGroup, _(presets[i].label));
        smoothGroup = GTK_RADIO_BUTTON(pb);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(pb), FALSE);
        gtk_widget_set_can_focus(pb, FALSE);
        gtk_widget_add_css_class(pb, "sersif-pill-btn");
        state->stabilizerPresetBtns[i] = pb;
        if (i == activePreset) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pb), TRUE);
        }
        struct SmoothCtx {
            ModalSessionState* state;
            SmoothPreset p;
        };
        g_signal_connect_data(
                pb, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (!gtk_toggle_button_get_active(b)) {
                        return;
                    }
                    auto* ctx = static_cast<SmoothCtx*>(d);
                    if (!ctx || !ctx->state || ctx->state->stabilizerSyncGuard) {
                        return;
                    }
                    ModalSessionState* st = ctx->state;
                    st->stabilizerSyncGuard = true;
                    gtk_combo_box_set_active(GTK_COMBO_BOX(st->cbStabAvg), static_cast<gint>(ctx->p.avg));
                    gtk_combo_box_set_active(GTK_COMBO_BOX(st->cbStabPre), static_cast<gint>(ctx->p.pre));
                    gtk_spin_button_set_value(GTK_SPIN_BUTTON(st->spStabBuf), static_cast<double>(ctx->p.buf));
                    gtk_spin_button_set_value(GTK_SPIN_BUTTON(st->spStabSigma), ctx->p.sigma);
                    gtk_spin_button_set_value(GTK_SPIN_BUTTON(st->spStabDeadzone), ctx->p.deadzone);
                    gtk_spin_button_set_value(GTK_SPIN_BUTTON(st->spStabDrag), ctx->p.drag);
                    gtk_spin_button_set_value(GTK_SPIN_BUTTON(st->spStabMass), ctx->p.mass);
                    if (st->swStabCusp) {
                        gtk_switch_set_active(GTK_SWITCH(st->swStabCusp), ctx->p.cusp ? TRUE : FALSE);
                    }
                    if (st->swStabFinalize) {
                        gtk_switch_set_active(GTK_SWITCH(st->swStabFinalize), ctx->p.fin ? TRUE : FALSE);
                    }
                    st->stabilizerSyncGuard = false;
                    updateStabilizerOptionsUi(st);
                }),
                new SmoothCtx{state, presets[i]}, +[](gpointer d, GClosure*) { delete static_cast<SmoothCtx*>(d); },
                GConnectFlags(0));
        gtk_box_append(GTK_BOX(pillRow), pb);
    }
    gtk_box_append(GTK_BOX(smoothCard), pillRow);

    GtkWidget* stabGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(stabGrid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(stabGrid), 14);
    gtk_grid_set_column_homogeneous(GTK_GRID(stabGrid), TRUE);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Averaging Method"), state->cbStabAvg), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Preprocessor"), state->cbStabPre), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Buffer Size"), state->spStabBuf), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Sigma"), state->spStabSigma), 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Deadzone Radius"), state->spStabDeadzone), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Drag"), state->spStabDrag), 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(stabGrid), makeLabeledRow(_("Mass"), state->spStabMass), 0, 3, 1, 1);
    gtk_box_append(GTK_BOX(smoothCard), stabGrid);

    gtk_box_append(GTK_BOX(smoothCard),
                   makeSwitchRow(_("Enable Cusp Detection"), _("Preserve sharp corners when using deadzone smoothing."),
                                 settings->getStabilizerCuspDetection(), nullptr, &state->swStabCusp));
    gtk_box_append(GTK_BOX(smoothCard),
                   makeSwitchRow(_("Finalize Stroke Ending"), _("Prevent clipped stroke tails during fast writing."),
                                 settings->getStabilizerFinalizeStroke(), nullptr, &state->swStabFinalize));

    g_signal_connect(state->cbStabAvg, "changed",
                     G_CALLBACK(+[](GtkComboBox*, gpointer d) { updateStabilizerOptionsUi(static_cast<ModalSessionState*>(d)); }),
                     state);
    g_signal_connect(state->cbStabPre, "changed",
                     G_CALLBACK(+[](GtkComboBox*, gpointer d) { updateStabilizerOptionsUi(static_cast<ModalSessionState*>(d)); }),
                     state);
    updateStabilizerOptionsUi(state);
    gtk_box_append(GTK_BOX(penPage), smoothCard);
    registerSearchEntry(state, "stylus", smoothCard,
                        std::string("stroke smoothing presets direct raw calligraphy math diagrams stabilizer averaging buffer "
                                    "sigma deadzone drag mass cusp finalize ") +
                                _("Stylus & Input") + " " + _("Stroke Stabilizer & Pressure Sensitivity") + " " +
                                _("Stroke Smoothing Presets") + " " + _("Averaging Method") + " " +
                                _("Preprocessor") + " " + _("Buffer Size") + " " + _("Deadzone Radius") + " " +
                                _("Enable Cusp Detection") + " " + _("Finalize Stroke Ending"));

    GtkWidget* pressureCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(pressureCard, "sersif-modal-card");
    gtk_box_append(
            GTK_BOX(pressureCard),
            makeSwitchRow(
                    _("Stylus Pressure Sensitivity"), _("Vary stroke width naturally based on pen pressure."),
                    settings->isPressureSensitivity(),
                    [state](bool) { updatePressureSensitivityUi(state); }, &state->swPressureSens));
    gtk_box_append(
            GTK_BOX(pressureCard),
            makeSwitchRow(
                    _("Infer Pressure from Speed"), _("Simulate pressure variation for mice or non-pressure styluses."),
                    settings->isPressureGuessingEnabled(),
                    [state](bool) { updatePressureSensitivityUi(state); }, &state->swPressureInfer));

    state->pressureScaleBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    state->scaleMinPressure = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.01, 1.0, 0.01);
    gtk_widget_set_size_request(state->scaleMinPressure, 200, -1);
    gtk_range_set_value(GTK_RANGE(state->scaleMinPressure), settings->getMinimumPressure());
    state->scalePressureMult = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.1, 3.0, 0.05);
    gtk_widget_set_size_request(state->scalePressureMult, 200, -1);
    gtk_range_set_value(GTK_RANGE(state->scalePressureMult), settings->getPressureMultiplier());
    gtk_box_append(GTK_BOX(state->pressureScaleBox), makeLabeledRow(_("Minimum Pressure"), state->scaleMinPressure));
    gtk_box_append(GTK_BOX(state->pressureScaleBox), makeLabeledRow(_("Pressure Multiplier"), state->scalePressureMult));
    gtk_box_append(GTK_BOX(pressureCard), state->pressureScaleBox);
    updatePressureSensitivityUi(state);
    gtk_box_append(GTK_BOX(penPage), pressureCard);
    registerSearchEntry(state, "stylus", pressureCard,
                        std::string("stylus pressure sensitivity infer speed minimum multiplier pen ") +
                                _("Stylus Pressure Sensitivity") + " " + _("Infer Pressure from Speed") + " " +
                                _("Minimum Pressure") + " " + _("Pressure Multiplier"));

    GtkWidget* inputCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(inputCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(inputCard),
                   makeSwitchRow(_("Touch Drawing"), _("Allow finger drawing directly on touchscreens."),
                                 settings->getTouchDrawingEnabled(), nullptr, &state->swTouchDrawing));
    gtk_box_append(GTK_BOX(inputCard),
                   makeSwitchRow(_("Highlight Cursor Position"), _("Show a visible halo around the pointer for audiences."),
                                 settings->isHighlightPosition(), nullptr, &state->swHighlightPos));

    state->cbStylusCursor = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStylusCursor), _("None"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStylusCursor), _("Dot"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStylusCursor), _("Big"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbStylusCursor), _("Arrow"));
    {
        int idx = 1;
        switch (settings->getStylusCursorType()) {
            case STYLUS_CURSOR_NONE:
                idx = 0;
                break;
            case STYLUS_CURSOR_BIG:
                idx = 2;
                break;
            case STYLUS_CURSOR_ARROW:
                idx = 3;
                break;
            case STYLUS_CURSOR_DOT:
            default:
                idx = 1;
                break;
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbStylusCursor), idx);
    }
    gtk_box_append(GTK_BOX(inputCard), makeLabeledRow(_("Stylus Cursor Type"), state->cbStylusCursor));

    state->cbEraserVis = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbEraserVis), _("Never"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbEraserVis), _("Always"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbEraserVis), _("Hover"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbEraserVis), _("Touch"));
    {
        int idx = 1;
        switch (settings->getEraserVisibility()) {
            case ERASER_VISIBILITY_NEVER:
                idx = 0;
                break;
            case ERASER_VISIBILITY_HOVER:
                idx = 2;
                break;
            case ERASER_VISIBILITY_TOUCH:
                idx = 3;
                break;
            case ERASER_VISIBILITY_ALWAYS:
            default:
                idx = 1;
                break;
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbEraserVis), idx);
    }
    gtk_box_append(GTK_BOX(inputCard), makeLabeledRow(_("Eraser Cursor Visibility"), state->cbEraserVis));
    gtk_box_append(GTK_BOX(penPage), inputCard);
    registerSearchEntry(state, "stylus", inputCard,
                        std::string("touch drawing highlight cursor position halo stylus cursor dot big arrow eraser visibility ") +
                                _("Touch Drawing") + " " + _("Highlight Cursor Position") + " " +
                                _("Stylus Cursor Type") + " " + _("Eraser Cursor Visibility"));

    GtkWidget* proInkCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(proInkCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(proInkCard), makeCardTitle(_("Pro Ink Engine")));
    gtk_box_append(GTK_BOX(proInkCard),
                   makeSwitchRow(_("Adaptive Stroke Smoothing (One-Euro)"),
                                 _("Velocity-aware filtering that removes jitter while preserving fast curves."),
                                 settings->isProInkSmoothingEnabled(), nullptr, &state->swProInkSmoothing));
    gtk_box_append(GTK_BOX(proInkCard),
                   makeSwitchRow(_("Predictive Ink Preview"),
                                 _("Render a low-latency forward tip preview while writing fast."),
                                 settings->isPredictiveInkEnabled(), nullptr, &state->swPredictiveInk));
    gtk_box_append(GTK_BOX(proInkCard),
                   makeSwitchRow(_("Calligraphy Tapered Endings"),
                                 _("Smoothly taper pen stroke entry and exit endings."),
                                 settings->isCalligraphyTaperEnabled(), nullptr, &state->swCalligraphyTaper));
    gtk_box_append(GTK_BOX(proInkCard),
                   makeSwitchRow(_("Stylus Tilt Width Modulation"),
                                 _("Vary stroke thickness dynamically using stylus X/Y tilt axes."),
                                 settings->isTiltSensitivityEnabled(), nullptr, &state->swTiltSensitivity));
    gtk_box_append(GTK_BOX(penPage), proInkCard);
    registerSearchEntry(state, "stylus", proInkCard,
                        std::string("pro ink engine adaptive stroke smoothing one-euro predictive ink calligraphy taper tilt "
                                    "sensitivity ") +
                                _("Pro Ink Engine") + " " + _("Adaptive Stroke Smoothing (One-Euro)") + " " +
                                _("Predictive Ink Preview") + " " + _("Calligraphy Tapered Endings") + " " +
                                _("Stylus Tilt Width Modulation"));

    gtk_box_append(GTK_BOX(pagesHost), penPage);
    state->categories.push_back(CategoryPageMeta{"stylus", penPage, penSearchHdr, navBtns[2], {penSecHdr}});

    // =========================================================================
    // TAB 3: CANVAS & PALETTE ("palette")
    // =========================================================================
    GtkWidget* palettePage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(palettePage, "sersif-modal-page");
    GtkWidget* paletteSearchHdr = makeSearchCatHeader(_("CANVAS & PALETTE"));
    gtk_box_append(GTK_BOX(palettePage), paletteSearchHdr);
    GtkWidget* paletteSecHdr = makeSecLbl(_("Color Palettes, Display Calibration & Page Layout"));
    gtk_box_append(GTK_BOX(palettePage), paletteSecHdr);

    GtkWidget* palCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(palCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(palCard), makeCardTitle(_("Color Palette")));
    state->paletteTab = std::make_unique<SettingsDialogPaletteTab>(
            sp, std::vector<fs::path>{Util::getBuiltInPaletteDirectoryPath(), Util::getCustomPaletteDirectoryPath()});
    state->paletteTab->renderPaletteTab(control->getPalette().getFilePath());
    GtkWidget* palPanel = state->paletteTab->getPanel();
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(palPanel), 380);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(palPanel), 230);
    gtk_widget_set_hexpand(palPanel, TRUE);
    gtk_box_append(GTK_BOX(palCard), palPanel);
    gtk_box_append(GTK_BOX(palettePage), palCard);
    registerSearchEntry(state, "palette", palCard,
                        std::string("color palette gpl custom palette swatches ") + _("Canvas & Palette") + " " +
                                _("Color Palette"));

    GtkWidget* dpiCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(dpiCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(dpiCard), makeCardTitle(_("Display DPI & 100% Zoom Calibration")));

    state->callib = zoomcallib_new();
    gtk_box_append(GTK_BOX(dpiCard), state->callib);

    state->cbAutoDpi = gtk_check_button_new_with_label(_("Detect display DPI automatically"));
    state->sliderDpi = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 50, 400, 1);
    gtk_scale_set_value_pos(GTK_SCALE(state->sliderDpi), GTK_POS_RIGHT);
    gtk_widget_set_hexpand(state->sliderDpi, TRUE);

    g_signal_connect(state->sliderDpi, "value-changed",
                     G_CALLBACK(+[](GtkRange* range, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         const int val = round_cast<int>(gtk_range_get_value(range));
                         st->dpi = val;
                         if (st->callib) {
                             zoomcallib_set_val(ZOOM_CALLIB(st->callib), val);
                         }
                     }),
                     state);
    g_signal_connect(state->cbAutoDpi, "toggled",
                     G_CALLBACK(+[](GtkToggleButton* btn, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         const bool autoOn = gtk_toggle_button_get_active(btn) == TRUE;
                         gtk_widget_set_sensitive(st->sliderDpi, !autoOn);
                         if (autoOn) {
                             auto detected = srb::util::gtk::getWidgetDPI(st->sliderDpi);
                             gtk_range_set_value(GTK_RANGE(st->sliderDpi),
                                                 detected.value_or(Util::DPI_NORMALIZATION_FACTOR));
                         }
                     }),
                     state);

    if (const int savedDpi = settings->getDisplayDpi(); savedDpi == -1) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(state->cbAutoDpi), TRUE);
        g_signal_connect(state->sliderDpi, "realize", G_CALLBACK(+[](GtkWidget* sl, gpointer) {
                             auto detected = srb::util::gtk::getWidgetDPI(sl);
                             gtk_range_set_value(GTK_RANGE(sl), detected.value_or(Util::DPI_NORMALIZATION_FACTOR));
                         }),
                         nullptr);
        state->dpi = Util::DPI_NORMALIZATION_FACTOR;
    } else {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(state->cbAutoDpi), FALSE);
        state->dpi = savedDpi;
    }
    gtk_range_set_value(GTK_RANGE(state->sliderDpi), state->dpi);
    zoomcallib_set_val(ZOOM_CALLIB(state->callib), state->dpi);
    gtk_widget_set_sensitive(state->sliderDpi,
                             gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(state->cbAutoDpi)) == FALSE);

    gtk_box_append(GTK_BOX(dpiCard), state->cbAutoDpi);
    gtk_box_append(GTK_BOX(dpiCard), makeLabeledRow(_("Display DPI"), state->sliderDpi));
    gtk_box_append(GTK_BOX(palettePage), dpiCard);
    registerSearchEntry(state, "palette", dpiCard,
                        std::string("display dpi zoom calibration 100% screen resolution ") +
                                _("Display DPI & 100% Zoom Calibration") + " " + _("Detect display DPI automatically") +
                                " " + _("Display DPI"));

    GtkWidget* spaceCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(spaceCard, "sersif-modal-card");
    gtk_box_append(
            GTK_BOX(spaceCard),
            makeSwitchRow(
                    _("Unlimited Scrolling"), _("Allow scrolling freely beyond page margins."),
                    settings->getUnlimitedScrolling(),
                    [state](bool) { updateSpacingSensitivityUi(state); }, &state->swUnlimitedScroll));
    gtk_box_append(
            GTK_BOX(spaceCard),
            makeSwitchRow(
                    _("Add Vertical Margin Space"), nullptr, settings->getAddVerticalSpace(),
                    [state](bool) { updateSpacingSensitivityUi(state); }, &state->swVertSpace));

    state->spVertAbove = gtk_spin_button_new_with_range(0, 5000, 10);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spVertAbove), settings->getAddVerticalSpaceAmountAbove());
    state->spVertBelow = gtk_spin_button_new_with_range(0, 5000, 10);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spVertBelow), settings->getAddVerticalSpaceAmountBelow());

    GtkWidget* vGrid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(vGrid), 14);
    gtk_grid_set_column_homogeneous(GTK_GRID(vGrid), TRUE);
    gtk_grid_attach(GTK_GRID(vGrid), makeLabeledRow(_("Top Space (px)"), state->spVertAbove), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(vGrid), makeLabeledRow(_("Bottom Space (px)"), state->spVertBelow), 1, 0, 1, 1);
    gtk_box_append(GTK_BOX(spaceCard), vGrid);

    gtk_box_append(
            GTK_BOX(spaceCard),
            makeSwitchRow(
                    _("Add Horizontal Margin Space"), nullptr, settings->getAddHorizontalSpace(),
                    [state](bool) { updateSpacingSensitivityUi(state); }, &state->swHorizSpace));

    state->spHorizLeft = gtk_spin_button_new_with_range(0, 5000, 10);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spHorizLeft), settings->getAddHorizontalSpaceAmountLeft());
    state->spHorizRight = gtk_spin_button_new_with_range(0, 5000, 10);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spHorizRight), settings->getAddHorizontalSpaceAmountRight());

    GtkWidget* hGrid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(hGrid), 14);
    gtk_grid_set_column_homogeneous(GTK_GRID(hGrid), TRUE);
    gtk_grid_attach(GTK_GRID(hGrid), makeLabeledRow(_("Left Space (px)"), state->spHorizLeft), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(hGrid), makeLabeledRow(_("Right Space (px)"), state->spHorizRight), 1, 0, 1, 1);
    gtk_box_append(GTK_BOX(spaceCard), hGrid);
    updateSpacingSensitivityUi(state);

    state->cbAutoAppend = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAutoAppend), _("Disabled"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAutoAppend), _("When drawing on last page"));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAutoAppend), _("When scrolling past last page"));
    switch (settings->getEmptyLastPageAppend()) {
        case EmptyLastPageAppendType::OnDrawOfLastPage:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAutoAppend), 1);
            break;
        case EmptyLastPageAppendType::OnScrollToEndOfLastPage:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAutoAppend), 2);
            break;
        case EmptyLastPageAppendType::Disabled:
        default:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAutoAppend), 0);
            break;
    }
    gtk_box_append(GTK_BOX(spaceCard), makeLabeledRow(_("Auto-Append Empty Page"), state->cbAutoAppend));
    gtk_box_append(GTK_BOX(palettePage), spaceCard);
    registerSearchEntry(state, "palette", spaceCard,
                        std::string("unlimited scrolling vertical horizontal margin space auto-append empty page ") +
                                _("Unlimited Scrolling") + " " + _("Add Vertical Margin Space") + " " +
                                _("Add Horizontal Margin Space") + " " + _("Auto-Append Empty Page"));

    gtk_box_append(GTK_BOX(pagesHost), palettePage);
    state->categories.push_back(CategoryPageMeta{"palette", palettePage, paletteSearchHdr, navBtns[3], {paletteSecHdr}});

    // =========================================================================
    // TAB 4: SAVE & EXPORT ("save")
    // =========================================================================
    GtkWidget* savePage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(savePage, "sersif-modal-page");
    GtkWidget* saveSearchHdr = makeSearchCatHeader(_("SAVE & EXPORT"));
    gtk_box_append(GTK_BOX(savePage), saveSearchHdr);
    GtkWidget* saveSecHdr = makeSecLbl(_("Autosave, Drafts & PDF Export"));
    gtk_box_append(GTK_BOX(savePage), saveSecHdr);

    GtkWidget* saveCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(saveCard, "sersif-modal-card");
    gtk_box_append(
            GTK_BOX(saveCard),
            makeSwitchRow(_("Crash-Recovery Autosave"), _("Periodically creates backup copies of open boards."),
                          settings->isAutosaveEnabled(), nullptr, &state->swAutosave));

    gtk_box_append(GTK_BOX(saveCard), makeCardTitle(_("Autosave Interval")));
    GtkWidget* intRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(intRow), TRUE);
    const int curMins = settings->getAutosaveTimeout();
    const std::array<int, 5> intervals = {1, 3, 5, 10, 15};
    GtkRadioButton* intGroup = nullptr;
    for (int mins: intervals) {
        std::string lbl = FS(_F("{1} min") % mins);
        GtkWidget* ib = gtk_radio_button_new_with_label_from_widget(intGroup, lbl.c_str());
        intGroup = GTK_RADIO_BUTTON(ib);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(ib), FALSE);
        gtk_widget_set_can_focus(ib, FALSE);
        gtk_widget_add_css_class(ib, "sersif-pill-btn");
        if (curMins == mins) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ib), TRUE);
        }
        struct IntCtx {
            Settings* s;
            int mins;
        };
        g_signal_connect_data(
                ib, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (gtk_toggle_button_get_active(b)) {
                        auto* ctx = static_cast<IntCtx*>(d);
                        if (ctx && ctx->s) {
                            ctx->s->setAutosaveTimeout(ctx->mins);
                        }
                    }
                }),
                new IntCtx{settings, mins}, +[](gpointer d, GClosure*) { delete static_cast<IntCtx*>(d); },
                GConnectFlags(0));
        gtk_box_append(GTK_BOX(intRow), ib);
    }
    gtk_box_append(GTK_BOX(saveCard), intRow);

    gtk_box_append(
            GTK_BOX(saveCard),
            makeSwitchRow(_("Workspace Tab Auto-Save"),
                          _("Automatically save drafts and project tabs when switching or closing."),
                          settings->isSersifVscodeAutoSave(), nullptr, &state->swVscodeAutoSave));
    gtk_box_append(GTK_BOX(savePage), saveCard);
    registerSearchEntry(state, "save", saveCard,
                        std::string("crash-recovery autosave interval minutes workspace tab auto-save drafts ") +
                                _("Save & Export") + " " + _("Crash-Recovery Autosave") + " " +
                                _("Autosave Interval") + " " + _("Workspace Tab Auto-Save"));

    GtkWidget* namingCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(namingCard, "sersif-modal-card");
    state->txtDefaultSaveName = gtk_entry_new();
    gtk_widget_set_hexpand(state->txtDefaultSaveName, TRUE);
    gtk_editable_set_text(GTK_EDITABLE(state->txtDefaultSaveName), char_cast(settings->getDefaultSaveName().c_str()));
    gtk_box_append(GTK_BOX(namingCard), makeLabeledRow(_("Default Save Name"), state->txtDefaultSaveName));

    state->txtDefaultPdfName = gtk_entry_new();
    gtk_widget_set_hexpand(state->txtDefaultPdfName, TRUE);
    gtk_editable_set_text(GTK_EDITABLE(state->txtDefaultPdfName),
                          char_cast(settings->getDefaultPdfExportName().c_str()));
    gtk_box_append(GTK_BOX(namingCard), makeLabeledRow(_("Default PDF Export Name"), state->txtDefaultPdfName));

    gtk_box_append(GTK_BOX(namingCard),
                   makeSwitchRow(_("Autoload Companion .srb / .xopp / .xoj for PDFs"),
                                 _("Automatically open matching annotation files when loading a PDF."),
                                 settings->isAutoloadPdfXoj(), nullptr, &state->swAutoloadPdfXoj));
    gtk_box_append(GTK_BOX(namingCard),
                   makeSwitchRow(_("Autoload Most Recent Board on Startup"), nullptr, settings->isAutoloadMostRecent(),
                                 nullptr, &state->swAutoloadMostRecent));
    gtk_box_append(GTK_BOX(savePage), namingCard);
    registerSearchEntry(state, "save", namingCard,
                        std::string("default save name pdf export name autoload companion srb xopp xoj most recent board ") +
                                _("Default Save Name") + " " + _("Default PDF Export Name") + " " +
                                _("Autoload Companion .srb / .xopp / .xoj for PDFs") + " " +
                                _("Autoload Most Recent Board on Startup"));

    GtkWidget* pdfOptCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(pdfOptCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(pdfOptCard), makeCardTitle(_("PDF Rendering & Zoom")));
    state->spPdfRerender = gtk_spin_button_new_with_range(0.0, 100.0, 1.0);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spPdfRerender), 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spPdfRerender), settings->getPDFPageRerenderThreshold());
    gtk_box_append(GTK_BOX(pdfOptCard),
                   makeLabeledRow(_("PDF Re-render Zoom Threshold (%)"), state->spPdfRerender));
    gtk_box_append(GTK_BOX(pdfOptCard),
                   makeSwitchRow(_("Force Zoom to Fit on Document Load"), nullptr, settings->getForceZoomToFitOnLoad(),
                                 nullptr, &state->swForceZoomFit));
    gtk_box_append(GTK_BOX(savePage), pdfOptCard);
    registerSearchEntry(state, "save", pdfOptCard,
                        std::string("pdf rendering zoom threshold re-render force zoom to fit load ") +
                                _("PDF Rendering & Zoom") + " " + _("PDF Re-render Zoom Threshold (%)") + " " +
                                _("Force Zoom to Fit on Document Load"));

    gtk_box_append(GTK_BOX(pagesHost), savePage);
    state->categories.push_back(CategoryPageMeta{"save", savePage, saveSearchHdr, navBtns[4], {saveSecHdr}});

    // =========================================================================
    // TAB 5: AUDIO & LATEX ("media")
    // =========================================================================
    GtkWidget* mediaPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(mediaPage, "sersif-modal-page");
    GtkWidget* mediaSearchHdr = makeSearchCatHeader(_("AUDIO & LATEX"));
    gtk_box_append(GTK_BOX(mediaPage), mediaSearchHdr);
    GtkWidget* mediaSecHdr = makeSecLbl(_("Audio Recording & LaTeX Formula Editor"));
    gtk_box_append(GTK_BOX(mediaPage), mediaSecHdr);

#ifdef ENABLE_AUDIO
    GtkWidget* audioCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(audioCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(audioCard), makeCardTitle(_("Audio Devices & Storage")));

    state->audioOptionsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_box_append(
            GTK_BOX(audioCard),
            makeSwitchRow(
                    _("Disable Audio Recording & Playback"), nullptr, settings->isAudioDisabled(),
                    [state](bool disabled) {
                        if (state->audioOptionsBox) {
                            gtk_widget_set_sensitive(state->audioOptionsBox, !disabled);
                        }
                    },
                    &state->swDisableAudio));

    state->btnAudioFolder = gtk_button_new();
    updateAudioFolderLabel(state, settings->getAudioFolder());
    g_signal_connect(state->btnAudioFolder, "clicked",
                     G_CALLBACK(+[](GtkButton* btn, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         srb::OpenDlg::showSelectFolderDialog(
                                 GTK_WINDOW(gtk_widget_get_ancestor(GTK_WIDGET(btn), GTK_TYPE_WINDOW)),
                                 _("Select folder for audio recordings"), st->audioRecordingsFolder,
                                 [st](fs::path p) { updateAudioFolderLabel(st, std::move(p)); });
                     }),
                     state);
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Recordings Folder"), state->btnAudioFolder));

    state->cbAudioInput = gtk_combo_box_text_new();
    state->cbAudioOutput = gtk_combo_box_text_new();
    if (auto* ac = control->getAudioController()) {
        state->audioInputDevices = ac->getInputDevices();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioInput), _("System default"));
        gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioInput), 0);
        for (size_t i = 0; i < state->audioInputDevices.size(); ++i) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioInput),
                                           state->audioInputDevices[i].getDeviceName().c_str());
            if (state->audioInputDevices[i].getSelected()) {
                gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioInput), static_cast<gint>(i + 1));
            }
        }

        state->audioOutputDevices = ac->getOutputDevices();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioOutput), _("System default"));
        gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioOutput), 0);
        for (size_t i = 0; i < state->audioOutputDevices.size(); ++i) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioOutput),
                                           state->audioOutputDevices[i].getDeviceName().c_str());
            if (state->audioOutputDevices[i].getSelected()) {
                gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioOutput), static_cast<gint>(i + 1));
            }
        }
    }
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Input Device"), state->cbAudioInput));
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Output Device"), state->cbAudioOutput));

    state->cbAudioSampleRate = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioSampleRate), "16000 Hz");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioSampleRate), "44100 Hz");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioSampleRate), "96000 Hz");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(state->cbAudioSampleRate), "192000 Hz");
    switch (static_cast<int>(settings->getAudioSampleRate())) {
        case 16000:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioSampleRate), 0);
            break;
        case 96000:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioSampleRate), 2);
            break;
        case 192000:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioSampleRate), 3);
            break;
        case 44100:
        default:
            gtk_combo_box_set_active(GTK_COMBO_BOX(state->cbAudioSampleRate), 1);
            break;
    }
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Sample Rate"), state->cbAudioSampleRate));

    state->spAudioGain = gtk_spin_button_new_with_range(0.1, 10.0, 0.1);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state->spAudioGain), 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spAudioGain), settings->getAudioGain());
    state->spDefaultSeekTime = gtk_spin_button_new_with_range(1, 60, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state->spDefaultSeekTime), settings->getDefaultSeekTime());
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Playback Gain"), state->spAudioGain));
    gtk_box_append(GTK_BOX(state->audioOptionsBox), makeLabeledRow(_("Default Seek Step (s)"), state->spDefaultSeekTime));
    gtk_widget_set_sensitive(state->audioOptionsBox, !settings->isAudioDisabled());
    gtk_box_append(GTK_BOX(audioCard), state->audioOptionsBox);
    gtk_box_append(GTK_BOX(mediaPage), audioCard);
    registerSearchEntry(state, "media", audioCard,
                        std::string("audio recording playback disable recordings folder input output device sample rate gain "
                                    "seek step ") +
                                _("Audio & LaTeX") + " " + _("Audio Devices & Storage") + " " +
                                _("Disable Audio Recording & Playback") + " " + _("Recordings Folder") + " " +
                                _("Input Device") + " " + _("Output Device") + " " + _("Sample Rate") + " " +
                                _("Playback Gain") + " " + _("Default Seek Step (s)"));
#else
    GtkWidget* audioDisabledCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(audioDisabledCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(audioDisabledCard), makeCardTitle(_("Audio")));
    gtk_box_append(GTK_BOX(audioDisabledCard), makeSubHint(_("Audio recording support is disabled in this build.")));
    gtk_box_append(GTK_BOX(mediaPage), audioDisabledCard);
    registerSearchEntry(state, "media", audioDisabledCard,
                        std::string("audio recording playback ") + _("Audio"));
#endif

    GtkWidget* latexCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(latexCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(latexCard), makeCardTitle(_("LaTeX Formula Settings")));
    state->latexPanel = std::make_unique<LatexSettingsPanel>(sp);
    state->latexPanel->load(settings->latexSettings);
    GtkWidget* latexPanelWidget = state->latexPanel->getPanel();
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(latexPanelWidget), 380);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(latexPanelWidget), 280);
    gtk_widget_set_hexpand(latexPanelWidget, TRUE);
    gtk_box_append(GTK_BOX(latexCard), latexPanelWidget);
    gtk_box_append(GTK_BOX(mediaPage), latexCard);
    registerSearchEntry(state, "media", latexCard,
                        std::string("latex formula template pdflatex preamble equation editor ") +
                                _("LaTeX Formula Settings"));

    gtk_box_append(GTK_BOX(pagesHost), mediaPage);
    state->categories.push_back(CategoryPageMeta{"media", mediaPage, mediaSearchHdr, navBtns[5], {mediaSecHdr}});

    // =========================================================================
    // TAB 6: SHORTCUTS & ABOUT ("system")
    // =========================================================================
    GtkWidget* sysPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_add_css_class(sysPage, "sersif-modal-page");
    GtkWidget* sysSearchHdr = makeSearchCatHeader(_("SHORTCUTS & ABOUT"));
    gtk_box_append(GTK_BOX(sysPage), sysSearchHdr);
    GtkWidget* sysSecHdr = makeSecLbl(_("Keyboard Shortcuts & Toolbars"));
    gtk_box_append(GTK_BOX(sysPage), sysSecHdr);

    GtkWidget* scCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(scCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("F8", _("Toggle Spotlight Mode")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("F11", _("Toggle Fullscreen Mode")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + N", _("New Board & Templates Hub")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + S", _("Save Active Board")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + Z / Y", _("Undo or Redo Last Action")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + Scroll", _("Zoom In or Out on Canvas")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + ,", _("Open Settings")));
    gtk_box_append(GTK_BOX(sysPage), scCard);
    registerSearchEntry(state, "system", scCard,
                        std::string("keyboard shortcuts f8 spotlight f11 fullscreen ctrl+n ctrl+s ctrl+z undo redo scroll zoom "
                                    "ctrl+, settings ") +
                                _("Shortcuts & About") + " " + _("Keyboard Shortcuts & Toolbars") + " " +
                                _("Toggle Spotlight Mode") + " " + _("Toggle Fullscreen Mode") + " " +
                                _("New Board & Templates Hub") + " " + _("Save Active Board") + " " +
                                _("Undo or Redo Last Action") + " " + _("Zoom In or Out on Canvas") + " " +
                                _("Open Settings"));

    GtkWidget* sysCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(sysCard, "sersif-modal-card");
    gtk_box_append(
            GTK_BOX(sysCard),
            makeSubHint(_("Sersif Board — Interactive whiteboard studio. Manage toolbar layouts or view application "
                          "information below.")));

    GtkWidget* tbRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_set_homogeneous(GTK_BOX(tbRow), TRUE);

    GtkWidget* manageTbBtn = gtk_button_new_with_label(_("Manage Toolbars..."));
    gtk_widget_set_can_focus(manageTbBtn, FALSE);
    gtk_widget_add_css_class(manageTbBtn, "sersif-modal-cfg-btn");
    g_signal_connect(manageTbBtn, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         Control* c = st ? st->control : nullptr;
                         GtkWindow* p = st ? st->parent : nullptr;
                         commitAndCloseModal(st);
                         if (p && G_IS_ACTION_GROUP(p)) {
                             g_action_group_activate_action(G_ACTION_GROUP(p), "manage-toolbar", nullptr);
                         } else if (c) {
                             c->manageToolbars();
                         }
                     }),
                     state);

    GtkWidget* customizeTbBtn = gtk_button_new_with_label(_("Customize Toolbars..."));
    gtk_widget_set_can_focus(customizeTbBtn, FALSE);
    gtk_widget_add_css_class(customizeTbBtn, "sersif-modal-cfg-btn");
    g_signal_connect(customizeTbBtn, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         Control* c = st ? st->control : nullptr;
                         GtkWindow* p = st ? st->parent : nullptr;
                         commitAndCloseModal(st);
                         if (p && G_IS_ACTION_GROUP(p)) {
                             g_action_group_activate_action(G_ACTION_GROUP(p), "customize-toolbar", nullptr);
                         } else if (c) {
                             c->customizeToolbars();
                         }
                     }),
                     state);

    gtk_box_append(GTK_BOX(tbRow), manageTbBtn);
    gtk_box_append(GTK_BOX(tbRow), customizeTbBtn);
    gtk_box_append(GTK_BOX(sysCard), tbRow);

    GtkWidget* aboutBtn = gtk_button_new_with_label(_("About Sersif Board"));
    gtk_widget_set_can_focus(aboutBtn, FALSE);
    gtk_widget_add_css_class(aboutBtn, "sersif-modal-cfg-btn");
    g_signal_connect(aboutBtn, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* st = static_cast<ModalSessionState*>(d);
                         auto aboutFn = st ? std::move(st->onOpenAbout) : std::function<void()>{};
                         Control* c = st ? st->control : nullptr;
                         commitAndCloseModal(st);
                         if (aboutFn) {
                             aboutFn();
                         } else if (c) {
                             c->showAbout();
                         }
                     }),
                     state);
    gtk_box_append(GTK_BOX(sysCard), aboutBtn);
    gtk_box_append(GTK_BOX(sysPage), sysCard);
    registerSearchEntry(state, "system", sysCard,
                        std::string("manage toolbars customize toolbars about sersif board version ") +
                                _("Manage Toolbars...") + " " + _("Customize Toolbars...") + " " +
                                _("About Sersif Board"));

    gtk_box_append(GTK_BOX(pagesHost), sysPage);
    state->categories.push_back(CategoryPageMeta{"system", sysPage, sysSearchHdr, navBtns[6], {sysSecHdr}});

    // Empty-state search banner (initially hidden)
    GtkWidget* emptyBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(emptyBox, "sersif-search-empty");
    GtkWidget* emptyTitle = gtk_label_new(_("No settings or tools match your search."));
    gtk_widget_set_halign(emptyTitle, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(emptyTitle, "sersif-pop-inline-lbl");
    GtkWidget* emptySub =
            makeSubHint(_("Try another keyword such as \"pen\", \"apple\", \"ruler\", \"autosave\", or \"latex\"."));
    gtk_widget_set_halign(emptySub, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(emptyBox), emptyTitle);
    gtk_box_append(GTK_BOX(emptyBox), emptySub);
    gtk_widget_show_all(emptyBox);
    gtk_widget_set_no_show_all(emptyBox, TRUE);
    gtk_widget_set_visible(emptyBox, FALSE);
    state->searchEmptyBox = emptyBox;
    gtk_box_append(GTK_BOX(pagesHost), emptyBox);

    // 3. FOOTER
    GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(footer, "sersifModalFooter");
    GtkWidget* footNote = gtk_label_new(_("Changes are saved and applied to your workspace when closing."));
    gtk_widget_set_hexpand(footNote, TRUE);
    gtk_widget_set_halign(footNote, GTK_ALIGN_START);
    gtk_widget_add_css_class(footNote, "sersif-pen-sub");
    GtkWidget* doneBtn = gtk_button_new_with_label(_("Done"));
    gtk_widget_set_can_focus(doneBtn, FALSE);
    gtk_widget_add_css_class(doneBtn, "sersif-pop-btn-primary");
    g_signal_connect_swapped(doneBtn, "clicked", G_CALLBACK(commitAndCloseModal), state);
    gtk_box_append(GTK_BOX(footer), footNote);
    gtk_box_append(GTK_BOX(footer), doneBtn);
    gtk_box_append(GTK_BOX(outer), footer);

    // Exact GTK3 no_show_all lifecycle: show internal children of each page, then lock page show_all
    for (size_t i = 0; i < state->categories.size(); ++i) {
        GtkWidget* page = state->categories[i].pageWidget;
        gtk_widget_show_all(page);
        gtk_widget_set_no_show_all(page, TRUE);
        gtk_widget_set_visible(page, i == 0 ? TRUE : FALSE);
    }

    state->navSyncGuard = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(navBtns[0]), TRUE);
    state->navSyncGuard = false;
    state->activeCategoryId = "themes";

    gtk_widget_show_all(modal);
}

#include "SersifSettingsModal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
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
#include "gui/sidebar/Sidebar.h"
#include "gui/toolbarMenubar/ToolMenuHandler.h"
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

GtkWidget* makeSecLbl(const char* title) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-modal-sec-lbl");
    gtk_box_append(GTK_BOX(row), lbl);
    return row;
}

GtkWidget* makeCardTitle(const char* title) {
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-pop-inline-lbl");
    return lbl;
}

GtkWidget* makeSubHint(const char* hint) {
    GtkWidget* sub = gtk_label_new(hint);
    gtk_widget_set_halign(sub, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(sub), TRUE);
    gtk_label_set_xalign(GTK_LABEL(sub), 0.0f);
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

    // Theme cards
    std::array<GtkWidget*, 6> themeButtons{};
    std::array<GtkWidget*, 6> themeBadges{};
    bool themeGuard = false;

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
}  // namespace

void SersifSettingsModal::show(GtkWindow* parent, Control* control,
                               std::function<void(const std::string&)> onApplyTheme,
                               std::function<void()> /*onOpenSystemPrefs*/, std::function<void()> onOpenAbout,
                               std::function<void()> onRefreshLayout) {
    if (!control) {
        return;
    }
    Settings* settings = control->getSettings();
    if (!settings) {
        return;
    }
    auto* sp = control->getGladeSearchPath();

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
    gtk_widget_set_size_request(modal, 900, 620);
    gtk_window_set_default_size(GTK_WINDOW(modal), 960, 680);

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
    state->onApplyTheme = std::move(onApplyTheme);
    state->onOpenAbout = std::move(onOpenAbout);
    state->onRefreshLayout = std::move(onRefreshLayout);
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
    };
    g_object_set_data_full(G_OBJECT(modal), "sersif-modal-state", state, deleteModalState);

    g_signal_connect(modal, "key-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer d) -> gboolean {
                         if (ev && ev->keyval == GDK_KEY_Escape) {
                             commitAndCloseModal(static_cast<ModalSessionState*>(d));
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
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_name(hdr, "sersifModalHeader");

    GtkWidget* hdrIco = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(hdrIco, "sersif-modal-hdr-ico");
    GtkWidget* gearImg = gtk_image_new_from_icon_name("sersif-settings", GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_image_set_pixel_size(GTK_IMAGE(gearImg), 18);
    gtk_box_append(GTK_BOX(hdrIco), gearImg);
    gtk_box_append(GTK_BOX(hdr), hdrIco);

    GtkWidget* hdrTitles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(hdrTitles, TRUE);
    GtkWidget* tLbl = gtk_label_new(_("Sersif Board Settings"));
    gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(tLbl, "sersif-modal-title");
    GtkWidget* sLbl = gtk_label_new(
            _("Appearance, stylus calibration, canvas & palettes, autosave, audio, LaTeX, and shortcuts"));
    gtk_widget_set_halign(sLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(sLbl, "sersif-modal-subtitle");
    gtk_box_append(GTK_BOX(hdrTitles), tLbl);
    gtk_box_append(GTK_BOX(hdrTitles), sLbl);
    gtk_box_append(GTK_BOX(hdr), hdrTitles);

    GtkWidget* closeX = gtk_button_new_with_label("✕");
    gtk_widget_set_name(closeX, "sersifModalCloseBtn");
    gtk_widget_set_tooltip_text(closeX, _("Close (Esc)"));
    gtk_widget_set_valign(closeX, GTK_ALIGN_CENTER);
    g_signal_connect_swapped(closeX, "clicked", G_CALLBACK(commitAndCloseModal), state);
    gtk_box_append(GTK_BOX(hdr), closeX);
    gtk_box_append(GTK_BOX(outer), hdr);

    // 2. BODY: LEFT NAVIGATION RAIL + STACK
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, TRUE);
    gtk_box_append(GTK_BOX(outer), body);

    GtkWidget* navRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(navRail, "sersifModalNav");
    gtk_widget_set_size_request(navRail, 200, -1);
    gtk_box_append(GTK_BOX(body), navRail);

    GtkWidget* stackScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(stackScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(stackScroll, TRUE);
    gtk_widget_set_vexpand(stackScroll, TRUE);

    GtkWidget* stack = gtk_stack_new();
    gtk_widget_set_name(stack, "sersifModalContent");
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_widget_set_vexpand(stack, TRUE);
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(stack), 140);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(stackScroll), stack);
    gtk_box_append(GTK_BOX(body), stackScroll);

    struct NavDef {
        const char* id;
        const char* label;
    };
    const std::array<NavDef, 6> navDefs = {{
            {"themes", N_("Appearance & UI")},
            {"stylus", N_("Stylus & Input")},
            {"palette", N_("Canvas & Palette")},
            {"save", N_("Save & Export")},
            {"media", N_("Audio & LaTeX")},
            {"system", N_("Shortcuts & About")},
    }};
    GtkRadioButton* navGroup = nullptr;
    std::array<GtkWidget*, 6> navBtns{};
    for (size_t i = 0; i < navDefs.size(); ++i) {
        GtkWidget* nb = gtk_radio_button_new_from_widget(navGroup);
        navGroup = GTK_RADIO_BUTTON(nb);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(nb), FALSE);
        gtk_widget_set_can_focus(nb, FALSE);
        gtk_widget_add_css_class(nb, "sersif-modal-nav-btn");
        GtkWidget* lbl = gtk_label_new(_(navDefs[i].label));
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_button_set_child(GTK_BUTTON(nb), lbl);

        struct NavCtx {
            GtkWidget* stack;
            const char* pageId;
        };
        g_signal_connect_data(
                nb, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    if (gtk_toggle_button_get_active(b)) {
                        auto* nc = static_cast<NavCtx*>(d);
                        gtk_stack_set_visible_child_name(GTK_STACK(nc->stack), nc->pageId);
                    }
                }),
                new NavCtx{stack, navDefs[i].id}, +[](gpointer d, GClosure*) { delete static_cast<NavCtx*>(d); },
                GConnectFlags(0));
        gtk_box_append(GTK_BOX(navRail), nb);
        navBtns[i] = nb;
    }

    // =========================================================================
    // TAB 1: APPEARANCE & UI
    // =========================================================================
    GtkWidget* themesPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(themesPage, "sersif-modal-page");

    GtkWidget* themeHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* themeSec = makeSecLbl(_("Theme & Interface"));
    gtk_widget_set_hexpand(themeSec, TRUE);
    GtkWidget* livePill = gtk_label_new(_("Applies Live"));
    gtk_widget_add_css_class(livePill, "sersif-pop-badge");
    gtk_box_append(GTK_BOX(themeHdrRow), themeSec);
    gtk_box_append(GTK_BOX(themeHdrRow), livePill);
    gtk_box_append(GTK_BOX(themesPage), themeHdrRow);

    gtk_box_append(GTK_BOX(themesPage),
                   makeSubHint(_("Choose from 6 studio themes with instant live workspace preview.")));

    GtkWidget* themeGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(themeGrid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(themeGrid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(themeGrid), TRUE);

    const std::string activeTheme = normalizeSersifThemeId(settings->getSersifTheme());

    for (size_t i = 0; i < SERSIF_THEMES.size(); ++i) {
        const auto& t = SERSIF_THEMES[i];
        const bool isActive = (activeTheme == t.id);

        GtkWidget* card = gtk_toggle_button_new();
        gtk_widget_set_can_focus(card, FALSE);
        gtk_widget_add_css_class(card, "sersif-theme-card");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(card), isActive ? TRUE : FALSE);

        GtkWidget* cv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        GtkWidget* ov = gtk_overlay_new();
        GtkWidget* previewImg = createThemePreviewImage(t, 156, 80);
        gtk_widget_set_halign(previewImg, GTK_ALIGN_CENTER);
        gtk_container_add(GTK_CONTAINER(ov), previewImg);

        GtkWidget* ck = gtk_label_new("✓");
        gtk_widget_add_css_class(ck, "sersif-modal-check-badge");
        gtk_widget_set_halign(ck, GTK_ALIGN_END);
        gtk_widget_set_valign(ck, GTK_ALIGN_START);
        gtk_widget_set_margin_top(ck, 5);
        gtk_widget_set_margin_end(ck, 6);
        gtk_widget_set_no_show_all(ck, TRUE);
        gtk_widget_set_visible(ck, isActive ? TRUE : FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), ck);

        GtkWidget* meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* titleLbl = gtk_label_new(_(t.title));
        gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
        gtk_label_set_xalign(GTK_LABEL(titleLbl), 0.0f);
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
    gtk_box_append(GTK_BOX(themesPage), themeGrid);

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

    GtkWidget* langCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(langCard, "sersif-modal-card");
    GtkWidget* langBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    state->languageConfig = std::make_unique<LanguageConfigGui>(GTK_BOX(langBox), settings);
    gtk_box_append(GTK_BOX(langCard), makeLabeledRow(_("Interface Language (restart to apply)"), langBox));
    gtk_box_append(GTK_BOX(themesPage), langCard);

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

    gtk_stack_add_named(GTK_STACK(stack), themesPage, "themes");

    // =========================================================================
    // TAB 2: STYLUS & INPUT
    // =========================================================================
    GtkWidget* penPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(penPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(penPage), makeSecLbl(_("Stroke Stabilizer & Pressure Sensitivity")));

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

    gtk_stack_add_named(GTK_STACK(stack), penPage, "stylus");

    // =========================================================================
    // TAB 3: CANVAS & PALETTE
    // =========================================================================
    GtkWidget* palettePage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(palettePage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(palettePage), makeSecLbl(_("Color Palettes, Display Calibration & Page Layout")));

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

    gtk_stack_add_named(GTK_STACK(stack), palettePage, "palette");

    // =========================================================================
    // TAB 4: SAVE & EXPORT
    // =========================================================================
    GtkWidget* savePage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(savePage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(savePage), makeSecLbl(_("Autosave, Drafts & PDF Export")));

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

    gtk_stack_add_named(GTK_STACK(stack), savePage, "save");

    // =========================================================================
    // TAB 5: AUDIO & LATEX
    // =========================================================================
    GtkWidget* mediaPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(mediaPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(mediaPage), makeSecLbl(_("Audio Recording & LaTeX Formula Editor")));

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
#else
    GtkWidget* audioDisabledCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(audioDisabledCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(audioDisabledCard), makeCardTitle(_("Audio")));
    gtk_box_append(GTK_BOX(audioDisabledCard), makeSubHint(_("Audio recording support is disabled in this build.")));
    gtk_box_append(GTK_BOX(mediaPage), audioDisabledCard);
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

    gtk_stack_add_named(GTK_STACK(stack), mediaPage, "media");

    // =========================================================================
    // TAB 6: SHORTCUTS & ABOUT
    // =========================================================================
    GtkWidget* sysPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(sysPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(sysPage), makeSecLbl(_("Keyboard Shortcuts & Toolbars")));

    GtkWidget* scCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(scCard, "sersif-modal-card");
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("F11", _("Toggle Fullscreen Mode")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + S", _("Save Active Board")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + Z / Y", _("Undo or Redo Last Action")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + Scroll", _("Zoom In or Out on Canvas")));
    gtk_box_append(GTK_BOX(scCard), makeShortcutRow("Ctrl + ,", _("Open Settings")));
    gtk_box_append(GTK_BOX(sysPage), scCard);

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

    gtk_stack_add_named(GTK_STACK(stack), sysPage, "system");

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

    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(navBtns[0]), TRUE);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "themes");

    gtk_widget_show_all(modal);
}

#include "Floating3DInspectorPanel.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <utility>

#include "control/Control.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/MainWindow.h"
#include "util/CryptoVerify.h"
#include "util/i18n.h"

namespace {

constexpr uint64_t MAX_CUSTOM_MODEL_BYTES = 16ULL * 1024ULL * 1024ULL;

std::string rgbaToHex(const GdkRGBA& c) {
    const int r = std::clamp(static_cast<int>(std::lround(c.red * 255.0)), 0, 255);
    const int g = std::clamp(static_cast<int>(std::lround(c.green * 255.0)), 0, 255);
    const int b = std::clamp(static_cast<int>(std::lround(c.blue * 255.0)), 0, 255);
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    return std::string(buf);
}

GdkRGBA hexToRgba(std::string_view hex, const char* fallback = "#38bdf8") {
    GdkRGBA rgba{0.22, 0.74, 0.97, 1.0};
    std::string s(hex.empty() ? std::string_view(fallback) : hex);
    if (!gdk_rgba_parse(&rgba, s.c_str())) {
        gdk_rgba_parse(&rgba, fallback);
    }
    rgba.alpha = 1.0;
    return rgba;
}

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c: s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

GtkWidget* createCairoIcon(int sizePx, gboolean (*drawCb)(GtkWidget*, cairo_t*, gpointer), gpointer data = nullptr) {
    GtkWidget* da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, sizePx, sizePx);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(da, GTK_ALIGN_CENTER);
    g_signal_connect(da, "draw", G_CALLBACK(drawCb), data);
    return da;
}

void setCairoColorFromStyle(cairo_t* cr, GtkWidget* w) {
    GtkWidget* parent = gtk_widget_get_parent(w);
    GtkWidget* styleTarget = (parent && GTK_IS_BUTTON(parent)) ? parent : w;
    GdkRGBA fg{0.9, 0.9, 0.9, 1.0};
    gtk_style_context_get_color(gtk_widget_get_style_context(styleTarget), gtk_widget_get_state_flags(styleTarget),
                                &fg);
    gdk_cairo_set_source_rgba(cr, &fg);
}

gboolean drawBackArrowIcon(GtkWidget* w, cairo_t* cr, gpointer) {
    setCairoColorFromStyle(cr, w);
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    const bool rtl = (gtk_widget_get_direction(w) == GTK_TEXT_DIR_RTL);
    cairo_save(cr);
    if (rtl) {
        cairo_translate(cr, s, 0.0);
        cairo_scale(cr, -1.0, 1.0);
    }
    cairo_set_line_width(cr, 1.6);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(cr, s * 0.78, s * 0.5);
    cairo_line_to(cr, s * 0.24, s * 0.5);
    cairo_move_to(cr, s * 0.48, s * 0.24);
    cairo_line_to(cr, s * 0.22, s * 0.5);
    cairo_line_to(cr, s * 0.48, s * 0.76);
    cairo_stroke(cr);
    cairo_restore(cr);
    return TRUE;
}

gboolean drawChevronIcon(GtkWidget* w, cairo_t* cr, gpointer d) {
    setCairoColorFromStyle(cr, w);
    const bool pointLeft = GPOINTER_TO_INT(d) != 0;
    const bool rtl = (gtk_widget_get_direction(w) == GTK_TEXT_DIR_RTL);
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    cairo_save(cr);
    if (pointLeft ^ rtl) {
        cairo_translate(cr, s, 0.0);
        cairo_scale(cr, -1.0, 1.0);
    }
    cairo_set_line_width(cr, 1.65);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(cr, s * 0.36, s * 0.24);
    cairo_line_to(cr, s * 0.66, s * 0.5);
    cairo_line_to(cr, s * 0.36, s * 0.76);
    cairo_stroke(cr);
    cairo_restore(cr);
    return TRUE;
}

gboolean drawCloseIcon(GtkWidget* w, cairo_t* cr, gpointer) {
    setCairoColorFromStyle(cr, w);
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    const double m = s * 0.27;
    cairo_set_line_width(cr, 1.65);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, m, m);
    cairo_line_to(cr, s - m, s - m);
    cairo_move_to(cr, s - m, m);
    cairo_line_to(cr, m, s - m);
    cairo_stroke(cr);
    return TRUE;
}

gboolean drawDetachIcon(GtkWidget* w, cairo_t* cr, gpointer d) {
    setCairoColorFromStyle(cr, w);
    const auto* self = static_cast<const Floating3DInspectorPanel*>(d);
    const bool isDetached = self && self->isVisualDetached();
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    if (isDetached) {
        const double p = s * 0.16;
        const double bw = s - 2.0 * p;
        cairo_rectangle(cr, p, p + s * 0.06, bw, bw - s * 0.12);
        cairo_move_to(cr, p + bw * 0.34, p + s * 0.06);
        cairo_line_to(cr, p + bw * 0.34, s - p - s * 0.06);
        cairo_move_to(cr, p + bw * 0.80, s * 0.5);
        cairo_line_to(cr, p + bw * 0.48, s * 0.5);
        cairo_move_to(cr, p + bw * 0.62, s * 0.36);
        cairo_line_to(cr, p + bw * 0.48, s * 0.5);
        cairo_line_to(cr, p + bw * 0.62, s * 0.64);
        cairo_stroke(cr);
    } else {
        const double m = s * 0.18;
        const double arm = s * 0.26;
        cairo_move_to(cr, s - m - arm, m);
        cairo_line_to(cr, s - m, m);
        cairo_line_to(cr, s - m, m + arm);
        cairo_move_to(cr, s - m, m);
        cairo_line_to(cr, s * 0.56, s * 0.44);

        cairo_move_to(cr, m + arm, s - m);
        cairo_line_to(cr, m, s - m);
        cairo_line_to(cr, m, s - m - arm);
        cairo_move_to(cr, m, s - m);
        cairo_line_to(cr, s * 0.44, s * 0.56);
        cairo_stroke(cr);
    }
    return TRUE;
}

enum class SecIcon { Manip, Render, Colors, Clipping, Params, Formula, Parametric, Import, Search, Info };

SecIcon parseSecIcon(std::string_view name) {
    if (name == "search") return SecIcon::Search;
    if (name == "info") return SecIcon::Info;
    if (name == "palette" || name == "colors") return SecIcon::Colors;
    if (name == "layers" || name == "render") return SecIcon::Render;
    if (name == "manip") return SecIcon::Manip;
    if (name == "clipping") return SecIcon::Clipping;
    return SecIcon::Params;
}

gboolean drawSectionIcon(GtkWidget* w, cairo_t* cr, gpointer d) {
    setCairoColorFromStyle(cr, w);
    const auto kind = static_cast<SecIcon>(GPOINTER_TO_INT(d));
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    cairo_set_line_width(cr, 1.35);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (kind) {
        case SecIcon::Manip:
            cairo_move_to(cr, s * 0.5, s * 0.14);
            cairo_line_to(cr, s * 0.5, s * 0.86);
            cairo_move_to(cr, s * 0.14, s * 0.5);
            cairo_line_to(cr, s * 0.86, s * 0.5);
            cairo_move_to(cr, s * 0.36, s * 0.28);
            cairo_line_to(cr, s * 0.5, s * 0.14);
            cairo_line_to(cr, s * 0.64, s * 0.28);
            cairo_stroke(cr);
            break;
        case SecIcon::Render:
            cairo_move_to(cr, s * 0.5, s * 0.12);
            cairo_line_to(cr, s * 0.84, s * 0.32);
            cairo_line_to(cr, s * 0.84, s * 0.68);
            cairo_line_to(cr, s * 0.5, s * 0.88);
            cairo_line_to(cr, s * 0.16, s * 0.68);
            cairo_line_to(cr, s * 0.16, s * 0.32);
            cairo_close_path(cr);
            cairo_stroke(cr);
            break;
        case SecIcon::Colors:
            cairo_arc(cr, s * 0.5, s * 0.5, s * 0.35, 0.0, 2.0 * G_PI);
            cairo_stroke(cr);
            cairo_arc(cr, s * 0.5, s * 0.5, s * 0.13, 0.0, 2.0 * G_PI);
            cairo_fill(cr);
            break;
        case SecIcon::Clipping:
            cairo_rectangle(cr, s * 0.18, s * 0.18, s * 0.64, s * 0.64);
            cairo_move_to(cr, s * 0.1, s * 0.5);
            cairo_line_to(cr, s * 0.9, s * 0.5);
            cairo_stroke(cr);
            break;
        case SecIcon::Search:
            cairo_arc(cr, s * 0.44, s * 0.44, s * 0.27, 0.0, 2.0 * G_PI);
            cairo_move_to(cr, s * 0.64, s * 0.64);
            cairo_line_to(cr, s * 0.86, s * 0.86);
            cairo_stroke(cr);
            break;
        case SecIcon::Info:
            cairo_arc(cr, s * 0.5, s * 0.5, s * 0.36, 0.0, 2.0 * G_PI);
            cairo_move_to(cr, s * 0.5, s * 0.46);
            cairo_line_to(cr, s * 0.5, s * 0.72);
            cairo_stroke(cr);
            cairo_arc(cr, s * 0.5, s * 0.30, s * 0.06, 0.0, 2.0 * G_PI);
            cairo_fill(cr);
            break;
        case SecIcon::Params:
            for (double y: {0.28, 0.5, 0.72}) {
                cairo_move_to(cr, s * 0.14, s * y);
                cairo_line_to(cr, s * 0.86, s * y);
            }
            cairo_stroke(cr);
            cairo_arc(cr, s * 0.36, s * 0.28, s * 0.10, 0.0, 2.0 * G_PI);
            cairo_fill(cr);
            cairo_arc(cr, s * 0.66, s * 0.50, s * 0.10, 0.0, 2.0 * G_PI);
            cairo_fill(cr);
            cairo_arc(cr, s * 0.44, s * 0.72, s * 0.10, 0.0, 2.0 * G_PI);
            cairo_fill(cr);
            break;
        default:
            cairo_move_to(cr, s * 0.16, s * 0.76);
            cairo_curve_to(cr, s * 0.36, s * 0.16, s * 0.64, s * 0.84, s * 0.84, s * 0.24);
            cairo_stroke(cr);
            break;
    }
    return TRUE;
}

GtkWidget* makeSectionHeader(const char* text, SecIcon icon) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_widget_set_margin_bottom(row, 2);
    GtkWidget* ico = createCairoIcon(13, drawSectionIcon, GINT_TO_POINTER(static_cast<int>(icon)));
    gtk_style_context_add_class(gtk_widget_get_style_context(ico), "sersif-3d-sec-lbl");
    gtk_box_pack_start(GTK_BOX(row), ico, FALSE, FALSE, 0);

    GtkWidget* lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "sersif-3d-sec-lbl");
    gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
    gtk_widget_show_all(row);
    return row;
}

GtkWidget* makeCardBox(const char* cssClass = "sersif-3d-card") {
    GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), cssClass);
    return card;
}

void destroyContainerChildren(GtkWidget* container) {
    if (!container) return;
    GList* children = gtk_container_get_children(GTK_CONTAINER(container));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

std::string jsonScalarToString(const srb::json::JsonValue& v) {
    if (v.isString()) return v.asString();
    if (v.isInt()) return std::to_string(v.asInt());
    if (v.isDouble()) {
        char buf[G_ASCII_DTOSTR_BUF_SIZE]{};
        g_ascii_formatd(buf, sizeof(buf), "%.6g", v.asDouble());
        return std::string(buf);
    }
    if (v.isBool()) return v.asBool() ? "true" : "false";
    return {};
}

bool jsonValuesEqual(const srb::json::JsonValue& a, const srb::json::JsonValue& b) {
    if (a == b) return true;
    if (a.isNumber() && b.isNumber()) {
        return std::abs(a.asDouble() - b.asDouble()) < 1e-9;
    }
    if ((a.isString() || a.isNumber() || a.isBool()) && (b.isString() || b.isNumber() || b.isBool())) {
        return jsonScalarToString(a) == jsonScalarToString(b);
    }
    return false;
}

}  // namespace

static void showSectionWithChildren(GtkWidget* w) {
    if (!w) {
        return;
    }
    gtk_widget_set_no_show_all(w, FALSE);
    gtk_widget_show_all(w);
    gtk_widget_set_no_show_all(w, TRUE);
}

Floating3DInspectorPanel::Floating3DInspectorPanel(MainWindow* mainWindow, Control* control,
                                                   Floating3DOverlayController* overlayCtrl):
        mainWindow(mainWindow), control(control), overlayCtrl(overlayCtrl) {
    buildUi();
    updateTheme(this->mainWindow && !this->mainWindow->isDarkTheme());
    if (this->overlayCtrl) {
        this->overlayCtrl->setInspectorPanel(this);
    }
}

Floating3DInspectorPanel::~Floating3DInspectorPanel() {
    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(nullptr);
        overlayCtrl->setInspectorPanel(nullptr);
    }
    if (cssProvider) {
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(cssProvider));
        }
        g_object_unref(cssProvider);
        cssProvider = nullptr;
    }
    if (detachedWindow) {
        GtkWidget* dw = detachedWindow;
        g_object_remove_weak_pointer(G_OBJECT(dw), reinterpret_cast<gpointer*>(&detachedWindow));
        detachedWindow = nullptr;
        gtk_widget_destroy(dw);
    }
    if (rootHost) {
        GtkWidget* rh = rootHost;
        g_object_remove_weak_pointer(G_OBJECT(rh), reinterpret_cast<gpointer*>(&rootHost));
        rootHost = nullptr;
        gtk_widget_destroy(rh);
    }
}

void Floating3DInspectorPanel::buildUi() {
    rootHost = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    g_object_add_weak_pointer(G_OBJECT(rootHost), reinterpret_cast<gpointer*>(&rootHost));
    gtk_widget_set_name(rootHost, "sersif3DInspectorHost");
    gtk_widget_set_no_show_all(rootHost, TRUE);
    gtk_widget_set_vexpand(rootHost, TRUE);

    // Slim vertical tab shown only when inspector is collapsed while overlay is open
    collapseTabBtn = gtk_button_new();
    gtk_widget_set_can_focus(collapseTabBtn, FALSE);
    gtk_widget_set_no_show_all(collapseTabBtn, TRUE);
    gtk_widget_set_valign(collapseTabBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(collapseTabBtn, _("Expand 3D Inspector"));
    gtk_style_context_add_class(gtk_widget_get_style_context(collapseTabBtn), "sersif-3d-collapse-tab");
    gtk_container_add(GTK_CONTAINER(collapseTabBtn), createCairoIcon(14, drawChevronIcon, GINT_TO_POINTER(1)));
    g_signal_connect(collapseTabBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->toggleCollapsed();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(rootHost), collapseTabBtn, FALSE, FALSE, 0);

    revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 160);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    gtk_widget_set_vexpand(revealer, TRUE);

    dockSlot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(dockSlot, TRUE);
    gtk_container_add(GTK_CONTAINER(revealer), dockSlot);
    gtk_box_pack_start(GTK_BOX(rootHost), revealer, FALSE, FALSE, 0);

    panelContent = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(panelContent, "sersif3DInspectorPanel");
    gtk_widget_set_size_request(panelContent, 268, -1);
    gtk_widget_set_vexpand(panelContent, TRUE);
    gtk_container_add(GTK_CONTAINER(dockSlot), panelContent);

    // Header
    GtkWidget* headerBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(headerBox), "sersif-3d-hdr");

    backBtn = gtk_button_new();
    gtk_widget_set_can_focus(backBtn, FALSE);
    gtk_widget_set_no_show_all(backBtn, TRUE);
    gtk_widget_set_tooltip_text(backBtn, _("Back to 3D Shapes Library"));
    gtk_style_context_add_class(gtk_widget_get_style_context(backBtn), "sersif-3d-back-btn");
    GtkWidget* backBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_pack_start(GTK_BOX(backBox), createCairoIcon(13, drawBackArrowIcon), FALSE, FALSE, 0);
    GtkWidget* backLbl = gtk_label_new(_("Shapes"));
    gtk_widget_set_halign(backLbl, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(backLbl), 0.5f);
    gtk_box_pack_start(GTK_BOX(backBox), backLbl, FALSE, FALSE, 0);
    gtk_widget_show_all(backBox);
    gtk_container_add(GTK_CONTAINER(backBtn), backBox);
    g_signal_connect(backBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d); self && self->onBackToShapesCb) {
                             self->onBackToShapesCb();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(headerBox), backBtn, FALSE, FALSE, 0);

    titleLabel = gtk_label_new(_("3D Inspector"));
    gtk_widget_set_halign(titleLabel, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(titleLabel), 0.5f);
    gtk_label_set_ellipsize(GTK_LABEL(titleLabel), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(titleLabel), "sersif-3d-title");
    gtk_box_pack_start(GTK_BOX(headerBox), titleLabel, TRUE, TRUE, 0);

    auto makeIconHdrBtn = [](GtkWidget* iconWidget, const char* tip) {
        GtkWidget* b = gtk_button_new();
        gtk_widget_set_can_focus(b, FALSE);
        gtk_widget_set_tooltip_text(b, tip);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "sersif-3d-hdr-btn");
        gtk_container_add(GTK_CONTAINER(b), iconWidget);
        return b;
    };

    collapseBtn = makeIconHdrBtn(createCairoIcon(14, drawChevronIcon, GINT_TO_POINTER(0)), _("Collapse Inspector"));
    gtk_widget_set_no_show_all(collapseBtn, TRUE);
    g_signal_connect(collapseBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->toggleCollapsed();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(headerBox), collapseBtn, FALSE, FALSE, 0);

    detachBtn = makeIconHdrBtn(createCairoIcon(14, drawDetachIcon, this), _("Detach / Dock Inspector Window"));
    g_signal_connect(detachBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->toggleDetached();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(headerBox), detachBtn, FALSE, FALSE, 0);

    GtkWidget* closeBtn = makeIconHdrBtn(createCairoIcon(14, drawCloseIcon), _("Close 3D Overlay (Esc)"));
    g_signal_connect(closeBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d); self && self->overlayCtrl) {
                             self->overlayCtrl->close();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(headerBox), closeBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panelContent), headerBox, FALSE, FALSE, 0);

    // Subtle 1-line live interaction hint
    hintLbl = gtk_label_new(_("Drag 3D shape on board to rotate 360° • Scroll to zoom"));
    gtk_widget_set_halign(hintLbl, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(hintLbl), 0.5f);
    gtk_label_set_line_wrap(GTK_LABEL(hintLbl), TRUE);
    gtk_widget_set_margin_start(hintLbl, 10);
    gtk_widget_set_margin_end(hintLbl, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(hintLbl), "sersif-3d-hint");
    gtk_box_pack_start(GTK_BOX(panelContent), hintLbl, FALSE, FALSE, 0);

    // Scrollable body
    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroller, TRUE);

    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(body, 8);
    gtk_widget_set_margin_end(body, 8);
    gtk_widget_set_margin_top(body, 6);
    gtk_widget_set_margin_bottom(body, 16);
    gtk_container_add(GTK_CONTAINER(scroller), body);
    gtk_box_pack_start(GTK_BOX(panelContent), scroller, TRUE, TRUE, 0);

    // 0. Dynamic Shape Parameters (placed right at the top for immediate access without scrolling)
    dynamicParamsFrame = makeCardBox();
    gtk_widget_set_no_show_all(dynamicParamsFrame, TRUE);
    gtk_box_pack_start(GTK_BOX(dynamicParamsFrame), makeSectionHeader(_("SHAPE PARAMETERS"), SecIcon::Params), FALSE,
                       FALSE, 0);
    dynamicParamsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_show(dynamicParamsBox);
    gtk_box_pack_start(GTK_BOX(dynamicParamsFrame), dynamicParamsBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), dynamicParamsFrame, FALSE, FALSE, 0);

    // Generic Extension Controls Root (used in "controls" / "studio" inspectorMode; no .sersif-3d-card)
    controlsRootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_no_show_all(controlsRootBox, TRUE);
    tabsFlowBox = gtk_flow_box_new();
    gtk_widget_set_no_show_all(tabsFlowBox, TRUE);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(tabsFlowBox), GTK_SELECTION_NONE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(tabsFlowBox), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(tabsFlowBox), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(tabsFlowBox), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(tabsFlowBox), 4);
    gtk_box_pack_start(GTK_BOX(controlsRootBox), tabsFlowBox, FALSE, FALSE, 0);

    sectionsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_show(sectionsBox);
    gtk_box_pack_start(GTK_BOX(controlsRootBox), sectionsBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), controlsRootBox, FALSE, FALSE, 0);

    // 1. Manipulation Mode
    manipCard = makeCardBox();
    gtk_box_pack_start(GTK_BOX(manipCard), makeSectionHeader(_("MANIPULATION"), SecIcon::Manip), FALSE, FALSE, 0);
    GtkWidget* gizmoGrid = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(gizmoGrid), GTK_SELECTION_NONE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(gizmoGrid), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(gizmoGrid), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(gizmoGrid), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(gizmoGrid), 4);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(gizmoGrid), TRUE);

    struct ModeSpec {
        const char* id;
        const char* label;
    };
    const std::array<ModeSpec, 4> gizmoSpecs = {{
            {"orbit", _("Orbit")},
            {"translate", _("Move 3D")},
            {"rotate", _("Rotate 3D")},
            {"scale", _("Scale 3D")},
    }};
    for (const auto& sp: gizmoSpecs) {
        GtkWidget* pill = gtk_toggle_button_new_with_label(sp.label);
        gtk_widget_set_can_focus(pill, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-3d-pill");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pill), style.gizmoMode == sp.id ? TRUE : FALSE);
        using PillCtx = std::pair<Floating3DInspectorPanel*, std::string>;
        g_signal_connect_data(
                pill, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* ctx = static_cast<PillCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                    if (gtk_toggle_button_get_active(b)) {
                        ctx->first->style.gizmoMode = ctx->second;
                        ctx->first->syncStyleWidgetsFromState();
                        ctx->first->sendStyleUpdate();
                    } else if (ctx->first->style.gizmoMode == ctx->second) {
                        ctx->first->syncingFromWeb = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        ctx->first->syncingFromWeb = false;
                    }
                }),
                new PillCtx(this, sp.id), +[](gpointer d, GClosure*) { delete static_cast<PillCtx*>(d); },
                GConnectFlags(0));
        gtk_flow_box_insert(GTK_FLOW_BOX(gizmoGrid), pill, -1);
        gizmoPills.push_back({sp.id, pill});
    }
    gtk_box_pack_start(GTK_BOX(manipCard), gizmoGrid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), manipCard, FALSE, FALSE, 0);

    // 2. Render Mode (5 modes)
    renderCard = makeCardBox();
    gtk_box_pack_start(GTK_BOX(renderCard), makeSectionHeader(_("RENDER MODE"), SecIcon::Render), FALSE, FALSE, 0);
    GtkWidget* renderFlow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(renderFlow), GTK_SELECTION_NONE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(renderFlow), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(renderFlow), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(renderFlow), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(renderFlow), 4);

    const std::array<ModeSpec, 5> renderSpecs = {{
            {"solid-edges", _("Solid+Edges")},
            {"solid", _("Solid")},
            {"wireframe", _("Wireframe")},
            {"glass", _("Glass")},
            {"xray", _("X-Ray")},
    }};
    for (const auto& sp: renderSpecs) {
        GtkWidget* pill = gtk_toggle_button_new_with_label(sp.label);
        gtk_widget_set_can_focus(pill, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-3d-pill");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pill), style.renderMode == sp.id ? TRUE : FALSE);
        using PillCtx = std::pair<Floating3DInspectorPanel*, std::string>;
        g_signal_connect_data(
                pill, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* ctx = static_cast<PillCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                    if (gtk_toggle_button_get_active(b)) {
                        ctx->first->style.renderMode = ctx->second;
                        ctx->first->syncStyleWidgetsFromState();
                        ctx->first->sendStyleUpdate();
                    } else if (ctx->first->style.renderMode == ctx->second) {
                        ctx->first->syncingFromWeb = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        ctx->first->syncingFromWeb = false;
                    }
                }),
                new PillCtx(this, sp.id), +[](gpointer d, GClosure*) { delete static_cast<PillCtx*>(d); },
                GConnectFlags(0));
        gtk_flow_box_insert(GTK_FLOW_BOX(renderFlow), pill, -1);
        renderPills.push_back({sp.id, pill});
    }
    gtk_box_pack_start(GTK_BOX(renderCard), renderFlow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), renderCard, FALSE, FALSE, 0);

    // 3. Colors (Primary, Edge, Accent + quick swatches)
    colorsCard = makeCardBox();
    gtk_box_pack_start(GTK_BOX(colorsCard), makeSectionHeader(_("COLORS"), SecIcon::Colors), FALSE, FALSE, 0);
    auto makeColorRow = [this](GtkWidget* parentBox, const char* labelText, std::string* targetHex,
                               GtkWidget** outBtn, const std::array<const char*, 4>& swatches) {
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* lbl = gtk_label_new(labelText);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

        for (const char* hex: swatches) {
            GtkWidget* sw = gtk_button_new();
            gtk_widget_set_can_focus(sw, FALSE);
            gtk_widget_set_size_request(sw, 20, 20);
            gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
            gtk_widget_set_tooltip_text(sw, hex);
            gtk_style_context_add_class(gtk_widget_get_style_context(sw), "sersif-3d-swatch");
            GtkWidget* dot = gtk_drawing_area_new();
            gtk_widget_set_size_request(dot, 14, 14);
            const std::string hexStr(hex);
            g_signal_connect_data(
                    dot, "draw",
                    G_CALLBACK(+[](GtkWidget*, cairo_t* cr, gpointer d) -> gboolean {
                        const auto* colStr = static_cast<std::string*>(d);
                        const GdkRGBA c = hexToRgba(*colStr);
                        cairo_arc(cr, 7.0, 7.0, 5.8, 0.0, 2.0 * G_PI);
                        gdk_cairo_set_source_rgba(cr, &c);
                        cairo_fill_preserve(cr);
                        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.25);
                        cairo_set_line_width(cr, 1.0);
                        cairo_stroke(cr);
                        return TRUE;
                    }),
                    new std::string(hexStr), +[](gpointer d, GClosure*) { delete static_cast<std::string*>(d); },
                    GConnectFlags(0));
            gtk_container_add(GTK_CONTAINER(sw), dot);

            using SwCtx = std::pair<Floating3DInspectorPanel*, std::pair<std::string*, std::string>>;
            g_signal_connect_data(
                    sw, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer d) {
                        auto* ctx = static_cast<SwCtx*>(d);
                        if (!ctx || !ctx->first) return;
                        *ctx->second.first = ctx->second.second;
                        ctx->first->syncStyleWidgetsFromState();
                        ctx->first->sendStyleUpdate();
                    }),
                    new SwCtx(this, {targetHex, hexStr}),
                    +[](gpointer d, GClosure*) { delete static_cast<SwCtx*>(d); }, GConnectFlags(0));
            gtk_box_pack_start(GTK_BOX(row), sw, FALSE, FALSE, 0);
        }

        const GdkRGBA initCol = hexToRgba(*targetHex);
        GtkWidget* cbtn = gtk_color_button_new_with_rgba(&initCol);
        gtk_widget_set_can_focus(cbtn, FALSE);
        gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(cbtn), FALSE);
        using BtnCtx = std::pair<Floating3DInspectorPanel*, std::string*>;
        g_signal_connect_data(
                cbtn, "color-set",
                G_CALLBACK(+[](GtkColorButton* b, gpointer d) {
                    auto* ctx = static_cast<BtnCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                    GdkRGBA rgba{};
                    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(b), &rgba);
                    *ctx->second = rgbaToHex(rgba);
                    ctx->first->sendStyleUpdate();
                }),
                new BtnCtx(this, targetHex), +[](gpointer d, GClosure*) { delete static_cast<BtnCtx*>(d); },
                GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(row), cbtn, FALSE, FALSE, 0);
        *outBtn = cbtn;
        gtk_box_pack_start(GTK_BOX(parentBox), row, FALSE, FALSE, 0);
    };

    makeColorRow(colorsCard, _("Primary"), &style.primaryColor, &primaryColorBtn,
                 {"#38bdf8", "#818cf8", "#10b981", "#f43f5e"});
    makeColorRow(colorsCard, _("Edges"), &style.edgeColor, &edgeColorBtn,
                 {"#e2e8f0", "#0f172a", "#94a3b8", "#38bdf8"});
    makeColorRow(colorsCard, _("Accent"), &style.accentColor, &accentColorBtn,
                 {"#f59e0b", "#ec4899", "#22d3ee", "#a855f7"});
    gtk_box_pack_start(GTK_BOX(body), colorsCard, FALSE, FALSE, 0);

    // 4. Opacity, Scale, Toggles
    transformCard = makeCardBox();
    auto makeSliderRow = [](GtkWidget* parentBox, const char* labelText, double minV, double maxV, double stepV,
                            double initV, GtkWidget** outScale, GCallback onChange, gpointer userData) {
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget* lbl = gtk_label_new(labelText);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
        gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
        GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, minV, maxV, stepV);
        gtk_range_set_value(GTK_RANGE(sc), initV);
        gtk_scale_set_value_pos(GTK_SCALE(sc), GTK_POS_RIGHT);
        gtk_scale_set_digits(GTK_SCALE(sc), 2);
        g_signal_connect(sc, "value-changed", onChange, userData);
        gtk_box_pack_start(GTK_BOX(box), sc, FALSE, FALSE, 0);
        *outScale = sc;
        gtk_box_pack_start(GTK_BOX(parentBox), box, FALSE, FALSE, 0);
    };

    makeSliderRow(transformCard, _("Opacity"), 0.15, 1.0, 0.05, style.opacity, &opacityScale,
                  G_CALLBACK(+[](GtkRange* r, gpointer d) {
                      auto* self = static_cast<Floating3DInspectorPanel*>(d);
                      if (!self || self->syncingFromWeb) return;
                      self->style.opacity = gtk_range_get_value(r);
                      self->sendStyleUpdate();
                  }),
                  this);

    auto makeSwitchRow = [this](GtkWidget* parentBox, const char* labelText, bool initVal, GtkWidget** outSw,
                                bool* targetBool) {
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(row), "sersif-3d-switch-row");
        GtkWidget* lbl = gtk_label_new(labelText);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
        GtkWidget* sw = gtk_switch_new();
        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
        gtk_switch_set_active(GTK_SWITCH(sw), initVal ? TRUE : FALSE);
        using SwBoolCtx = std::pair<Floating3DInspectorPanel*, bool*>;
        g_signal_connect_data(
                sw, "notify::active",
                G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer d) {
                    auto* ctx = static_cast<SwBoolCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                    *ctx->second = (gtk_switch_get_active(GTK_SWITCH(obj)) != FALSE);
                    ctx->first->sendStyleUpdate();
                }),
                new SwBoolCtx(this, targetBool), +[](gpointer d, GClosure*) { delete static_cast<SwBoolCtx*>(d); },
                GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(row), sw, FALSE, FALSE, 0);
        *outSw = sw;
        gtk_box_pack_start(GTK_BOX(parentBox), row, FALSE, FALSE, 0);
    };

    makeSwitchRow(transformCard, _("Show Frame"), style.showFrame, &frameSwitch, &style.showFrame);
    makeSwitchRow(transformCard, _("Show Axes"), style.showAxes, &axesSwitch, &style.showAxes);
    makeSwitchRow(transformCard, _("Show Labels"), style.showLabels, &labelsSwitch, &style.showLabels);
    makeSwitchRow(transformCard, _("Auto-Rotate"), style.autoRotate, &autoRotateSwitch, &style.autoRotate);
    gtk_box_pack_start(GTK_BOX(body), transformCard, FALSE, FALSE, 0);

    // 5. Cross-Section Clipping Plane
    clipCard = makeCardBox();
    gtk_box_pack_start(GTK_BOX(clipCard), makeSectionHeader(_("CROSS-SECTION CLIPPING"), SecIcon::Clipping), FALSE,
                       FALSE, 0);
    makeSwitchRow(clipCard, _("Enable Clipping"), style.clipEnabled, &clipSwitch, &style.clipEnabled);

    GtkWidget* clipAxisRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    for (const char* ax: {"x", "y", "z"}) {
        const char* upper = (ax[0] == 'x') ? "X" : (ax[0] == 'y' ? "Y" : "Z");
        GtkWidget* pill = gtk_toggle_button_new_with_label(upper);
        gtk_widget_set_can_focus(pill, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-3d-pill");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pill), style.clipAxis == ax ? TRUE : FALSE);
        using AxCtx = std::pair<Floating3DInspectorPanel*, std::string>;
        g_signal_connect_data(
                pill, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* ctx = static_cast<AxCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                    if (gtk_toggle_button_get_active(b)) {
                        ctx->first->style.clipAxis = ctx->second;
                        ctx->first->syncStyleWidgetsFromState();
                        ctx->first->sendStyleUpdate();
                    } else if (ctx->first->style.clipAxis == ctx->second) {
                        ctx->first->syncingFromWeb = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        ctx->first->syncingFromWeb = false;
                    }
                }),
                new AxCtx(this, ax), +[](gpointer d, GClosure*) { delete static_cast<AxCtx*>(d); },
                GConnectFlags(0));
        gtk_box_pack_start(GTK_BOX(clipAxisRow), pill, TRUE, TRUE, 0);
        clipAxisPills.push_back({ax, pill});
    }
    gtk_box_pack_start(GTK_BOX(clipCard), clipAxisRow, FALSE, FALSE, 0);

    makeSliderRow(clipCard, _("Clip Offset"), -2.5, 2.5, 0.05, style.clipOffset, &clipOffsetScale,
                  G_CALLBACK(+[](GtkRange* r, gpointer d) {
                      auto* self = static_cast<Floating3DInspectorPanel*>(d);
                      if (!self || self->syncingFromWeb) return;
                      self->style.clipOffset = gtk_range_get_value(r);
                      self->sendStyleUpdate();
                  }),
                  this);
    gtk_box_pack_start(GTK_BOX(body), clipCard, FALSE, FALSE, 0);

    // 7. Formula Plotter (surf-plotter)
    formulaSection = makeCardBox();
    gtk_widget_set_no_show_all(formulaSection, TRUE);
    gtk_box_pack_start(GTK_BOX(formulaSection), makeSectionHeader(_("SURFACE FORMULA z = f(x, y)"), SecIcon::Formula),
                       FALSE, FALSE, 0);
    formulaEntry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(formulaEntry), "sin(x) * cos(y)");
    g_signal_connect(formulaEntry, "activate", G_CALLBACK(+[](GtkEntry*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->sendFormulaUpdate();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(formulaSection), formulaEntry, FALSE, FALSE, 0);

    GtkWidget* formulaBtnRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget* applyFormulaBtn = gtk_button_new_with_label(_("Plot Formula"));
    gtk_widget_set_can_focus(applyFormulaBtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(applyFormulaBtn), "sersif-3d-btn");
    g_signal_connect(applyFormulaBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->sendFormulaUpdate();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(formulaBtnRow), applyFormulaBtn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(formulaSection), formulaBtnRow, FALSE, FALSE, 0);

    GtkWidget* formulaPresets = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(formulaPresets), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(formulaPresets), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(formulaPresets), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(formulaPresets), 4);
    for (const char* expr: {"sin(x)*cos(y)", "x^2 - y^2", "cos(sqrt(x^2+y^2))", "sin(x*y)"}) {
        GtkWidget* pb = gtk_button_new_with_label(expr);
        gtk_widget_set_can_focus(pb, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(pb), "sersif-3d-preset");
        using ExprCtx = std::pair<Floating3DInspectorPanel*, std::string>;
        g_signal_connect_data(
                pb, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<ExprCtx*>(d);
                    if (!ctx || !ctx->first) return;
                    gtk_entry_set_text(GTK_ENTRY(ctx->first->formulaEntry), ctx->second.c_str());
                    ctx->first->sendFormulaUpdate();
                }),
                new ExprCtx(this, expr), +[](gpointer d, GClosure*) { delete static_cast<ExprCtx*>(d); },
                GConnectFlags(0));
        gtk_flow_box_insert(GTK_FLOW_BOX(formulaPresets), pb, -1);
    }
    gtk_box_pack_start(GTK_BOX(formulaSection), formulaPresets, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), formulaSection, FALSE, FALSE, 0);

    // 8. Parametric Surface (surf-parametric)
    parametricSection = makeCardBox();
    gtk_widget_set_no_show_all(parametricSection, TRUE);
    gtk_box_pack_start(GTK_BOX(parametricSection),
                       makeSectionHeader(_("PARAMETRIC SURFACE (u, v)"), SecIcon::Parametric), FALSE, FALSE, 0);
    auto makeLabeledEntry = [this](GtkWidget* parent, const char* lblText, const char* defVal, GtkWidget** outEntry) {
        GtkWidget* r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget* l = gtk_label_new(lblText);
        gtk_widget_set_size_request(l, 48, -1);
        gtk_widget_set_halign(l, GTK_ALIGN_START);
        gtk_label_set_yalign(GTK_LABEL(l), 0.5f);
        GtkWidget* e = gtk_entry_new();
        gtk_entry_set_text(GTK_ENTRY(e), defVal);
        g_signal_connect(e, "activate", G_CALLBACK(+[](GtkEntry*, gpointer d) {
                             if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                                 self->sendParametricUpdate();
                             }
                         }),
                         this);
        gtk_box_pack_start(GTK_BOX(r), l, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(r), e, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(parent), r, FALSE, FALSE, 0);
        *outEntry = e;
    };
    makeLabeledEntry(parametricSection, "x(u,v)", "(1.5+0.5*cos(v))*cos(u)", &paramFxEntry);
    makeLabeledEntry(parametricSection, "y(u,v)", "0.5*sin(v)", &paramFyEntry);
    makeLabeledEntry(parametricSection, "z(u,v)", "(1.5+0.5*cos(v))*sin(u)", &paramFzEntry);

    GtkWidget* uvRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    auto makeRangeEntry = [](GtkWidget* parent, const char* ph, const char* val, GtkWidget** outE) {
        GtkWidget* e = gtk_entry_new();
        gtk_entry_set_width_chars(GTK_ENTRY(e), 5);
        gtk_entry_set_placeholder_text(GTK_ENTRY(e), ph);
        gtk_entry_set_text(GTK_ENTRY(e), val);
        gtk_box_pack_start(GTK_BOX(parent), e, TRUE, TRUE, 0);
        *outE = e;
    };
    makeRangeEntry(uvRow, "u0", "0", &paramUMinEntry);
    makeRangeEntry(uvRow, "u1", "6.2832", &paramUMaxEntry);
    makeRangeEntry(uvRow, "v0", "0", &paramVMinEntry);
    makeRangeEntry(uvRow, "v1", "6.2832", &paramVMaxEntry);
    gtk_box_pack_start(GTK_BOX(parametricSection), uvRow, FALSE, FALSE, 0);

    GtkWidget* applyParamBtn = gtk_button_new_with_label(_("Apply Parametric"));
    gtk_widget_set_can_focus(applyParamBtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(applyParamBtn), "sersif-3d-btn");
    g_signal_connect(applyParamBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->sendParametricUpdate();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(parametricSection), applyParamBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), parametricSection, FALSE, FALSE, 0);

    // 9. Custom Model Import
    importSection = makeCardBox();
    gtk_widget_set_no_show_all(importSection, TRUE);
    gtk_box_pack_start(GTK_BOX(importSection), makeSectionHeader(_("3D MODEL IMPORT"), SecIcon::Import), FALSE, FALSE,
                       0);
    GtkWidget* importBtn = gtk_button_new_with_label(_("Import .GLB / .GLTF / .OBJ / .STL..."));
    gtk_widget_set_can_focus(importBtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(importBtn), "sersif-3d-btn");
    g_signal_connect(importBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                             self->handleImportCustomModel();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(importSection), importBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), importSection, FALSE, FALSE, 0);

    // Telemetry line
    telemetryLabel = gtk_label_new("");
    gtk_widget_set_halign(telemetryLabel, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(telemetryLabel), 0.5f);
    gtk_label_set_line_wrap(GTK_LABEL(telemetryLabel), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(telemetryLabel), "sersif-3d-telemetry");
    gtk_box_pack_start(GTK_BOX(body), telemetryLabel, FALSE, FALSE, 0);

    gtk_widget_show_all(body);

    // Footer (Optional Stamp Target + Reset + Stamp)
    GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(footer), "sersif-3d-footer");

    stampTargetRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_no_show_all(stampTargetRow, TRUE);
    GtkWidget* targetLbl = gtk_label_new(_("Target"));
    gtk_widget_set_halign(targetLbl, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(targetLbl), 0.5f);
    gtk_widget_show(targetLbl);
    gtk_box_pack_start(GTK_BOX(stampTargetRow), targetLbl, FALSE, FALSE, 0);

    stampTargetCombo = gtk_combo_box_text_new();
    gtk_widget_set_can_focus(stampTargetCombo, FALSE);
    if (GList* cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(stampTargetCombo))) {
        if (cells->data) {
            g_object_set(cells->data, "ellipsize", PANGO_ELLIPSIZE_END, nullptr);
        }
        g_list_free(cells);
    }
    gtk_widget_show(stampTargetCombo);
    g_signal_connect(stampTargetCombo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer d) {
                         auto* self = static_cast<Floating3DInspectorPanel*>(d);
                         if (!self || self->syncingFromWeb) return;
                         if (const char* id = gtk_combo_box_get_active_id(cb)) {
                             self->sendParamUpdate(self->stampTargetKey, srb::json::JsonValue(std::string(id)));
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(stampTargetRow), stampTargetCombo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(footer), stampTargetRow, FALSE, FALSE, 0);

    GtkWidget* footerBtns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    resetBtn = gtk_button_new_with_label(_("Reset View"));
    gtk_widget_set_can_focus(resetBtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(resetBtn), "sersif-3d-btn");
    g_signal_connect(resetBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         auto* self = static_cast<Floating3DInspectorPanel*>(d);
                         if (!self || !self->overlayCtrl) return;
                         if (self->controlsMode && !self->resetActionName.empty()) {
                             self->sendInvokeAction(self->resetActionName);
                         } else {
                             srb::json::JsonValue msg = srb::json::JsonValue::object();
                             msg["type"] = "resetCamera";
                             self->overlayCtrl->postWebMessage(msg.dump());
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(footerBtns), resetBtn, TRUE, TRUE, 0);

    stampBtn = gtk_button_new_with_label(_("Stamp 2D Image"));
    gtk_widget_set_can_focus(stampBtn, FALSE);
    gtk_widget_set_tooltip_text(stampBtn, _("Freeze a high-DPI transparent 2D image onto the page to draw over and export to PDF"));
    gtk_style_context_add_class(gtk_widget_get_style_context(stampBtn), "sersif-3d-primary-btn");
    g_signal_connect(stampBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<Floating3DInspectorPanel*>(d); self && self->overlayCtrl) {
                             srb::json::JsonValue msg = srb::json::JsonValue::object();
                             msg["type"] = "stampRequest";
                             self->overlayCtrl->postWebMessage(msg.dump());
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(footerBtns), stampBtn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(footer), footerBtns, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(panelContent), footer, FALSE, FALSE, 0);
    gtk_widget_show_all(panelContent);
    gtk_widget_show(dockSlot);
    gtk_widget_show(revealer);

    updateSectionVisibility();
}

void Floating3DInspectorPanel::setEmbeddedCallbacks(std::function<void()> onBackToShapes,
                                                    std::function<void()> onShow, std::function<void()> onHide,
                                                    std::function<void()> onToggleDetach) {
    embeddedMode = true;
    onBackToShapesCb = std::move(onBackToShapes);
    onShowCb = std::move(onShow);
    onHideCb = std::move(onHide);
    onToggleDetachCb = std::move(onToggleDetach);
    if (backBtn) {
        gtk_widget_set_visible(backBtn, showBackButton ? TRUE : FALSE);
    }
    if (collapseBtn) {
        gtk_widget_hide(collapseBtn);
    }
    if (collapseTabBtn) {
        gtk_widget_hide(collapseTabBtn);
    }
    if (rootHost) {
        gtk_widget_show(rootHost);
    }
    if (revealer) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
}

void Floating3DInspectorPanel::setEmbeddedDetachedState(bool isDetached) {
    embeddedDetached = isDetached;
    if (detachBtn) {
        gtk_widget_set_tooltip_text(detachBtn, isDetached ? _("Dock to Left Sidebar") : _("Detach Window"));
        gtk_widget_queue_draw(detachBtn);
    }
}

void Floating3DInspectorPanel::setShowBackButton(bool show) {
    showBackButton = show;
    if (backBtn) {
        gtk_widget_set_visible(backBtn, (embeddedMode && showBackButton) ? TRUE : FALSE);
    }
}

void Floating3DInspectorPanel::showForOverlay(std::string_view title) {
    overlayVisible = true;
    if (titleLabel && !title.empty()) {
        const std::string tStr(title);
        gtk_label_set_text(GTK_LABEL(titleLabel), tStr.c_str());
    }
    if (backBtn && embeddedMode) {
        gtk_widget_set_visible(backBtn, showBackButton ? TRUE : FALSE);
    }
    if (detached && detachedWindow) {
        gtk_widget_hide(rootHost);
        gtk_widget_show(detachedWindow);
    } else if (embeddedMode) {
        gtk_widget_show(rootHost);
        gtk_widget_hide(collapseTabBtn);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
        if (onShowCb) {
            onShowCb();
        }
    } else {
        gtk_widget_show(rootHost);
        if (collapsed) {
            gtk_widget_show(collapseTabBtn);
            gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
        } else {
            gtk_widget_hide(collapseTabBtn);
            gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
        }
    }
}

void Floating3DInspectorPanel::hidePanel() {
    overlayVisible = false;
    if (detachedWindow) {
        gtk_widget_hide(detachedWindow);
    }
    if (embeddedMode) {
        if (onHideCb) {
            onHideCb();
        }
    } else if (rootHost) {
        gtk_widget_hide(rootHost);
    }
}

void Floating3DInspectorPanel::toggleCollapsed() {
    if (detached) {
        return;
    }
    collapsed = !collapsed;
    if (collapsed) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
        gtk_widget_show(collapseTabBtn);
    } else {
        gtk_widget_hide(collapseTabBtn);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
}

void Floating3DInspectorPanel::toggleDetached() {
    if (embeddedMode && onToggleDetachCb) {
        onToggleDetachCb();
        return;
    }
    if (detached) {
        dockBack();
        return;
    }
    if (!detachedWindow) {
        detachedWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        g_object_add_weak_pointer(G_OBJECT(detachedWindow), reinterpret_cast<gpointer*>(&detachedWindow));
        gtk_widget_set_name(detachedWindow, "sersif3DInspectorWindow");
        gtk_window_set_title(GTK_WINDOW(detachedWindow), _("3D Inspector"));
        gtk_window_set_type_hint(GTK_WINDOW(detachedWindow), GDK_WINDOW_TYPE_HINT_UTILITY);
        gtk_window_set_skip_taskbar_hint(GTK_WINDOW(detachedWindow), TRUE);
        gtk_window_set_default_size(GTK_WINDOW(detachedWindow), 282, 580);
        if (mainWindow && mainWindow->getWindow()) {
            gtk_window_set_transient_for(GTK_WINDOW(detachedWindow), GTK_WINDOW(mainWindow->getWindow()));
        }
        g_signal_connect(detachedWindow, "delete-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                             if (auto* self = static_cast<Floating3DInspectorPanel*>(d)) {
                                 self->dockBack();
                             }
                             return TRUE;
                         }),
                         this);
    }

    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(detachedWindow);
    }

    g_object_ref(panelContent);
    if (GtkWidget* curParent = gtk_widget_get_parent(panelContent)) {
        gtk_container_remove(GTK_CONTAINER(curParent), panelContent);
    }
    gtk_container_add(GTK_CONTAINER(detachedWindow), panelContent);
    g_object_unref(panelContent);

    detached = true;
    collapsed = false;
    gtk_widget_set_tooltip_text(detachBtn, _("Dock Inspector to Side Panel"));
    gtk_widget_queue_draw(detachBtn);
    gtk_widget_hide(collapseBtn);
    gtk_widget_hide(rootHost);
    if (overlayVisible) {
        gtk_widget_show_all(detachedWindow);
    }
}

void Floating3DInspectorPanel::dockBack() {
    if (!detached) {
        return;
    }
    g_object_ref(panelContent);
    if (GtkWidget* curParent = gtk_widget_get_parent(panelContent)) {
        gtk_container_remove(GTK_CONTAINER(curParent), panelContent);
    }
    gtk_container_add(GTK_CONTAINER(dockSlot), panelContent);
    g_object_unref(panelContent);

    if (detachedWindow) {
        gtk_widget_hide(detachedWindow);
    }
    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(nullptr);
    }

    detached = false;
    gtk_widget_set_tooltip_text(detachBtn, _("Detach Inspector Window"));
    gtk_widget_queue_draw(detachBtn);
    if (!embeddedMode) {
        gtk_widget_show(collapseBtn);
    }
    if (overlayVisible) {
        gtk_widget_show(rootHost);
        gtk_widget_hide(collapseTabBtn);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
}

void Floating3DInspectorPanel::setSelected(bool selected) {
    (void)selected;
}

void Floating3DInspectorPanel::updateSectionVisibility() {
    if (controlsMode) {
        for (GtkWidget* w: {dynamicParamsFrame, manipCard, renderCard, colorsCard, transformCard, clipCard,
                            formulaSection, parametricSection, importSection}) {
            if (w) {
                gtk_widget_hide(w);
            }
        }
        if (controlsRootBox) {
            gtk_widget_set_no_show_all(controlsRootBox, FALSE);
            gtk_widget_show(controlsRootBox);
            gtk_widget_set_no_show_all(controlsRootBox, TRUE);
        }
        return;
    }

    if (controlsRootBox) {
        gtk_widget_hide(controlsRootBox);
    }
    if (stampTargetRow) {
        gtk_widget_hide(stampTargetRow);
    }
    for (GtkWidget* w: {manipCard, renderCard, colorsCard, transformCard, clipCard}) {
        showSectionWithChildren(w);
    }

    const bool isFormula = (activeModelId == "surf-plotter");
    const bool isParametric = (activeModelId == "surf-parametric");
    const bool isCustom = (activeModelId == "custom-model");

    if (formulaSection) {
        if (isFormula) {
            showSectionWithChildren(formulaSection);
        } else {
            gtk_widget_hide(formulaSection);
        }
    }
    if (parametricSection) {
        if (isParametric) {
            showSectionWithChildren(parametricSection);
        } else {
            gtk_widget_hide(parametricSection);
        }
    }
    if (importSection) {
        if (isCustom) {
            showSectionWithChildren(importSection);
        } else {
            gtk_widget_hide(importSection);
        }
    }
}

void Floating3DInspectorPanel::syncStyleWidgetsFromState() {
    syncingFromWeb = true;
    for (const auto& p: gizmoPills) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn), (p.id == style.gizmoMode) ? TRUE : FALSE);
    }
    for (const auto& p: renderPills) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn), (p.id == style.renderMode) ? TRUE : FALSE);
    }
    for (const auto& p: clipAxisPills) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn), (p.id == style.clipAxis) ? TRUE : FALSE);
    }
    if (primaryColorBtn) {
        const GdkRGBA c = hexToRgba(style.primaryColor, "#38bdf8");
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(primaryColorBtn), &c);
    }
    if (edgeColorBtn) {
        const GdkRGBA c = hexToRgba(style.edgeColor, "#e2e8f0");
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(edgeColorBtn), &c);
    }
    if (accentColorBtn) {
        const GdkRGBA c = hexToRgba(style.accentColor, "#f59e0b");
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(accentColorBtn), &c);
    }
    if (opacityScale) {
        gtk_range_set_value(GTK_RANGE(opacityScale), style.opacity);
    }
    if (frameSwitch) {
        gtk_switch_set_active(GTK_SWITCH(frameSwitch), style.showFrame ? TRUE : FALSE);
    }
    if (axesSwitch) {
        gtk_switch_set_active(GTK_SWITCH(axesSwitch), style.showAxes ? TRUE : FALSE);
    }
    if (labelsSwitch) {
        gtk_switch_set_active(GTK_SWITCH(labelsSwitch), style.showLabels ? TRUE : FALSE);
    }
    if (autoRotateSwitch) {
        gtk_switch_set_active(GTK_SWITCH(autoRotateSwitch), style.autoRotate ? TRUE : FALSE);
    }
    if (clipSwitch) {
        gtk_switch_set_active(GTK_SWITCH(clipSwitch), style.clipEnabled ? TRUE : FALSE);
    }
    if (clipOffsetScale) {
        gtk_range_set_value(GTK_RANGE(clipOffsetScale), style.clipOffset);
    }
    syncingFromWeb = false;
}

void Floating3DInspectorPanel::sendStyleUpdate() {
    if (!overlayCtrl || syncingFromWeb) {
        return;
    }
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setStyle";
    msg["renderMode"] = style.renderMode;
    msg["primaryColor"] = style.primaryColor;
    msg["edgeColor"] = style.edgeColor;
    msg["accentColor"] = style.accentColor;
    msg["opacity"] = style.opacity;
    msg["showFrame"] = style.showFrame;
    msg["showAxes"] = style.showAxes;
    msg["showLabels"] = style.showLabels;
    msg["autoRotate"] = style.autoRotate;
    msg["clipEnabled"] = style.clipEnabled;
    msg["clipAxis"] = style.clipAxis;
    msg["clipOffset"] = style.clipOffset;
    msg["scale"] = style.scale;
    msg["gizmoMode"] = style.gizmoMode;
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::sendParamUpdate(std::string_view key, const srb::json::JsonValue& val) {
    if (!overlayCtrl || syncingFromWeb || key.empty()) {
        return;
    }
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setParam";
    msg["key"] = std::string(key);
    msg["value"] = val;
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::sendInvokeAction(std::string_view action, const srb::json::JsonValue& val) {
    if (!overlayCtrl || syncingFromWeb || action.empty()) {
        return;
    }
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "invokeAction";
    msg["action"] = std::string(action);
    if (!val.isNull()) {
        msg["value"] = val;
    }
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::sendFormulaUpdate() {
    if (!overlayCtrl || !formulaEntry) {
        return;
    }
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setFormula";
    msg["expr"] = std::string(gtk_entry_get_text(GTK_ENTRY(formulaEntry)));
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::sendParametricUpdate() {
    if (!overlayCtrl || !paramFxEntry) {
        return;
    }
    auto parseDouble = [](GtkWidget* e, double def) {
        const char* txt = e ? gtk_entry_get_text(GTK_ENTRY(e)) : nullptr;
        if (!txt || !*txt) return def;
        char* endp = nullptr;
        const double v = g_ascii_strtod(txt, &endp);
        return (endp != txt) ? v : def;
    };
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "setParametric";
    msg["fx"] = std::string(gtk_entry_get_text(GTK_ENTRY(paramFxEntry)));
    msg["fy"] = std::string(gtk_entry_get_text(GTK_ENTRY(paramFyEntry)));
    msg["fz"] = std::string(gtk_entry_get_text(GTK_ENTRY(paramFzEntry)));
    msg["uMin"] = parseDouble(paramUMinEntry, 0.0);
    msg["uMax"] = parseDouble(paramUMaxEntry, 6.2831853);
    msg["vMin"] = parseDouble(paramVMinEntry, 0.0);
    msg["vMax"] = parseDouble(paramVMaxEntry, 6.2831853);
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::handleImportCustomModel() {
    if (!mainWindow || !mainWindow->getWindow() || !overlayCtrl) {
        return;
    }
    GtkFileChooserNative* native = gtk_file_chooser_native_new(
            _("Import 3D Model"), GTK_WINDOW(mainWindow->getWindow()), GTK_FILE_CHOOSER_ACTION_OPEN, _("_Import"),
            _("_Cancel"));
    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, _("3D Models (*.glb, *.gltf, *.obj, *.stl)"));
    for (const char* pat: {"*.glb", "*.GLB", "*.gltf", "*.GLTF", "*.obj", "*.OBJ", "*.stl", "*.STL"}) {
        gtk_file_filter_add_pattern(filter, pat);
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(native), filter);

    Floating3DOverlayController::setExternalObscured(true);
    const gint res = gtk_native_dialog_run(GTK_NATIVE_DIALOG(native));
    Floating3DOverlayController::setExternalObscured(false);

    std::string chosenPath;
    if (res == GTK_RESPONSE_ACCEPT) {
        if (char* fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(native))) {
            chosenPath = fname;
            g_free(fname);
        }
    }
    g_object_unref(native);

    if (chosenPath.empty()) {
        return;
    }

    const fs::path p = fs::path(std::u8string(reinterpret_cast<const char8_t*>(chosenPath.data()), chosenPath.size()));
    std::error_code ec;
    const uint64_t fsize = fs::file_size(p, ec);
    if (ec || fsize == 0 || fsize > MAX_CUSTOM_MODEL_BYTES) {
        if (telemetryLabel) {
            gtk_label_set_text(GTK_LABEL(telemetryLabel), _("Model file missing or exceeds 16 MiB limit."));
        }
        return;
    }

    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        return;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(fsize));
    ifs.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(fsize));
    if (!ifs.good() && !ifs.eof()) {
        return;
    }

    std::string ext = toLowerAscii(p.extension().string());
    if (!ext.empty() && ext.front() == '.') {
        ext.erase(ext.begin());
    }
    const auto u8Name = p.filename().u8string();
    const std::string fnameUtf8(reinterpret_cast<const char*>(u8Name.data()), u8Name.size());

    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["type"] = "importModelData";
    msg["format"] = ext;
    msg["filename"] = fnameUtf8;
    msg["dataBase64"] = srb::crypto::encodeBase64(std::span<const uint8_t>(bytes.data(), bytes.size()));
    overlayCtrl->postWebMessage(msg.dump());
}

void Floating3DInspectorPanel::rebuildDynamicParams(const srb::json::JsonValue* paramsArr) {
    if (!dynamicParamsBox || !dynamicParamsFrame) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(dynamicParamsBox));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    if (!paramsArr || !paramsArr->isArray() || paramsArr->asArray().empty()) {
        gtk_widget_hide(dynamicParamsFrame);
        return;
    }

    syncingFromWeb = true;
    for (const auto& pObj: paramsArr->asArray()) {
        if (!pObj.isObject()) {
            continue;
        }
        const std::string key = pObj.getString("key");
        if (key.empty()) {
            continue;
        }
        const std::string label = pObj.getString("label", key);
        const std::string pType = pObj.getString("type", "range");

        if (pType == "range" || pType == "number") {
            const double mn = pObj.getDouble("min", 0.0);
            const double mx = pObj.getDouble("max", 10.0);
            const double step = std::max(0.001, pObj.getDouble("step", 0.1));
            const double val = pObj.getDouble("value", mn);

            GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            GtkWidget* lbl = gtk_label_new(label.c_str());
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);

            GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, mn, std::max(mn + step, mx), step);
            gtk_range_set_value(GTK_RANGE(sc), val);
            gtk_scale_set_value_pos(GTK_SCALE(sc), GTK_POS_RIGHT);
            using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
            g_signal_connect_data(
                    sc, "value-changed",
                    G_CALLBACK(+[](GtkRange* r, gpointer d) {
                        auto* ctx = static_cast<ParamCtx*>(d);
                        if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                        ctx->first->sendParamUpdate(ctx->second, srb::json::JsonValue(gtk_range_get_value(r)));
                    }),
                    new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                    GConnectFlags(0));
            gtk_box_pack_start(GTK_BOX(box), sc, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(dynamicParamsBox), box, FALSE, FALSE, 0);
        } else if (pType == "bool" || pType == "boolean") {
            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            gtk_style_context_add_class(gtk_widget_get_style_context(row), "sersif-3d-switch-row");
            GtkWidget* lbl = gtk_label_new(label.c_str());
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
            GtkWidget* sw = gtk_switch_new();
            gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
            gtk_switch_set_active(GTK_SWITCH(sw), pObj.getBool("value", false) ? TRUE : FALSE);
            using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
            g_signal_connect_data(
                    sw, "notify::active",
                    G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer d) {
                        auto* ctx = static_cast<ParamCtx*>(d);
                        if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                        const bool v = (gtk_switch_get_active(GTK_SWITCH(obj)) != FALSE);
                        ctx->first->sendParamUpdate(ctx->second, srb::json::JsonValue(v));
                    }),
                    new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                    GConnectFlags(0));
            gtk_box_pack_start(GTK_BOX(row), sw, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(dynamicParamsBox), row, FALSE, FALSE, 0);
        } else if (pType == "select" || pType == "enum") {
            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget* lbl = gtk_label_new(label.c_str());
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
            GtkWidget* combo = gtk_combo_box_text_new();
            if (const auto* opts = pObj.find("options"); opts && opts->isArray()) {
                for (const auto& o: opts->asArray()) {
                    if (o.isString()) {
                        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), o.asString().c_str(),
                                                  o.asString().c_str());
                    } else if (o.isObject()) {
                        const std::string ov = o.getString("value");
                        const std::string ol = o.getString("label", ov);
                        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), ov.c_str(), ol.c_str());
                    }
                }
            }
            const std::string curVal = pObj.getString("value");
            if (!curVal.empty()) {
                gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), curVal.c_str());
            }
            using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
            g_signal_connect_data(
                    combo, "changed",
                    G_CALLBACK(+[](GtkComboBox* cb, gpointer d) {
                        auto* ctx = static_cast<ParamCtx*>(d);
                        if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                        if (const char* id = gtk_combo_box_get_active_id(cb)) {
                            ctx->first->sendParamUpdate(ctx->second, srb::json::JsonValue(std::string(id)));
                        }
                    }),
                    new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                    GConnectFlags(0));
            gtk_box_pack_start(GTK_BOX(row), combo, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(dynamicParamsBox), row, FALSE, FALSE, 0);
        } else {
            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget* lbl = gtk_label_new(label.c_str());
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
            gtk_box_pack_start(GTK_BOX(row), lbl, FALSE, FALSE, 0);
            GtkWidget* ent = gtk_entry_new();
            gtk_entry_set_text(GTK_ENTRY(ent), pObj.getString("value").c_str());
            using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
            g_signal_connect_data(
                    ent, "activate",
                    G_CALLBACK(+[](GtkEntry* e, gpointer d) {
                        auto* ctx = static_cast<ParamCtx*>(d);
                        if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                        ctx->first->sendParamUpdate(ctx->second,
                                                    srb::json::JsonValue(std::string(gtk_entry_get_text(e))));
                    }),
                    new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                    GConnectFlags(0));
            gtk_box_pack_start(GTK_BOX(row), ent, TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(dynamicParamsBox), row, FALSE, FALSE, 0);
        }
    }
    syncingFromWeb = false;
    showSectionWithChildren(dynamicParamsFrame);
}

void Floating3DInspectorPanel::rebuildOrUpdateControls(const srb::json::JsonValue& msg) {
    if (!controlsRootBox || !tabsFlowBox || !sectionsBox) {
        return;
    }

    // 1. Segmented Mode Tabs
    const auto* tabsArr = msg.find("tabs");
    const std::string activeTab = msg.getString("activeTab");
    if (tabsArr && tabsArr->isArray() && !tabsArr->asArray().empty()) {
        std::string nextTabsSig;
        for (const auto& t: tabsArr->asArray()) {
            if (!t.isObject()) continue;
            nextTabsSig += t.getString("id") + "=" + t.getString("label") + "|";
        }
        if (nextTabsSig != tabsSignature) {
            syncingFromWeb = true;
            controlTabPills.clear();
            destroyContainerChildren(tabsFlowBox);
            for (const auto& t: tabsArr->asArray()) {
                if (!t.isObject()) continue;
                const std::string tid = t.getString("id");
                if (tid.empty()) continue;
                const std::string tlbl = t.getString("label", tid);
                GtkWidget* pill = gtk_toggle_button_new_with_label(tlbl.c_str());
                gtk_widget_set_can_focus(pill, FALSE);
                gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-3d-pill");
                using TabCtx = std::pair<Floating3DInspectorPanel*, std::string>;
                g_signal_connect_data(
                        pill, "toggled",
                        G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                            auto* ctx = static_cast<TabCtx*>(d);
                            if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                            auto* self = ctx->first;
                            if (gtk_toggle_button_get_active(b)) {
                                self->syncingFromWeb = true;
                                for (const auto& tp: self->controlTabPills) {
                                    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tp.btn),
                                                                 (tp.id == ctx->second) ? TRUE : FALSE);
                                }
                                self->syncingFromWeb = false;
                                self->sendParamUpdate("activeTab", srb::json::JsonValue(ctx->second));
                            } else {
                                bool anyActive = false;
                                for (const auto& tp: self->controlTabPills) {
                                    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tp.btn))) {
                                        anyActive = true;
                                        break;
                                    }
                                }
                                if (!anyActive) {
                                    self->syncingFromWeb = true;
                                    gtk_toggle_button_set_active(b, TRUE);
                                    self->syncingFromWeb = false;
                                }
                            }
                        }),
                        new TabCtx(this, tid), +[](gpointer d, GClosure*) { delete static_cast<TabCtx*>(d); },
                        GConnectFlags(0));
                gtk_flow_box_insert(GTK_FLOW_BOX(tabsFlowBox), pill, -1);
                controlTabPills.push_back({tid, pill});
            }
            tabsSignature = nextTabsSig;
            syncingFromWeb = false;
        }
        syncingFromWeb = true;
        for (const auto& tp: controlTabPills) {
            const gboolean want = (tp.id == activeTab) ? TRUE : FALSE;
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tp.btn)) != want) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tp.btn), want);
            }
        }
        syncingFromWeb = false;
        showSectionWithChildren(tabsFlowBox);
    } else {
        tabsSignature.clear();
        controlTabPills.clear();
        destroyContainerChildren(tabsFlowBox);
        gtk_widget_hide(tabsFlowBox);
    }

    // 2. Dynamic Sections (or wrapped params[] fallback)
    srb::json::JsonValue::Array fallbackSections;
    const srb::json::JsonValue::Array* secsPtr = nullptr;
    if (const auto* sArr = msg.find("sections"); sArr && sArr->isArray()) {
        secsPtr = &sArr->asArray();
    } else if (const auto* pArr = msg.find("params"); pArr && pArr->isArray() && !pArr->asArray().empty()) {
        srb::json::JsonValue sec = srb::json::JsonValue::object();
        sec["id"] = "params";
        sec["title"] = _("PARAMETERS");
        sec["icon"] = "params";
        sec["items"] = *pArr;
        fallbackSections.push_back(std::move(sec));
        secsPtr = &fallbackSections;
    }

    std::string nextSig;
    if (secsPtr) {
        for (const auto& sec: *secsPtr) {
            if (!sec.isObject()) continue;
            nextSig += sec.getString("id") + "|" + sec.getString("title") + "|" + sec.getString("icon") + "{";
            if (const auto* items = sec.find("items"); items && items->isArray()) {
                for (const auto& it: items->asArray()) {
                    if (!it.isObject()) continue;
                    nextSig += it.getString("key") + ":" + it.getString("type") + ":" + it.getString("label") + ":" +
                               it.getString("placeholder") + ":" + it.getString("unit") + ":" +
                               (it.getBool("primary", false) ? "1" : "0") + ":" + it.getString("action") + ":" +
                               it.getString("targetKey") + ":" + (it.getBool("live", true) ? "1" : "0") + ":" +
                               std::to_string(it.getDouble("min", 0.0)) + ":" +
                               std::to_string(it.getDouble("max", 10.0)) + ":" +
                               std::to_string(it.getDouble("step", 0.1)) + ":" +
                               std::to_string(it.getInt("digits", -1)) + "[";
                    if (const auto* opts = it.find("options"); opts && opts->isArray()) {
                        for (const auto& o: opts->asArray()) {
                            if (o.isObject()) {
                                const auto* ov = o.find("value");
                                nextSig += (ov ? jsonScalarToString(*ov) : std::string()) + "=" +
                                           o.getString("label") + "=" + o.getString("action") + ",";
                            } else {
                                nextSig += jsonScalarToString(o) + ",";
                            }
                        }
                    }
                    nextSig += "];";
                }
            }
            nextSig += "}";
        }
    }

    if (nextSig != controlsSignature) {
        syncingFromWeb = true;
        controlItems.clear();
        destroyContainerChildren(sectionsBox);
        if (secsPtr) {
            for (const auto& sec: *secsPtr) {
                if (!sec.isObject()) continue;
                const std::string secId = sec.getString("id");
                const std::string secTitle = sec.getString("title");
                const std::string secIcon = sec.getString("icon");
                const auto* items = sec.find("items");
                if (!items || !items->isArray() || items->asArray().empty()) {
                    continue;
                }

                GtkWidget* card = makeCardBox("sersif-ext-card");
                if (!secTitle.empty()) {
                    gtk_box_pack_start(GTK_BOX(card), makeSectionHeader(secTitle.c_str(), parseSecIcon(secIcon)), FALSE,
                                       FALSE, 0);
                }

                for (const auto& it: items->asArray()) {
                    if (!it.isObject()) continue;
                    const std::string key = it.getString("key");
                    const std::string iType = it.getString("type", "text");
                    const std::string label = it.getString("label", key);
                    if (key.empty() && iType != "infoCard") continue;

                    ControlItemHandle handle;
                    handle.sectionId = secId;
                    handle.key = key;
                    handle.type = iType;

                    if (iType == "button") {
                        GtkWidget* btn = gtk_button_new_with_label(label.c_str());
                        gtk_widget_set_can_focus(btn, FALSE);
                        gtk_style_context_add_class(
                                gtk_widget_get_style_context(btn),
                                it.getBool("primary", false) ? "sersif-3d-primary-btn" : "sersif-3d-btn");
                        const std::string action = it.getString("action", key);
                        handle.actionVal = std::make_shared<srb::json::JsonValue>(
                                it.contains("value") ? *it.find("value") : srb::json::JsonValue());
                        struct BtnCtx {
                            Floating3DInspectorPanel* panel;
                            std::string action;
                            std::shared_ptr<srb::json::JsonValue> val;
                        };
                        g_signal_connect_data(
                                btn, "clicked",
                                G_CALLBACK(+[](GtkButton*, gpointer d) {
                                    auto* ctx = static_cast<BtnCtx*>(d);
                                    if (!ctx || !ctx->panel) return;
                                    ctx->panel->sendInvokeAction(ctx->action,
                                                                 ctx->val ? *ctx->val : srb::json::JsonValue());
                                }),
                                new BtnCtx{this, action, handle.actionVal},
                                +[](gpointer d, GClosure*) { delete static_cast<BtnCtx*>(d); }, GConnectFlags(0));
                        handle.primaryWidget = btn;
                        gtk_box_pack_start(GTK_BOX(card), btn, FALSE, FALSE, 0);
                    } else if (iType == "search") {
                        GtkWidget* ent = gtk_search_entry_new();
                        const std::string ph = it.getString("placeholder", label);
                        if (!ph.empty()) {
                            gtk_entry_set_placeholder_text(GTK_ENTRY(ent), ph.c_str());
                        }
                        handle.syncedText = std::make_shared<std::string>();
                        struct EntryCtx {
                            Floating3DInspectorPanel* panel;
                            std::string key;
                            std::shared_ptr<std::string> synced;
                        };
                        auto* ctxPtr = new EntryCtx{this, key, handle.syncedText};
                        g_signal_connect_data(
                                ent, "search-changed",
                                G_CALLBACK(+[](GtkSearchEntry* e, gpointer d) {
                                    auto* ctx = static_cast<EntryCtx*>(d);
                                    if (!ctx || !ctx->panel || ctx->panel->syncingFromWeb) return;
                                    const std::string cur = gtk_entry_get_text(GTK_ENTRY(e));
                                    if (ctx->synced && cur == *ctx->synced) return;
                                    if (ctx->synced) *ctx->synced = cur;
                                    ctx->panel->sendParamUpdate(ctx->key, srb::json::JsonValue(cur));
                                }),
                                ctxPtr, +[](gpointer d, GClosure*) { delete static_cast<EntryCtx*>(d); },
                                GConnectFlags(0));
                        g_signal_connect_data(
                                ent, "activate",
                                G_CALLBACK(+[](GtkEntry* e, gpointer d) {
                                    auto* ctx = static_cast<EntryCtx*>(d);
                                    if (!ctx || !ctx->panel || ctx->panel->syncingFromWeb) return;
                                    const std::string cur = gtk_entry_get_text(e);
                                    if (ctx->synced) *ctx->synced = cur;
                                    ctx->panel->sendParamUpdate(ctx->key, srb::json::JsonValue(cur));
                                }),
                                new EntryCtx{this, key, handle.syncedText},
                                +[](gpointer d, GClosure*) { delete static_cast<EntryCtx*>(d); }, GConnectFlags(0));
                        handle.primaryWidget = ent;
                        gtk_box_pack_start(GTK_BOX(card), ent, FALSE, FALSE, 0);
                    } else if (iType == "text") {
                        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
                        if (!label.empty()) {
                            GtkWidget* lbl = gtk_label_new(label.c_str());
                            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                            gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
                        }
                        GtkWidget* ent = gtk_entry_new();
                        const std::string ph = it.getString("placeholder");
                        if (!ph.empty()) {
                            gtk_entry_set_placeholder_text(GTK_ENTRY(ent), ph.c_str());
                        }
                        handle.syncedText = std::make_shared<std::string>();
                        struct EntryCtx {
                            Floating3DInspectorPanel* panel;
                            std::string key;
                            std::shared_ptr<std::string> synced;
                        };
                        if (it.getBool("live", true)) {
                            g_signal_connect_data(
                                    ent, "changed",
                                    G_CALLBACK(+[](GtkEditable* ed, gpointer d) {
                                        auto* ctx = static_cast<EntryCtx*>(d);
                                        if (!ctx || !ctx->panel || ctx->panel->syncingFromWeb) return;
                                        const std::string cur = gtk_entry_get_text(GTK_ENTRY(ed));
                                        if (ctx->synced && cur == *ctx->synced) return;
                                        if (ctx->synced) *ctx->synced = cur;
                                        ctx->panel->sendParamUpdate(ctx->key, srb::json::JsonValue(cur));
                                    }),
                                    new EntryCtx{this, key, handle.syncedText},
                                    +[](gpointer d, GClosure*) { delete static_cast<EntryCtx*>(d); }, GConnectFlags(0));
                        }
                        g_signal_connect_data(
                                ent, "activate",
                                G_CALLBACK(+[](GtkEntry* e, gpointer d) {
                                    auto* ctx = static_cast<EntryCtx*>(d);
                                    if (!ctx || !ctx->panel || ctx->panel->syncingFromWeb) return;
                                    const std::string cur = gtk_entry_get_text(e);
                                    if (ctx->synced) *ctx->synced = cur;
                                    ctx->panel->sendParamUpdate(ctx->key, srb::json::JsonValue(cur));
                                }),
                                new EntryCtx{this, key, handle.syncedText},
                                +[](gpointer d, GClosure*) { delete static_cast<EntryCtx*>(d); }, GConnectFlags(0));
                        gtk_box_pack_start(GTK_BOX(box), ent, FALSE, FALSE, 0);
                        handle.primaryWidget = ent;
                        gtk_box_pack_start(GTK_BOX(card), box, FALSE, FALSE, 0);
                    } else if (iType == "select" || iType == "enum") {
                        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
                        GtkWidget* lbl = gtk_label_new(label.c_str());
                        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
                        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
                        GtkWidget* combo = gtk_combo_box_text_new();
                        gtk_widget_set_can_focus(combo, FALSE);
                        gtk_widget_set_size_request(combo, 120, -1);
                        if (GList* cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(combo))) {
                            if (cells->data) {
                                g_object_set(cells->data, "ellipsize", PANGO_ELLIPSIZE_END, nullptr);
                            }
                            g_list_free(cells);
                        }
                        if (const auto* opts = it.find("options"); opts && opts->isArray()) {
                            for (const auto& o: opts->asArray()) {
                                if (o.isObject()) {
                                    const auto* ovPtr = o.find("value");
                                    const std::string ov = ovPtr ? jsonScalarToString(*ovPtr) : std::string();
                                    const std::string ol = o.getString("label", ov);
                                    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), ov.c_str(), ol.c_str());
                                } else {
                                    const std::string ov = jsonScalarToString(o);
                                    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), ov.c_str(), ov.c_str());
                                }
                            }
                        }
                        using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
                        g_signal_connect_data(
                                combo, "changed",
                                G_CALLBACK(+[](GtkComboBox* cb, gpointer d) {
                                    auto* ctx = static_cast<ParamCtx*>(d);
                                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                                    if (const char* id = gtk_combo_box_get_active_id(cb)) {
                                        ctx->first->sendParamUpdate(ctx->second,
                                                                    srb::json::JsonValue(std::string(id)));
                                    }
                                }),
                                new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                                GConnectFlags(0));
                        gtk_box_pack_start(GTK_BOX(row), combo, FALSE, FALSE, 0);
                        handle.primaryWidget = combo;
                        gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
                    } else if (iType == "pills") {
                        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
                        if (!label.empty()) {
                            GtkWidget* lbl = gtk_label_new(label.c_str());
                            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                            gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
                        }
                        GtkWidget* flow = gtk_flow_box_new();
                        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
                        gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 2);
                        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 4);
                        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 4);
                        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 4);
                        const size_t itemIdx = controlItems.size();
                        if (const auto* opts = it.find("options"); opts && opts->isArray()) {
                            for (const auto& o: opts->asArray()) {
                                srb::json::JsonValue ov = o.isObject() && o.contains("value") ? *o.find("value") : o;
                                const std::string ol =
                                        o.isObject() ? o.getString("label", jsonScalarToString(ov))
                                                     : jsonScalarToString(ov);
                                GtkWidget* pill = gtk_toggle_button_new_with_label(ol.c_str());
                                gtk_widget_set_can_focus(pill, FALSE);
                                gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-3d-pill");
                                struct PillGroupCtx {
                                    Floating3DInspectorPanel* panel;
                                    size_t idx;
                                    std::string key;
                                    srb::json::JsonValue val;
                                };
                                g_signal_connect_data(
                                        pill, "toggled",
                                        G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                                            auto* ctx = static_cast<PillGroupCtx*>(d);
                                            if (!ctx || !ctx->panel || ctx->panel->syncingFromWeb) return;
                                            auto* self = ctx->panel;
                                            if (ctx->idx >= self->controlItems.size()) return;
                                            auto& group = self->controlItems[ctx->idx].pills;
                                            if (gtk_toggle_button_get_active(b)) {
                                                self->syncingFromWeb = true;
                                                for (const auto& p: group) {
                                                    if (p.btn != GTK_WIDGET(b)) {
                                                        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn), FALSE);
                                                    }
                                                }
                                                self->syncingFromWeb = false;
                                                self->sendParamUpdate(ctx->key, ctx->val);
                                            } else {
                                                bool anyActive = false;
                                                for (const auto& p: group) {
                                                    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(p.btn))) {
                                                        anyActive = true;
                                                        break;
                                                    }
                                                }
                                                if (!anyActive) {
                                                    self->syncingFromWeb = true;
                                                    gtk_toggle_button_set_active(b, TRUE);
                                                    self->syncingFromWeb = false;
                                                }
                                            }
                                        }),
                                        new PillGroupCtx{this, itemIdx, key, ov},
                                        +[](gpointer d, GClosure*) { delete static_cast<PillGroupCtx*>(d); },
                                        GConnectFlags(0));
                                gtk_flow_box_insert(GTK_FLOW_BOX(flow), pill, -1);
                                handle.pills.push_back({std::move(ov), {}, pill});
                            }
                        }
                        gtk_box_pack_start(GTK_BOX(box), flow, FALSE, FALSE, 0);
                        handle.primaryWidget = flow;
                        gtk_box_pack_start(GTK_BOX(card), box, FALSE, FALSE, 0);
                    } else if (iType == "range" || iType == "number") {
                        const double mn = it.getDouble("min", 0.0);
                        const double mx = it.getDouble("max", 10.0);
                        const double step = std::max(0.001, it.getDouble("step", 0.1));
                        const int digits =
                                it.contains("digits") ? static_cast<int>(it.getInt("digits", 0)) : (step >= 1.0 ? 0 : 2);
                        const std::string unit = it.getString("unit");

                        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
                        GtkWidget* hdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
                        GtkWidget* lbl = gtk_label_new(label.c_str());
                        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
                        gtk_box_pack_start(GTK_BOX(hdrRow), lbl, TRUE, TRUE, 0);
                        if (!unit.empty()) {
                            GtkWidget* unitLbl = gtk_label_new(unit.c_str());
                            gtk_widget_set_halign(unitLbl, GTK_ALIGN_END);
                            gtk_style_context_add_class(gtk_widget_get_style_context(unitLbl), "sersif-3d-sec-lbl");
                            gtk_box_pack_start(GTK_BOX(hdrRow), unitLbl, FALSE, FALSE, 0);
                            handle.extraWidget = unitLbl;
                        }
                        gtk_box_pack_start(GTK_BOX(box), hdrRow, FALSE, FALSE, 0);

                        GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, mn, std::max(mn + step, mx),
                                                                 step);
                        gtk_scale_set_digits(GTK_SCALE(sc), digits);
                        gtk_scale_set_value_pos(GTK_SCALE(sc), GTK_POS_RIGHT);
                        using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
                        g_signal_connect_data(
                                sc, "value-changed",
                                G_CALLBACK(+[](GtkRange* r, gpointer d) {
                                    auto* ctx = static_cast<ParamCtx*>(d);
                                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                                    ctx->first->sendParamUpdate(ctx->second,
                                                                srb::json::JsonValue(gtk_range_get_value(r)));
                                }),
                                new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                                GConnectFlags(0));
                        gtk_box_pack_start(GTK_BOX(box), sc, FALSE, FALSE, 0);
                        handle.primaryWidget = sc;
                        gtk_box_pack_start(GTK_BOX(card), box, FALSE, FALSE, 0);
                    } else if (iType == "bool" || iType == "boolean") {
                        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
                        gtk_style_context_add_class(gtk_widget_get_style_context(row), "sersif-3d-switch-row");
                        GtkWidget* lbl = gtk_label_new(label.c_str());
                        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                        gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
                        gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
                        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
                        GtkWidget* sw = gtk_switch_new();
                        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
                        using ParamCtx = std::pair<Floating3DInspectorPanel*, std::string>;
                        g_signal_connect_data(
                                sw, "notify::active",
                                G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer d) {
                                    auto* ctx = static_cast<ParamCtx*>(d);
                                    if (!ctx || !ctx->first || ctx->first->syncingFromWeb) return;
                                    const bool v = (gtk_switch_get_active(GTK_SWITCH(obj)) != FALSE);
                                    ctx->first->sendParamUpdate(ctx->second, srb::json::JsonValue(v));
                                }),
                                new ParamCtx(this, key), +[](gpointer d, GClosure*) { delete static_cast<ParamCtx*>(d); },
                                GConnectFlags(0));
                        gtk_box_pack_start(GTK_BOX(row), sw, FALSE, FALSE, 0);
                        handle.primaryWidget = sw;
                        gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
                    } else if (iType == "infoCard") {
                        GtkWidget* infoBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
                        gtk_style_context_add_class(gtk_widget_get_style_context(infoBox), "sersif-ext-info-card");
                        GtkWidget* hdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
                        GtkWidget* tLbl = gtk_label_new("");
                        gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
                        gtk_label_set_xalign(GTK_LABEL(tLbl), 0.0f);
                        gtk_label_set_line_wrap(GTK_LABEL(tLbl), TRUE);
                        gtk_style_context_add_class(gtk_widget_get_style_context(tLbl), "sersif-ext-info-title");
                        gtk_box_pack_start(GTK_BOX(hdrRow), tLbl, TRUE, TRUE, 0);

                        GtkWidget* bLbl = gtk_label_new("");
                        gtk_widget_set_halign(bLbl, GTK_ALIGN_END);
                        gtk_widget_set_valign(bLbl, GTK_ALIGN_CENTER);
                        gtk_widget_set_no_show_all(bLbl, TRUE);
                        gtk_style_context_add_class(gtk_widget_get_style_context(bLbl), "sersif-ext-badge");
                        gtk_box_pack_start(GTK_BOX(hdrRow), bLbl, FALSE, FALSE, 0);
                        gtk_box_pack_start(GTK_BOX(infoBox), hdrRow, FALSE, FALSE, 0);

                        GtkWidget* rowsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
                        gtk_box_pack_start(GTK_BOX(infoBox), rowsBox, FALSE, FALSE, 0);
                        handle.primaryWidget = infoBox;
                        handle.secondaryWidget = tLbl;
                        handle.extraWidget = bLbl;
                        handle.containerWidget = rowsBox;
                        gtk_box_pack_start(GTK_BOX(card), infoBox, FALSE, FALSE, 0);
                    } else if (iType == "presets") {
                        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
                        if (!label.empty()) {
                            GtkWidget* lbl = gtk_label_new(label.c_str());
                            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                            gtk_label_set_yalign(GTK_LABEL(lbl), 0.5f);
                            gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
                        }
                        GtkWidget* flow = gtk_flow_box_new();
                        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
                        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 4);
                        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 4);
                        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 4);
                        const std::string targetKey = it.getString("targetKey", key);
                        if (const auto* opts = it.find("options"); opts && opts->isArray()) {
                            for (const auto& o: opts->asArray()) {
                                srb::json::JsonValue ov = o.isObject() && o.contains("value") ? *o.find("value") : o;
                                const std::string ol =
                                        o.isObject() ? o.getString("label", jsonScalarToString(ov))
                                                     : jsonScalarToString(ov);
                                const std::string oAction = o.isObject() ? o.getString("action") : std::string();
                                GtkWidget* pb = gtk_button_new_with_label(ol.c_str());
                                gtk_widget_set_can_focus(pb, FALSE);
                                gtk_style_context_add_class(gtk_widget_get_style_context(pb), "sersif-3d-preset");
                                struct PresetCtx {
                                    Floating3DInspectorPanel* panel;
                                    std::string targetKey;
                                    std::string action;
                                    srb::json::JsonValue val;
                                };
                                g_signal_connect_data(
                                        pb, "clicked",
                                        G_CALLBACK(+[](GtkButton*, gpointer d) {
                                            auto* ctx = static_cast<PresetCtx*>(d);
                                            if (!ctx || !ctx->panel) return;
                                            if (!ctx->action.empty()) {
                                                ctx->panel->sendInvokeAction(ctx->action, ctx->val);
                                            } else {
                                                ctx->panel->sendParamUpdate(ctx->targetKey, ctx->val);
                                            }
                                        }),
                                        new PresetCtx{this, targetKey, oAction, ov},
                                        +[](gpointer d, GClosure*) { delete static_cast<PresetCtx*>(d); },
                                        GConnectFlags(0));
                                gtk_flow_box_insert(GTK_FLOW_BOX(flow), pb, -1);
                                handle.pills.push_back({std::move(ov), oAction, pb});
                            }
                        }
                        gtk_box_pack_start(GTK_BOX(box), flow, FALSE, FALSE, 0);
                        handle.primaryWidget = flow;
                        gtk_box_pack_start(GTK_BOX(card), box, FALSE, FALSE, 0);
                    }

                    controlItems.push_back(std::move(handle));
                }

                gtk_box_pack_start(GTK_BOX(sectionsBox), card, FALSE, FALSE, 0);
            }
        }
        controlsSignature = nextSig;
        showSectionWithChildren(sectionsBox);
        syncingFromWeb = false;
    }

    // 3. Keyed In-Place Values & InfoCard Update (preserves focus & scroll!)
    if (secsPtr) {
        syncingFromWeb = true;
        size_t idx = 0;
        for (const auto& sec: *secsPtr) {
            if (!sec.isObject()) continue;
            const std::string secId = sec.getString("id");
            const auto* items = sec.find("items");
            if (!items || !items->isArray()) continue;
            for (const auto& it: items->asArray()) {
                if (!it.isObject()) continue;
                const std::string key = it.getString("key");
                const std::string iType = it.getString("type", "text");
                if (key.empty() && iType != "infoCard") continue;
                if (idx >= controlItems.size()) break;
                auto& h = controlItems[idx++];
                if (h.sectionId != secId || h.key != key || h.type != iType) continue;

                if (iType == "button") {
                    if (h.actionVal) {
                        *h.actionVal = it.contains("value") ? *it.find("value") : srb::json::JsonValue();
                    }
                } else if (iType == "search" || iType == "text") {
                    const std::string nextVal = it.getString("value");
                    if (h.primaryWidget && !gtk_widget_has_focus(h.primaryWidget)) {
                        const char* cur = gtk_entry_get_text(GTK_ENTRY(h.primaryWidget));
                        if (!cur || nextVal != cur) {
                            if (h.syncedText) *h.syncedText = nextVal;
                            gtk_entry_set_text(GTK_ENTRY(h.primaryWidget), nextVal.c_str());
                        }
                    }
                } else if (iType == "select" || iType == "enum") {
                    const auto* vPtr = it.find("value");
                    const std::string nextVal = vPtr ? jsonScalarToString(*vPtr) : std::string();
                    const char* curId =
                            h.primaryWidget ? gtk_combo_box_get_active_id(GTK_COMBO_BOX(h.primaryWidget)) : nullptr;
                    if (h.primaryWidget && !nextVal.empty() && (!curId || nextVal != curId)) {
                        gtk_combo_box_set_active_id(GTK_COMBO_BOX(h.primaryWidget), nextVal.c_str());
                    }
                } else if (iType == "pills") {
                    const auto* vPtr = it.find("value");
                    for (const auto& p: h.pills) {
                        const gboolean want = (vPtr && jsonValuesEqual(p.value, *vPtr)) ? TRUE : FALSE;
                        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(p.btn)) != want) {
                            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn), want);
                        }
                    }
                } else if (iType == "range" || iType == "number") {
                    const double val = it.getDouble("value", it.getDouble("min", 0.0));
                    if (h.primaryWidget && std::abs(gtk_range_get_value(GTK_RANGE(h.primaryWidget)) - val) > 1e-6) {
                        gtk_range_set_value(GTK_RANGE(h.primaryWidget), val);
                    }
                } else if (iType == "bool" || iType == "boolean") {
                    const gboolean want = it.getBool("value", false) ? TRUE : FALSE;
                    if (h.primaryWidget && gtk_switch_get_active(GTK_SWITCH(h.primaryWidget)) != want) {
                        gtk_switch_set_active(GTK_SWITCH(h.primaryWidget), want);
                    }
                } else if (iType == "infoCard") {
                    if (h.secondaryWidget) {
                        const std::string t = it.getString("title");
                        gtk_label_set_text(GTK_LABEL(h.secondaryWidget), t.c_str());
                        gtk_widget_set_visible(h.secondaryWidget, t.empty() ? FALSE : TRUE);
                    }
                    if (h.extraWidget) {
                        const std::string b = it.getString("badge");
                        gtk_label_set_text(GTK_LABEL(h.extraWidget), b.c_str());
                        gtk_widget_set_visible(h.extraWidget, b.empty() ? FALSE : TRUE);
                    }
                    if (h.containerWidget) {
                        const auto* rowsArr = it.find("rows");
                        const size_t n = (rowsArr && rowsArr->isArray()) ? rowsArr->asArray().size() : 0;
                        while (h.infoRows.size() > n) {
                            GtkWidget* rowBox = gtk_widget_get_parent(h.infoRows.back().first);
                            h.infoRows.pop_back();
                            if (rowBox) gtk_widget_destroy(rowBox);
                        }
                        for (size_t ri = 0; ri < n; ++ri) {
                            const auto& rObj = rowsArr->asArray()[ri];
                            const std::string rk = rObj.isObject() ? rObj.getString("label") : std::string();
                            const auto* rvPtr = rObj.isObject() ? rObj.find("value") : nullptr;
                            const std::string rv = rvPtr ? jsonScalarToString(*rvPtr) : std::string();
                            if (ri < h.infoRows.size()) {
                                gtk_label_set_text(GTK_LABEL(h.infoRows[ri].first), rk.c_str());
                                gtk_label_set_text(GTK_LABEL(h.infoRows[ri].second), rv.c_str());
                            } else {
                                GtkWidget* rBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
                                GtkWidget* kLbl = gtk_label_new(rk.c_str());
                                gtk_widget_set_halign(kLbl, GTK_ALIGN_START);
                                gtk_label_set_xalign(GTK_LABEL(kLbl), 0.0f);
                                gtk_style_context_add_class(gtk_widget_get_style_context(kLbl), "sersif-ext-info-k");
                                gtk_box_pack_start(GTK_BOX(rBox), kLbl, TRUE, TRUE, 0);

                                GtkWidget* vLbl = gtk_label_new(rv.c_str());
                                gtk_widget_set_halign(vLbl, GTK_ALIGN_END);
                                gtk_label_set_xalign(GTK_LABEL(vLbl), 1.0f);
                                gtk_label_set_line_wrap(GTK_LABEL(vLbl), TRUE);
                                gtk_style_context_add_class(gtk_widget_get_style_context(vLbl), "sersif-ext-info-v");
                                gtk_box_pack_start(GTK_BOX(rBox), vLbl, FALSE, FALSE, 0);
                                gtk_widget_show_all(rBox);
                                gtk_box_pack_start(GTK_BOX(h.containerWidget), rBox, FALSE, FALSE, 0);
                                h.infoRows.emplace_back(kLbl, vLbl);
                            }
                        }
                    }
                }
            }
        }
        syncingFromWeb = false;
    }

    // 4. Footer Stamp Targets & CTA Labels
    stampTargetKey = msg.getString("stampTargetKey", "stampTarget");
    if (stampTargetRow && stampTargetCombo) {
        const auto* targets = msg.find("stampTargets");
        if (targets && targets->isArray() && !targets->asArray().empty()) {
            std::string nextTargetSig = stampTargetKey + "|";
            for (const auto& t: targets->asArray()) {
                if (t.isObject()) {
                    const auto* v = t.find("value");
                    nextTargetSig += (v ? jsonScalarToString(*v) : std::string()) + "=" + t.getString("label") + "|";
                } else {
                    nextTargetSig += jsonScalarToString(t) + "|";
                }
            }
            if (nextTargetSig != stampTargetsSignature) {
                syncingFromWeb = true;
                gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(stampTargetCombo));
                for (const auto& t: targets->asArray()) {
                    if (t.isObject()) {
                        const auto* v = t.find("value");
                        const std::string tv = v ? jsonScalarToString(*v) : std::string();
                        const std::string tl = t.getString("label", tv);
                        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(stampTargetCombo), tv.c_str(), tl.c_str());
                    } else {
                        const std::string tv = jsonScalarToString(t);
                        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(stampTargetCombo), tv.c_str(), tv.c_str());
                    }
                }
                stampTargetsSignature = nextTargetSig;
                syncingFromWeb = false;
            }
            const std::string curTarget = msg.getString("stampTarget");
            const char* activeId = gtk_combo_box_get_active_id(GTK_COMBO_BOX(stampTargetCombo));
            if (!curTarget.empty() && (!activeId || curTarget != activeId)) {
                syncingFromWeb = true;
                gtk_combo_box_set_active_id(GTK_COMBO_BOX(stampTargetCombo), curTarget.c_str());
                syncingFromWeb = false;
            }
            showSectionWithChildren(stampTargetRow);
        } else {
            gtk_widget_hide(stampTargetRow);
        }
    }

    if (stampBtn) {
        const std::string sl = msg.getString("stampLabel", _("Stamp to Board"));
        gtk_button_set_label(GTK_BUTTON(stampBtn), sl.c_str());
    }
    resetActionName = msg.getString("resetAction");
    if (resetBtn) {
        const std::string rl = msg.getString("resetLabel", _("Reset"));
        gtk_button_set_label(GTK_BUTTON(resetBtn), rl.c_str());
    }
}

void Floating3DInspectorPanel::onWebMessage(const srb::json::JsonValue& msg) {
    if (!msg.isObject()) {
        return;
    }
    const std::string type = msg.getString("type");
    if (type == "telemetry") {
        if (telemetryLabel) {
            gtk_label_set_text(GTK_LABEL(telemetryLabel), msg.getString("text").c_str());
        }
        return;
    }
    if (type == "selectionState") {
        setSelected(msg.getBool("selected", false));
        return;
    }
    if (type != "modelMetadata") {
        return;
    }

    const std::string mid = msg.getString("modelId");
    if (!mid.empty()) {
        activeModelId = mid;
    }
    const std::string title = msg.getString("title");
    if (titleLabel && !title.empty()) {
        gtk_label_set_text(GTK_LABEL(titleLabel), title.c_str());
    }
    if (const auto* sbb = msg.find("showBackButton"); sbb && sbb->isBool()) {
        setShowBackButton(sbb->asBool());
    }

    const std::string mode = msg.getString("inspectorMode", "3d");
    if (mode == "none") {
        controlsMode = false;
        hidePanel();
        return;
    }
    controlsMode = (mode == "controls" || mode == "studio");

    if (hintLbl) {
        if (controlsMode) {
            const std::string hint = msg.getString("hint");
            if (hint.empty()) {
                gtk_widget_hide(hintLbl);
            } else {
                gtk_label_set_text(GTK_LABEL(hintLbl), hint.c_str());
                gtk_widget_show(hintLbl);
            }
        } else {
            gtk_label_set_text(GTK_LABEL(hintLbl), _("Drag 3D shape on board to rotate 360° • Scroll to zoom"));
            gtk_widget_show(hintLbl);
        }
    }

    if (controlsMode) {
        rebuildOrUpdateControls(msg);
        updateSectionVisibility();
        return;
    }

    resetActionName.clear();
    if (resetBtn) {
        gtk_button_set_label(GTK_BUTTON(resetBtn), _("Reset View"));
    }
    if (stampBtn) {
        gtk_button_set_label(GTK_BUTTON(stampBtn), _("Stamp 2D Image"));
    }

    if (const auto* st = msg.find("style"); st && st->isObject()) {
        style.renderMode = st->getString("renderMode", style.renderMode);
        style.primaryColor = st->getString("primaryColor", style.primaryColor);
        style.edgeColor = st->getString("edgeColor", style.edgeColor);
        style.accentColor = st->getString("accentColor", style.accentColor);
        style.opacity = st->getDouble("opacity", style.opacity);
        style.scale = st->getDouble("scale", style.scale);
        style.showFrame = st->getBool("showFrame", style.showFrame);
        style.showAxes = st->getBool("showAxes", style.showAxes);
        style.showLabels = st->getBool("showLabels", style.showLabels);
        style.autoRotate = st->getBool("autoRotate", style.autoRotate);
        style.clipEnabled = st->getBool("clipEnabled", style.clipEnabled);
        style.clipAxis = st->getString("clipAxis", style.clipAxis);
        style.clipOffset = st->getDouble("clipOffset", style.clipOffset);
        style.gizmoMode = st->getString("gizmoMode", style.gizmoMode);
        syncStyleWidgetsFromState();
    }

    if (formulaEntry && msg.contains("formula")) {
        gtk_entry_set_text(GTK_ENTRY(formulaEntry), msg.getString("formula").c_str());
    }
    if (const auto* pr = msg.find("parametric"); pr && pr->isObject()) {
        if (paramFxEntry) gtk_entry_set_text(GTK_ENTRY(paramFxEntry), pr->getString("fx").c_str());
        if (paramFyEntry) gtk_entry_set_text(GTK_ENTRY(paramFyEntry), pr->getString("fy").c_str());
        if (paramFzEntry) gtk_entry_set_text(GTK_ENTRY(paramFzEntry), pr->getString("fz").c_str());
        auto syncBound = [&](GtkWidget* entry, const char* key) {
            if (!entry) return;
            if (const auto* val = pr->find(key); val && val->isNumber()) {
                char buf[G_ASCII_DTOSTR_BUF_SIZE]{};
                g_ascii_formatd(buf, sizeof(buf), "%.6g", val->asDouble());
                gtk_entry_set_text(GTK_ENTRY(entry), buf);
            }
        };
        syncBound(paramUMinEntry, "uMin");
        syncBound(paramUMaxEntry, "uMax");
        syncBound(paramVMinEntry, "vMin");
        syncBound(paramVMaxEntry, "vMax");
    }

    rebuildDynamicParams(msg.find("params"));
    updateSectionVisibility();
}

void Floating3DInspectorPanel::updateTheme(bool isLight) {
    isLightTheme = isLight;
    if (!cssProvider) {
        cssProvider = gtk_css_provider_new();
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(cssProvider),
                                                      GTK_STYLE_PROVIDER_PRIORITY_USER);
        }
    }

    const std::string bg = isLight ? "#f8fafc" : "#151e2c";
    const std::string surface = isLight ? "#ffffff" : "#1b2638";
    const std::string surfaceAlt = isLight ? "#f1f5f9" : "#162030";
    const std::string border = isLight ? "#cbd5e1" : "#2b3b52";
    const std::string text = isLight ? "#0f172a" : "#f1f5f9";
    const std::string muted = isLight ? "#64748b" : "#94a3b8";
    const std::string accent = isLight ? "#0284c7" : "#0ea5e9";
    const std::string hover = isLight ? "#e2e8f0" : "#26354d";
    const std::string switchOff = isLight ? "#cbd5e1" : "#334155";
    const std::string activeBg = isLight ? "#e0f2fe" : "rgba(14, 165, 233, 0.22)";

    const std::string css =
            "#sersif3DInspectorPanel, window#sersif3DInspectorWindow { background-color: " + bg +
            "; border-left: 1px solid " + border + "; color: " + text + "; }\n"
            "#sersifExtensionShapesDrawer #sersif3DInspectorPanel, "
            "window#sersifExtensionDrawerWindow #sersif3DInspectorPanel { border-left: none; }\n"
            "#sersif3DInspectorPanel label, window#sersif3DInspectorWindow label { color: " + text + "; }\n"
            "#sersif3DInspectorPanel .sersif-3d-hdr, window#sersif3DInspectorWindow .sersif-3d-hdr { "
            "background-color: " + surface + "; border-bottom: 1px solid " + border + "; padding: 8px 10px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-back-btn, window#sersif3DInspectorWindow .sersif-3d-back-btn { "
            "background-color: " + activeBg + "; background-image: none; border: 1px solid " + accent +
            "; border-radius: 7px; color: " + accent + "; font-weight: 700; font-size: 11.5px; padding: 3px 8px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-back-btn label, window#sersif3DInspectorWindow .sersif-3d-back-btn label { "
            "color: " + accent + "; }\n"
            "#sersif3DInspectorPanel .sersif-3d-back-btn:hover, window#sersif3DInspectorWindow .sersif-3d-back-btn:hover { "
            "background-color: " + accent + "; color: #ffffff; }\n"
            "#sersif3DInspectorPanel .sersif-3d-back-btn:hover label, "
            "window#sersif3DInspectorWindow .sersif-3d-back-btn:hover label { color: #ffffff; }\n"
            "#sersif3DInspectorPanel .sersif-3d-hint, window#sersif3DInspectorWindow .sersif-3d-hint { color: " + muted +
            "; font-size: 10.5px; padding: 2px 0; }\n"
            "#sersif3DInspectorPanel .sersif-3d-title, window#sersif3DInspectorWindow .sersif-3d-title { "
            "font-weight: 700; font-size: 13px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-card, #sersif3DInspectorPanel .sersif-ext-card, "
            "window#sersif3DInspectorWindow .sersif-3d-card, window#sersif3DInspectorWindow .sersif-ext-card { "
            "background-color: " + surface + "; border: 1px solid " + border +
            "; border-radius: 10px; padding: 9px 10px; }\n"
            "#sersif3DInspectorPanel .sersif-ext-info-card, window#sersif3DInspectorWindow .sersif-ext-info-card { "
            "background-color: " + surfaceAlt + "; border: 1px solid " + border +
            "; border-radius: 8px; padding: 8px; }\n"
            "#sersif3DInspectorPanel .sersif-ext-info-title, window#sersif3DInspectorWindow .sersif-ext-info-title { "
            "font-weight: 700; font-size: 12px; color: " + text + "; }\n"
            "#sersif3DInspectorPanel .sersif-ext-badge, window#sersif3DInspectorWindow .sersif-ext-badge { "
            "background-color: " + activeBg + "; border: 1px solid " + accent + "; color: " + accent +
            "; border-radius: 999px; padding: 2px 7px; font-size: 10px; font-weight: 700; }\n"
            "#sersif3DInspectorPanel .sersif-ext-info-k, window#sersif3DInspectorWindow .sersif-ext-info-k { "
            "color: " + muted + "; font-size: 11px; }\n"
            "#sersif3DInspectorPanel .sersif-ext-info-v, window#sersif3DInspectorWindow .sersif-ext-info-v { "
            "color: " + text + "; font-size: 11px; font-weight: 600; }\n"
            "#sersif3DInspectorPanel .sersif-3d-sec-lbl, window#sersif3DInspectorWindow .sersif-3d-sec-lbl { "
            "color: " + muted + "; font-size: 10.5px; font-weight: 700; letter-spacing: 0.04em; }\n"
            "#sersif3DInspectorPanel .sersif-3d-switch-row, window#sersif3DInspectorWindow .sersif-3d-switch-row { "
            "min-height: 30px; padding: 3px 4px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-switch-row label, "
            "window#sersif3DInspectorWindow .sersif-3d-switch-row label { padding-top: 2px; padding-bottom: 2px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-telemetry, window#sersif3DInspectorWindow .sersif-3d-telemetry { "
            "color: " + muted + "; font-size: 11px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-hdr-btn, window#sersif3DInspectorWindow .sersif-3d-hdr-btn { "
            "background-color: transparent; background-image: none; border: 1px solid transparent; "
            "border-radius: 6px; color: " + muted + "; padding: 4px 5px; min-width: 24px; min-height: 24px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-hdr-btn:hover, window#sersif3DInspectorWindow .sersif-3d-hdr-btn:hover { "
            "background-color: " + hover + "; border-color: " + border + "; color: " + text + "; }\n"
            "#sersif3DInspectorPanel .sersif-3d-pill, #sersif3DInspectorPanel .sersif-3d-btn, "
            "#sersif3DInspectorPanel .sersif-3d-preset, window#sersif3DInspectorWindow .sersif-3d-pill, "
            "window#sersif3DInspectorWindow .sersif-3d-btn, window#sersif3DInspectorWindow .sersif-3d-preset { "
            "background-color: " + surfaceAlt + "; background-image: none; border: 1px solid " + border +
            "; border-radius: 7px; color: " + text + "; padding: 4px 8px; font-size: 11.5px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-pill:checked, window#sersif3DInspectorWindow .sersif-3d-pill:checked { "
            "background-color: " + activeBg + "; border-color: " + accent + "; color: " + accent +
            "; font-weight: 700; }\n"
            "#sersif3DInspectorPanel .sersif-3d-btn:hover, #sersif3DInspectorPanel .sersif-3d-pill:hover, "
            "#sersif3DInspectorPanel .sersif-3d-preset:hover, window#sersif3DInspectorWindow .sersif-3d-btn:hover, "
            "window#sersif3DInspectorWindow .sersif-3d-pill:hover, "
            "window#sersif3DInspectorWindow .sersif-3d-preset:hover { background-color: " + hover +
            "; border-color: " + accent + "; }\n"
            "#sersif3DInspectorPanel .sersif-3d-swatch, window#sersif3DInspectorWindow .sersif-3d-swatch { "
            "background: transparent; background-image: none; border: 1px solid " + border +
            "; border-radius: 999px; padding: 2px; min-width: 20px; min-height: 20px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-swatch:hover, window#sersif3DInspectorWindow .sersif-3d-swatch:hover { "
            "border-color: " + accent + "; }\n"
            "#sersif3DInspectorPanel scale trough, window#sersif3DInspectorWindow scale trough { "
            "background-color: " + switchOff + "; border-radius: 999px; min-height: 5px; }\n"
            "#sersif3DInspectorPanel scale highlight, window#sersif3DInspectorWindow scale highlight { "
            "background-color: " + accent + "; border-radius: 999px; }\n"
            "#sersif3DInspectorPanel scale slider, window#sersif3DInspectorWindow scale slider { "
            "background-color: #ffffff; border: 2px solid " + accent +
            "; border-radius: 999px; min-width: 14px; min-height: 14px; }\n"
            "#sersif3DInspectorPanel switch, window#sersif3DInspectorWindow switch { "
            "background-color: " + switchOff + "; background-image: none; border-radius: 999px; }\n"
            "#sersif3DInspectorPanel switch:checked, window#sersif3DInspectorWindow switch:checked { "
            "background-color: " + accent + "; background-image: none; }\n"
            "#sersif3DInspectorPanel switch slider, window#sersif3DInspectorWindow switch slider { "
            "background-color: #ffffff; background-image: none; border-radius: 999px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-footer, window#sersif3DInspectorWindow .sersif-3d-footer { "
            "background-color: " + surface + "; border-top: 1px solid " + border + "; padding: 8px 10px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-primary-btn, window#sersif3DInspectorWindow .sersif-3d-primary-btn { "
            "background-color: " + accent + "; background-image: none; border: 1px solid " + accent +
            "; border-radius: 7px; color: #ffffff; font-weight: 700; padding: 6px 10px; }\n"
            "#sersif3DInspectorPanel .sersif-3d-primary-btn label, "
            "window#sersif3DInspectorWindow .sersif-3d-primary-btn label { color: #ffffff; }\n"
            "#sersif3DInspectorPanel entry, window#sersif3DInspectorWindow entry { background-color: " + surfaceAlt +
            "; color: " + text + "; border: 1px solid " + border + "; border-radius: 6px; padding: 3px 6px; }\n"
            "#sersif3DInspectorPanel entry:focus, window#sersif3DInspectorWindow entry:focus { border-color: " + accent +
            "; }\n"
            "#sersif3DInspectorPanel combobox button, window#sersif3DInspectorWindow combobox button { "
            "background-color: " + surfaceAlt + "; background-image: none; border: 1px solid " + border +
            "; border-radius: 7px; color: " + text + "; padding: 4px 8px; font-size: 11.5px; }\n"
            "#sersif3DInspectorPanel combobox button:hover, window#sersif3DInspectorWindow combobox button:hover { "
            "background-color: " + hover + "; border-color: " + accent + "; }\n"
            "#sersif3DInspectorPanel combobox cellview, window#sersif3DInspectorWindow combobox cellview { "
            "color: " + text + "; }\n"
            "#sersif3DInspectorPanel combobox arrow, window#sersif3DInspectorWindow combobox arrow { "
            "color: " + muted + "; }\n"
            "#sersif3DInspectorPanel scrollbar slider, window#sersif3DInspectorWindow scrollbar slider { "
            "background-color: " + border + "; border-radius: 999px; min-width: 6px; }\n"
            "#sersif3DInspectorHost .sersif-3d-collapse-tab { background-color: " + surface + "; border: 1px solid " +
            border + "; color: " + text + "; border-radius: 6px 0 0 6px; padding: 10px 4px; }\n";

    gtk_css_provider_load_from_data(cssProvider, css.c_str(), static_cast<gssize>(css.size()), nullptr);
}

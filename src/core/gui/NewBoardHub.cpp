#include "NewBoardHub.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdkkeysyms.h>

#include "control/BoardTemplateCatalog.h"
#include "control/Control.h"
#include "control/RecentManager.h"
#include "control/settings/Settings.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"

#include "filesystem.h"

namespace {
constexpr double HUB_DEG = 0.017453292519943295;

void appendRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r) {
    const double rad = std::min(r, std::min(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -90.0 * HUB_DEG, 0.0 * HUB_DEG);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0 * HUB_DEG, 90.0 * HUB_DEG);
    cairo_arc(cr, x + rad, y + h - rad, rad, 90.0 * HUB_DEG, 180.0 * HUB_DEG);
    cairo_arc(cr, x + rad, y + rad, rad, 180.0 * HUB_DEG, 270.0 * HUB_DEG);
    cairo_close_path(cr);
}

const char* textureFilenameForTemplate(std::string_view id) {
    if (id == "greenboard") {
        return "board-vert-craie.jpg";
    }
    if (id == "blackboard") {
        return "board-ardoise-craie.jpg";
    }
    if (id == "whiteboard") {
        return "board-papier-froisse.jpg";
    }
    return nullptr;
}

fs::path resolveBrandingTexture(const GladeSearchpath* sp, const char* filename) {
    if (!filename) {
        return {};
    }
    std::error_code ec;
    if (sp) {
        fs::path p = sp->findFile("branding", filename);
        if (!p.empty() && fs::exists(p, ec)) {
            return p;
        }
    }
    fs::path dataCandidate = Util::getDataSubfolder("ui/branding") / filename;
    if (fs::exists(dataCandidate, ec)) {
        return dataCandidate;
    }
    return {};
}

GtkWidget* createTemplatePreviewImage(const BoardTemplateSpec& spec, const GladeSearchpath* sp, int w = 152,
                                      int h = 84) {
    constexpr int SCALE = 2;
    srb::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     srb::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);

    const double px = 1.0;
    const double py = 1.0;
    const double pw = static_cast<double>(w) - 2.0;
    const double ph = static_cast<double>(h) - 2.0;

    cairo_save(cr.get());
    appendRoundedRect(cr.get(), px, py, pw, ph, 6.0);
    cairo_clip(cr.get());

    // Base fill
    Util::cairo_set_source_rgbi(cr.get(), spec.backgroundColor);
    cairo_rectangle(cr.get(), px, py, pw, ph);
    cairo_fill(cr.get());

    // Optional chalkboard / textured paper photo
    if (const char* texName = textureFilenameForTemplate(spec.id)) {
        fs::path texPath = resolveBrandingTexture(sp, texName);
        if (!texPath.empty()) {
            GError* err = nullptr;
            const auto texU8 = texPath.u8string();
            srb::util::GObjectSPtr<GdkPixbuf> pb(
                    gdk_pixbuf_new_from_file_at_scale(char_cast(texU8.c_str()),
                                                      static_cast<int>(pw * SCALE), static_cast<int>(ph * SCALE),
                                                      FALSE, &err),
                    srb::util::adopt);
            if (err) {
                g_error_free(err);
            }
            if (pb) {
                cairo_save(cr.get());
                cairo_translate(cr.get(), px, py);
                cairo_scale(cr.get(), 1.0 / SCALE, 1.0 / SCALE);
                gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), 0.0, 0.0);
                cairo_paint(cr.get());
                cairo_restore(cr.get());
            }
        }
    }

    const bool isDark = (0.299 * spec.backgroundColor.red + 0.587 * spec.backgroundColor.green +
                         0.114 * spec.backgroundColor.blue) /
                                255.0 <
                        0.52;

    if (spec.id == "greenboard" || spec.id == "blackboard") {
        // Subtle chalk-dust smudge + sample equation/curve
        cairo_pattern_t* bloom =
                cairo_pattern_create_radial(px + pw * 0.48, py + ph * 0.50, 2.0, px + pw * 0.48, py + ph * 0.50, pw * 0.42);
        cairo_pattern_add_color_stop_rgba(bloom, 0.0, 0.92, 0.97, 0.95, 0.14);
        cairo_pattern_add_color_stop_rgba(bloom, 1.0, 0.92, 0.97, 0.95, 0.0);
        cairo_set_source(cr.get(), bloom);
        cairo_rectangle(cr.get(), px, py, pw, ph);
        cairo_fill(cr.get());
        cairo_pattern_destroy(bloom);

        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        Util::cairo_set_source_rgbi(cr.get(), spec.defaultPenColor, 0.88);
        cairo_set_line_width(cr.get(), 1.6);
        cairo_move_to(cr.get(), px + 14.0, py + ph * 0.36);
        cairo_curve_to(cr.get(), px + 36.0, py + ph * 0.22, px + 58.0, py + ph * 0.48, px + 88.0, py + ph * 0.32);
        cairo_stroke(cr.get());

        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.85);
        cairo_set_line_width(cr.get(), 1.3);
        cairo_move_to(cr.get(), px + 14.0, py + ph * 0.62);
        cairo_line_to(cr.get(), px + 68.0, py + ph * 0.62);
        cairo_stroke(cr.get());
    } else if (spec.format == PageTypeFormat::Graph) {
        // Scientific 5mm grid with every 5th line bold
        const double step = 7.0;
        for (int gx = 0; gx * step < pw; ++gx) {
            const double x = px + gx * step;
            const bool major = (gx % 5 == 0);
            cairo_set_source_rgba(cr.get(), 0.22, 0.52, 0.82, major ? 0.36 : 0.16);
            cairo_set_line_width(cr.get(), major ? 0.9 : 0.55);
            cairo_move_to(cr.get(), x, py);
            cairo_line_to(cr.get(), x, py + ph);
            cairo_stroke(cr.get());
        }
        for (int gy = 0; gy * step < ph; ++gy) {
            const double y = py + gy * step;
            const bool major = (gy % 5 == 0);
            cairo_set_source_rgba(cr.get(), 0.22, 0.52, 0.82, major ? 0.36 : 0.16);
            cairo_set_line_width(cr.get(), major ? 0.9 : 0.55);
            cairo_move_to(cr.get(), px, y);
            cairo_line_to(cr.get(), px + pw, y);
            cairo_stroke(cr.get());
        }
        // Mini plot curve
        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.88);
        cairo_set_line_width(cr.get(), 1.6);
        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr.get(), px + 14.0, py + ph * 0.72);
        cairo_curve_to(cr.get(), px + 46.0, py + ph * 0.18, px + 88.0, py + ph * 0.80, px + pw - 16.0, py + ph * 0.24);
        cairo_stroke(cr.get());
    } else if (spec.format == PageTypeFormat::IsoGraph) {
        // 3D Isometric triangular grid
        const double step = 12.0;
        const double dx = step * 0.8660254;
        const double dy = step * 0.5;
        cairo_set_source_rgba(cr.get(), 0.45, 0.35, 0.80, 0.22);
        cairo_set_line_width(cr.get(), 0.6);
        for (double x = px; x <= px + pw; x += dx) {
            cairo_move_to(cr.get(), x, py);
            cairo_line_to(cr.get(), x, py + ph);
        }
        for (double k = -ph; k <= pw + ph; k += step) {
            cairo_move_to(cr.get(), px, py + k);
            cairo_line_to(cr.get(), px + pw, py + k + pw * (dy / dx));
            cairo_move_to(cr.get(), px, py + k);
            cairo_line_to(cr.get(), px + pw, py + k - pw * (dy / dx));
        }
        cairo_stroke(cr.get());

        // Mini isometric cube accent
        const double cx = px + pw * 0.50;
        const double cy = py + ph * 0.52;
        const double r = 18.0;
        const double ux = r * 0.8660254;
        const double uy = r * 0.5;
        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.88);
        cairo_set_line_width(cr.get(), 1.45);
        cairo_set_line_join(cr.get(), CAIRO_LINE_JOIN_ROUND);
        cairo_move_to(cr.get(), cx, cy - r);
        cairo_line_to(cr.get(), cx + ux, cy - uy);
        cairo_line_to(cr.get(), cx + ux, cy + uy);
        cairo_line_to(cr.get(), cx, cy + r);
        cairo_line_to(cr.get(), cx - ux, cy + uy);
        cairo_line_to(cr.get(), cx - ux, cy - uy);
        cairo_close_path(cr.get());
        cairo_move_to(cr.get(), cx - ux, cy - uy);
        cairo_line_to(cr.get(), cx, cy);
        cairo_line_to(cr.get(), cx + ux, cy - uy);
        cairo_move_to(cr.get(), cx, cy);
        cairo_line_to(cr.get(), cx, cy + r);
        cairo_stroke(cr.get());
    } else if (spec.format == PageTypeFormat::Lined) {
        // Horizontal ruled lines + left margin line
        cairo_set_source_rgba(cr.get(), 0.25, 0.48, 0.82, 0.28);
        cairo_set_line_width(cr.get(), 0.7);
        for (double y = py + 13.0; y < py + ph - 6.0; y += 11.0) {
            cairo_move_to(cr.get(), px, y);
            cairo_line_to(cr.get(), px + pw, y);
        }
        cairo_stroke(cr.get());

        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.55);
        cairo_set_line_width(cr.get(), 1.0);
        cairo_move_to(cr.get(), px + 24.0, py);
        cairo_line_to(cr.get(), px + 24.0, py + ph);
        cairo_stroke(cr.get());

        Util::cairo_set_source_rgbi(cr.get(), spec.defaultPenColor, 0.55);
        cairo_set_line_width(cr.get(), 1.25);
        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr.get(), px + 32.0, py + 21.0);
        cairo_line_to(cr.get(), px + 96.0, py + 21.0);
        cairo_move_to(cr.get(), px + 32.0, py + 32.0);
        cairo_line_to(cr.get(), px + 78.0, py + 32.0);
        cairo_stroke(cr.get());
    } else if (spec.format == PageTypeFormat::Dotted) {
        // Dot matrix
        cairo_set_source_rgba(cr.get(), 0.35, 0.45, 0.58, 0.45);
        for (double y = py + 9.0; y < py + ph - 4.0; y += 9.5) {
            for (double x = px + 9.0; x < px + pw - 4.0; x += 9.5) {
                cairo_arc(cr.get(), x, y, 0.9, 0.0, 6.2831853);
                cairo_fill(cr.get());
            }
        }
        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.85);
        cairo_set_line_width(cr.get(), 1.4);
        cairo_arc(cr.get(), px + pw * 0.5, py + ph * 0.5, 16.0, 0.0, 6.2831853);
        cairo_stroke(cr.get());
    } else {
        // Classic Whiteboard
        Util::cairo_set_source_rgbi(cr.get(), spec.previewAccent, 0.78);
        cairo_set_line_width(cr.get(), 1.6);
        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr.get(), px + 18.0, py + ph * 0.44);
        cairo_curve_to(cr.get(), px + 44.0, py + ph * 0.25, px + 76.0, py + ph * 0.62, px + 114.0, py + ph * 0.36);
        cairo_stroke(cr.get());

        Util::cairo_set_source_rgbi(cr.get(), spec.defaultPenColor, 0.42);
        cairo_set_line_width(cr.get(), 1.15);
        cairo_move_to(cr.get(), px + 18.0, py + ph * 0.65);
        cairo_line_to(cr.get(), px + 76.0, py + ph * 0.65);
        cairo_stroke(cr.get());
    }

    cairo_restore(cr.get());

    // Frame border
    appendRoundedRect(cr.get(), px, py, pw, ph, 6.0);
    if (isDark) {
        cairo_set_source_rgba(cr.get(), 1.0, 1.0, 1.0, 0.18);
    } else {
        cairo_set_source_rgba(cr.get(), 0.39, 0.45, 0.55, 0.36);
    }
    cairo_set_line_width(cr.get(), 1.0);
    cairo_stroke(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

struct RecentEntry {
    fs::path path;
    time_t modified = 0;
    bool isPdf = false;
};
}  // namespace

NewBoardHub::NewBoardHub(MainWindow* mainWindow, GtkOverlay* overlay, Control* control):
        mainWindow(mainWindow), overlay(overlay), control(control) {
    if (!this->overlay || !this->control) {
        return;
    }

    buildUi();

    gtk_widget_set_no_show_all(this->backdropWidget, TRUE);
    gtk_widget_hide(this->backdropWidget);
    gtk_overlay_add_overlay(this->overlay, this->backdropWidget);

    if (this->mainWindow && this->mainWindow->getWindow()) {
        this->keyPressHandlerId = g_signal_connect(
                this->mainWindow->getWindow(), "key-press-event",
                G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer data) -> gboolean {
                    auto* self = static_cast<NewBoardHub*>(data);
                    if (self && self->isVisible() && ev && ev->keyval == GDK_KEY_Escape) {
                        self->hide();
                        return TRUE;
                    }
                    return FALSE;
                }),
                this);
    }
}

NewBoardHub::~NewBoardHub() {
    if (this->keyPressHandlerId != 0 && this->mainWindow && this->mainWindow->getWindow()) {
        g_signal_handler_disconnect(this->mainWindow->getWindow(), this->keyPressHandlerId);
        this->keyPressHandlerId = 0;
    }
    if (this->backdropWidget) {
        gtk_widget_destroy(this->backdropWidget);
        this->backdropWidget = nullptr;
        this->hubCard = nullptr;
        this->recentListBox = nullptr;
    }
}

void NewBoardHub::buildUi() {
    this->backdropWidget = gtk_event_box_new();
    gtk_widget_set_name(this->backdropWidget, "sersifNewBoardHubBackdrop");
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(this->backdropWidget), TRUE);
    gtk_widget_set_halign(this->backdropWidget, GTK_ALIGN_FILL);
    gtk_widget_set_valign(this->backdropWidget, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(this->backdropWidget, TRUE);
    gtk_widget_set_vexpand(this->backdropWidget, TRUE);
    gtk_widget_add_events(this->backdropWidget, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(this->backdropWidget, "button-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton*, gpointer data) -> gboolean {
                         if (auto* self = static_cast<NewBoardHub*>(data)) {
                             self->hide();
                         }
                         return TRUE;
                     }),
                     this);

    // Inner event box swallows clicks on the hub card itself so clicking inside does not dismiss
    GtkWidget* cardInterceptor = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(cardInterceptor), FALSE);
    gtk_widget_set_halign(cardInterceptor, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(cardInterceptor, GTK_ALIGN_CENTER);
    gtk_widget_add_events(cardInterceptor, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(cardInterceptor, "button-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton*, gpointer) -> gboolean { return TRUE; }), nullptr);

    this->hubCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_name(this->hubCard, "sersifNewBoardHub");
    gtk_widget_set_size_request(this->hubCard, 740, -1);

    // Header row
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(hdr, "sersif-hub-header");

    GtkWidget* hdrTitles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(hdrTitles, TRUE);
    GtkWidget* titleLbl = gtk_label_new(_("New Board & Templates"));
    gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(titleLbl, "sersif-hub-title");
    GtkWidget* subLbl = gtk_label_new(_("Pick a surface template for your new board or reopen a recent file."));
    gtk_widget_set_halign(subLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(subLbl, "sersif-hub-subtitle");
    gtk_box_append(GTK_BOX(hdrTitles), titleLbl);
    gtk_box_append(GTK_BOX(hdrTitles), subLbl);
    gtk_box_append(GTK_BOX(hdr), hdrTitles);

    GtkWidget* closeBtn = gtk_button_new_with_label("✕");
    gtk_widget_set_can_focus(closeBtn, FALSE);
    gtk_widget_set_valign(closeBtn, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(closeBtn, _("Start with blank board (Esc)"));
    gtk_widget_add_css_class(closeBtn, "sersif-hub-close-btn");
    g_signal_connect_swapped(closeBtn, "clicked",
                             G_CALLBACK(+[](NewBoardHub* self) {
                                 if (self) {
                                     self->hide();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(hdr), closeBtn);
    gtk_box_append(GTK_BOX(this->hubCard), hdr);

    // Scrollable body for Templates Grid + Recent Files
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 480);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);

    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);

    // Section 1: Board Templates Grid
    GtkWidget* tplSecLbl = gtk_label_new(_("Board Templates"));
    gtk_widget_set_halign(tplSecLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(tplSecLbl, "sersif-hub-section-lbl");
    gtk_box_append(GTK_BOX(body), tplSecLbl);

    GtkWidget* flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 3);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 10);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 10);

    GladeSearchpath* sp = this->control ? this->control->getGladeSearchPath() : nullptr;
    for (const auto& spec: BoardTemplateCatalog::getDefaultTemplates()) {
        GtkWidget* cardBtn = gtk_button_new();
        gtk_widget_set_can_focus(cardBtn, FALSE);
        gtk_widget_add_css_class(cardBtn, "sersif-hub-card");
        gtk_widget_set_tooltip_text(cardBtn, spec.subtitle.c_str());

        GtkWidget* cv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        GtkWidget* preview = createTemplatePreviewImage(spec, sp, 152, 84);
        gtk_widget_set_halign(preview, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(cv), preview);

        GtkWidget* tLbl = gtk_label_new(spec.title.c_str());
        gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(tLbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(tLbl, "sersif-hub-card-title");
        gtk_box_append(GTK_BOX(cv), tLbl);

        GtkWidget* sLbl = gtk_label_new(spec.subtitle.c_str());
        gtk_widget_set_halign(sLbl, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(sLbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(sLbl, "sersif-hub-card-sub");
        gtk_box_append(GTK_BOX(cv), sLbl);

        gtk_button_set_child(GTK_BUTTON(cardBtn), cv);

        using TemplateClickCtx = std::pair<NewBoardHub*, BoardTemplateSpec>;
        g_signal_connect_data(
                cardBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<TemplateClickCtx*>(d);
                    if (ctx && ctx->first) {
                        NewBoardHub* hub = ctx->first;
                        const BoardTemplateSpec chosen = ctx->second;
                        hub->hide();
                        if (hub->control) {
                            hub->control->applyBoardTemplate(chosen);
                        }
                    }
                }),
                new TemplateClickCtx(this, spec), +[](gpointer d, GClosure*) { delete static_cast<TemplateClickCtx*>(d); },
                GConnectFlags(0));

        gtk_flow_box_insert(GTK_FLOW_BOX(flow), cardBtn, -1);
    }
    gtk_box_append(GTK_BOX(body), flow);

    // Section 2: Recent Files Header + Open File button
    GtkWidget* recHdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* recLbl = gtk_label_new(_("Recent Files"));
    gtk_widget_set_halign(recLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(recLbl, TRUE);
    gtk_widget_add_css_class(recLbl, "sersif-hub-section-lbl");
    gtk_box_append(GTK_BOX(recHdr), recLbl);

    GtkWidget* openFileBtn = gtk_button_new_with_label(_("Open File..."));
    gtk_widget_set_can_focus(openFileBtn, FALSE);
    gtk_widget_add_css_class(openFileBtn, "sersif-hub-open-btn");
    g_signal_connect_swapped(openFileBtn, "clicked",
                             G_CALLBACK(+[](NewBoardHub* self) {
                                 if (!self) {
                                     return;
                                 }
                                 Control* ctrl = self->control;
                                 self->hide();
                                 if (ctrl) {
                                     ctrl->askToOpenFile();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(recHdr), openFileBtn);
    gtk_box_append(GTK_BOX(body), recHdr);

    this->recentListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(this->recentListBox, "sersif-hub-recent-list");
    gtk_box_append(GTK_BOX(body), this->recentListBox);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), body);
    gtk_box_append(GTK_BOX(this->hubCard), scroll);

    gtk_widget_show_all(this->hubCard);
    gtk_container_add(GTK_CONTAINER(cardInterceptor), this->hubCard);
    gtk_widget_show(cardInterceptor);
    gtk_container_add(GTK_CONTAINER(this->backdropWidget), cardInterceptor);
}

void NewBoardHub::refreshRecentFiles() {
    if (!this->recentListBox || !GTK_IS_CONTAINER(this->recentListBox)) {
        return;
    }

    GList* children = gtk_container_get_children(GTK_CONTAINER(this->recentListBox));
    for (GList* it = children; it != nullptr; it = it->next) {
        gtk_widget_destroy(GTK_WIDGET(it->data));
    }
    g_list_free(children);

    auto recent = RecentManager::getRecentFiles();
    std::vector<RecentEntry> entries;
    std::error_code ec;

    auto collect = [&](const auto& list, bool isPdf) {
        for (const auto& info: list) {
            if (!info) {
                continue;
            }
            const gchar* uri = gtk_recent_info_get_uri(info.get());
            if (!uri) {
                continue;
            }
            auto optPath = Util::fromUri(uri);
            if (!optPath || !fs::exists(*optPath, ec)) {
                continue;
            }
            bool duplicate = false;
            for (const auto& existing: entries) {
                if (existing.path == *optPath || fs::equivalent(existing.path, *optPath, ec)) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                entries.push_back({*optPath, gtk_recent_info_get_modified(info.get()), isPdf});
            }
        }
    };

    collect(recent.recentXoppFiles, false);
    collect(recent.recentPdfFiles, true);

    std::sort(entries.begin(), entries.end(),
              [](const RecentEntry& a, const RecentEntry& b) { return a.modified > b.modified; });

    constexpr size_t MAX_DISPLAY_RECENT = 7;
    if (entries.size() > MAX_DISPLAY_RECENT) {
        entries.resize(MAX_DISPLAY_RECENT);
    }

    if (entries.empty()) {
        GtkWidget* emptyLbl = gtk_label_new(_("No recent files yet — choose a board template above or open a file."));
        gtk_widget_set_halign(emptyLbl, GTK_ALIGN_START);
        gtk_widget_add_css_class(emptyLbl, "sersif-hub-empty-lbl");
        gtk_box_append(GTK_BOX(this->recentListBox), emptyLbl);
        gtk_widget_show_all(this->recentListBox);
        return;
    }

    for (const auto& entry: entries) {
        GtkWidget* rowBtn = gtk_button_new();
        gtk_widget_set_can_focus(rowBtn, FALSE);
        gtk_widget_add_css_class(rowBtn, "sersif-hub-recent-row");

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* ico = gtk_image_new_from_icon_name(entry.isPdf ? "sersif-pdf-doc" : "sersif-tab-doc",
                                                      GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 18);
        gtk_box_append(GTK_BOX(row), ico);

        GtkWidget* textCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        gtk_widget_set_hexpand(textCol, TRUE);

        auto u8Name = entry.path.filename().u8string();
        std::string nameStr(reinterpret_cast<const char*>(u8Name.data()), u8Name.size());
        GtkWidget* nameLbl = gtk_label_new(nameStr.c_str());
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(nameLbl, "sersif-hub-recent-name");
        gtk_box_append(GTK_BOX(textCol), nameLbl);

        auto u8Folder = entry.path.parent_path().u8string();
        std::string folderStr(reinterpret_cast<const char*>(u8Folder.data()), u8Folder.size());
        GtkWidget* pathLbl = gtk_label_new(folderStr.c_str());
        gtk_widget_set_halign(pathLbl, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(pathLbl), PANGO_ELLIPSIZE_START);
        gtk_widget_add_css_class(pathLbl, "sersif-hub-recent-path");
        gtk_box_append(GTK_BOX(textCol), pathLbl);

        gtk_box_append(GTK_BOX(row), textCol);
        gtk_button_set_child(GTK_BUTTON(rowBtn), row);

        auto u8Full = entry.path.u8string();
        std::string fullStr(reinterpret_cast<const char*>(u8Full.data()), u8Full.size());
        gtk_widget_set_tooltip_text(rowBtn, fullStr.c_str());

        using RecentClickCtx = std::pair<NewBoardHub*, fs::path>;
        g_signal_connect_data(
                rowBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<RecentClickCtx*>(d);
                    if (ctx && ctx->first) {
                        NewBoardHub* hub = ctx->first;
                        const fs::path target = ctx->second;
                        hub->hide();
                        if (hub->control) {
                            if (Util::hasBoardFileExt(target) && hub->control->getSettings() &&
                                hub->control->getSettings()->isSersifVscodeAutoSave()) {
                                hub->control->openProjectTab(target);
                            } else {
                                hub->control->openFile(target);
                            }
                        }
                    }
                }),
                new RecentClickCtx(this, entry.path),
                +[](gpointer d, GClosure*) { delete static_cast<RecentClickCtx*>(d); }, GConnectFlags(0));

        gtk_box_append(GTK_BOX(this->recentListBox), rowBtn);
    }

    gtk_widget_show_all(this->recentListBox);
}

void NewBoardHub::show() {
    if (!this->backdropWidget) {
        return;
    }
    refreshRecentFiles();
    gtk_widget_show(this->backdropWidget);
}

void NewBoardHub::hide() {
    if (this->backdropWidget) {
        gtk_widget_hide(this->backdropWidget);
    }
}

bool NewBoardHub::isVisible() const {
    return this->backdropWidget && gtk_widget_get_visible(this->backdropWidget);
}

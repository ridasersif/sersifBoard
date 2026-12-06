#include "SersifSettingsModal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdkkeysyms.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "control/tools/StrokeStabilizerEnum.h"
#include "filesystem.h"
#include "gui/GladeSearchpath.h"
#include "util/Color.h"
#include "util/gtk4_helper.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"

namespace {
struct ThemeSpec {
    const char* id;
    const char* title;
    const char* badge;
    const char* waveFile;  // nullptr for solid Light / Dark themes
    Color hdrStart;
    Color hdrEnd;
    Color chromeBg;
    Color surroundBg;
    Color accent;
    Color accentGlow;
    bool lightUi;
};

constexpr std::array<ThemeSpec, 6> SERSIF_THEMES = {{
        {"crimson", "Sang de Gazelle ★", "Néon Rubis", "wave-card-crimson.png", Color{0x27040eU}, Color{0x6d0e28U},
         Color{0x360715U}, Color{0x20040cU}, Color{0xbe123cU}, Color{0xfb7185U}, false},
        {"cyan", "Cyan Océan", "Néon Turquoise", "wave-card-cyan.png", Color{0x041d26U}, Color{0x0b485bU},
         Color{0x062936U}, Color{0x031820U}, Color{0x0891b2U}, Color{0x22d3eeU}, false},
        {"violet", "Violet Royal", "Néon Améthyste", "wave-card-violet.png", Color{0x180730U}, Color{0x4c1d95U},
         Color{0x230a45U}, Color{0x140529U}, Color{0x7c3aedU}, Color{0xc084fcU}, false},
        {"gold", "Ambre & Or", "Néon Doré", "wave-card-gold.png", Color{0x1d1004U}, Color{0x5c340bU},
         Color{0x2a1706U}, Color{0x180d03U}, Color{0xd97706U}, Color{0xfbbf24U}, false},
        {"light", "Blanc Classique", "Clair Pur", nullptr, Color{0xffffffU}, Color{0xf8fafcU}, Color{0xffffffU},
         Color{0xeef1f5U}, Color{0x3b82f6U}, Color{0x94a3b8U}, true},
        {"dark", "Dark Mode Pro", "Obsidian", nullptr, Color{0x161b22U}, Color{0x21262dU}, Color{0x161b22U},
         Color{0x0d1117U}, Color{0x38bdf8U}, Color{0x64748bU}, false},
}};

GtkWidget* createThemePreviewImage(const GladeSearchpath* sp, const ThemeSpec& t, int w, int h) {
    constexpr int SCALE = 2;
    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * SCALE, h * SCALE),
                                     xoj::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    // 1. Studio Surround Canvas Area
    Util::cairo_set_source_rgbi(cr.get(), t.surroundBg);
    cairo_rectangle(cr.get(), 0, 0, w, h);
    cairo_fill(cr.get());

    // 2. Top Header Bar with gradient + real transparent wave overlay
    {
        cairo_pattern_t* hg = cairo_pattern_create_linear(0, 0, w, 0);
        cairo_pattern_add_color_stop_rgb(hg, 0.0, t.hdrStart.red / 255.0, t.hdrStart.green / 255.0,
                                         t.hdrStart.blue / 255.0);
        cairo_pattern_add_color_stop_rgb(hg, 1.0, t.hdrEnd.red / 255.0, t.hdrEnd.green / 255.0, t.hdrEnd.blue / 255.0);
        cairo_set_source(cr.get(), hg);
        cairo_rectangle(cr.get(), 0, 0, w, 18.0);
        cairo_fill(cr.get());
        cairo_pattern_destroy(hg);
    }

    if (t.waveFile && sp) {
        fs::path wp = sp->findFile("branding", t.waveFile);
        if (!wp.empty() && fs::exists(wp)) {
            GError* err = nullptr;
            xoj::util::GObjectSPtr<GdkPixbuf> pb(
                    gdk_pixbuf_new_from_file_at_scale(wp.string().c_str(), static_cast<int>(w * 1.45), 40, FALSE,
                                                      &err),
                    xoj::util::adopt);
            if (err) {
                g_error_free(err);
            }
            if (pb) {
                cairo_save(cr.get());
                cairo_rectangle(cr.get(), 0, 0, w, 18.0);
                cairo_clip(cr.get());
                cairo_translate(cr.get(), w * 0.28, -1.0);
                cairo_scale(cr.get(), 0.5, 0.5);
                gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), 0, 0);
                cairo_paint(cr.get());
                cairo_restore(cr.get());
            }
        }
    }

    // Mini pill inside header bar
    cairo_set_source_rgba(cr.get(), t.lightUi ? 0.90 : 0.08, t.lightUi ? 0.93 : 0.08, t.lightUi ? 0.96 : 0.12, 0.85);
    cairo_rectangle(cr.get(), w * 0.36, 5.0, w * 0.28, 8.0);
    cairo_fill(cr.get());

    // Mini glowing CTA badge top right
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_rectangle(cr.get(), w - 34.0, 5.0, 26.0, 8.0);
    cairo_fill(cr.get());

    // 3. Top Toolbar Pill Bar
    Util::cairo_set_source_rgbi(cr.get(), t.chromeBg);
    cairo_rectangle(cr.get(), 6.0, 22.0, w - 12.0, 12.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accentGlow, 0.28);
    cairo_set_line_width(cr.get(), 0.8);
    cairo_stroke(cr.get());

    // Tiny color dots inside top bar
    const double dotCols[4][3] = {{0.1, 0.1, 0.1}, {0.88, 0.11, 0.28}, {0.06, 0.65, 0.45}, {0.15, 0.48, 0.92}};
    for (int d = 0; d < 4; ++d) {
        cairo_set_source_rgb(cr.get(), dotCols[d][0], dotCols[d][1], dotCols[d][2]);
        cairo_arc(cr.get(), w * 0.48 + d * 9.0, 28.0, 2.5, 0.0, 6.28318);
        cairo_fill(cr.get());
    }

    // 4. Left Vertical Tool Rail & Sidebar Thumbnail Strip
    Util::cairo_set_source_rgbi(cr.get(), t.chromeBg);
    cairo_rectangle(cr.get(), 6.0, 38.0, 11.0, h - 54.0);
    cairo_rectangle(cr.get(), 21.0, 38.0, 26.0, h - 54.0);
    cairo_fill(cr.get());

    // Mini active tool highlight
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_rectangle(cr.get(), 7.5, 41.0, 8.0, 8.0);
    cairo_fill(cr.get());

    // Mini thumbnail in sidebar
    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_rectangle(cr.get(), 25.0, 42.0, 18.0, 13.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accentGlow);
    cairo_set_line_width(cr.get(), 1.1);
    cairo_stroke(cr.get());

    // 5. Crisp White Sheet in Center Workspace
    cairo_set_source_rgba(cr.get(), 0.0, 0.0, 0.0, 0.22);
    cairo_rectangle(cr.get(), 56.0, 41.0, w - 66.0, h - 59.0);
    cairo_fill(cr.get());

    cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
    cairo_rectangle(cr.get(), 54.0, 39.0, w - 66.0, h - 59.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accentGlow, 0.35);
    cairo_set_line_width(cr.get(), 0.8);
    cairo_stroke(cr.get());

    // Tiny sample writing stroke inside white canvas
    Util::cairo_set_source_rgbi(cr.get(), t.accent);
    cairo_set_line_width(cr.get(), 1.4);
    cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr.get(), 66.0, 56.0);
    cairo_curve_to(cr.get(), 82.0, 48.0, 96.0, 62.0, 118.0, 53.0);
    cairo_stroke(cr.get());

    // 6. Bottom Status Bar
    Util::cairo_set_source_rgbi(cr.get(), t.chromeBg);
    cairo_rectangle(cr.get(), 6.0, h - 13.0, w - 12.0, 9.0);
    cairo_fill_preserve(cr.get());
    Util::cairo_set_source_rgbi(cr.get(), t.accentGlow, 0.25);
    cairo_set_line_width(cr.get(), 0.7);
    cairo_stroke(cr.get());

    // Outer frame border
    cairo_set_source_rgba(cr.get(), t.lightUi ? 0.78 : 1.0, t.lightUi ? 0.82 : 1.0, t.lightUi ? 0.86 : 1.0,
                          t.lightUi ? 0.90 : 0.16);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_rectangle(cr.get(), 0.5, 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr.get());

    return gtk_image_new_from_surface(surf.get());
}

GtkWidget* makeSecLbl(const char* icoTxt, const char* title) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* ico = gtk_label_new(icoTxt);
    gtk_widget_add_css_class(ico, "sersif-modal-sec-ico");
    GtkWidget* lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-modal-sec-lbl");
    gtk_box_append(GTK_BOX(row), ico);
    gtk_box_append(GTK_BOX(row), lbl);
    return row;
}
}  // namespace

void SersifSettingsModal::show(GtkWindow* parent, Control* control,
                               std::function<void(const std::string&)> onApplyTheme,
                               std::function<void()> onOpenSystemPrefs) {
    if (!control) {
        return;
    }
    Settings* settings = control->getSettings();
    auto* sp = control->getGladeSearchPath();

    GtkWidget* modal = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(modal, "sersifSettingsModal");
    gtk_window_set_title(GTK_WINDOW(modal), "Paramètres — Sersif Studio");

    auto applyModalThemeClass = [](GtkWidget* w, const std::string& rawId) {
        if (!w) {
            return;
        }
        const std::string tId =
                (rawId == "cyan" || rawId == "violet" || rawId == "gold" || rawId == "light" || rawId == "dark" ||
                 rawId == "crimson") ?
                        rawId :
                        std::string("crimson");
        GtkStyleContext* sctx = gtk_widget_get_style_context(w);
        for (const char* cls: {"sersif-theme-crimson", "sersif-theme-cyan", "sersif-theme-violet", "sersif-theme-gold",
                               "sersif-theme-light", "sersif-theme-dark"}) {
            gtk_style_context_remove_class(sctx, cls);
        }
        gtk_style_context_add_class(sctx, ("sersif-theme-" + tId).c_str());
    };
    const std::string initialTheme = settings ? settings->getSersifTheme() : std::string("crimson");
    applyModalThemeClass(modal, initialTheme);
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(modal), parent);
    }
    gtk_window_set_modal(GTK_WINDOW(modal), TRUE);
    gtk_window_set_position(GTK_WINDOW(modal), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_decorated(GTK_WINDOW(modal), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(modal), FALSE);
    gtk_widget_set_size_request(modal, 845, 610);

    if (GdkScreen* screen = gtk_widget_get_screen(modal)) {
        if (GdkVisual* rgba = gdk_screen_get_rgba_visual(screen)) {
            gtk_widget_set_visual(modal, rgba);
        }
    }
    gtk_widget_set_app_paintable(modal, TRUE);

    g_signal_connect(modal, "key-press-event", G_CALLBACK(+[](GtkWidget* w, GdkEventKey* ev, gpointer) -> gboolean {
                         if (ev && ev->keyval == GDK_KEY_Escape) {
                             gtk_widget_destroy(w);
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     nullptr);

    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(outer, "sersif-modal-root");
    gtk_container_add(GTK_CONTAINER(modal), outer);

    // 1. HEADER BANNER
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_name(hdr, "sersifModalHeader");

    GtkWidget* hdrIco = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(hdrIco, "sersif-modal-hdr-ico");
    gtk_box_append(GTK_BOX(hdrIco), gtk_label_new("⚙"));
    gtk_box_append(GTK_BOX(hdr), hdrIco);

    GtkWidget* hdrTitles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(hdrTitles, TRUE);
    GtkWidget* tLbl = gtk_label_new("Paramètres Sersif Studio");
    gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(tLbl, "sersif-modal-title");
    GtkWidget* sLbl = gtk_label_new("Thèmes visuels, stylet, espace de travail et préférences évolutives");
    gtk_widget_set_halign(sLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(sLbl, "sersif-modal-subtitle");
    gtk_box_append(GTK_BOX(hdrTitles), tLbl);
    gtk_box_append(GTK_BOX(hdrTitles), sLbl);
    gtk_box_append(GTK_BOX(hdr), hdrTitles);

    GtkWidget* closeX = gtk_button_new_with_label("✕");
    gtk_widget_set_name(closeX, "sersifModalCloseBtn");
    gtk_widget_set_valign(closeX, GTK_ALIGN_CENTER);
    g_signal_connect_swapped(closeX, "clicked", G_CALLBACK(gtk_widget_destroy), modal);
    gtk_box_append(GTK_BOX(hdr), closeX);
    gtk_box_append(GTK_BOX(outer), hdr);

    // 2. BODY: LEFT NAVIGATION RAIL + STACK
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, TRUE);
    gtk_box_append(GTK_BOX(outer), body);

    GtkWidget* navRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(navRail, "sersifModalNav");
    gtk_widget_set_size_request(navRail, 194, -1);
    gtk_box_append(GTK_BOX(body), navRail);

    GtkWidget* stack = gtk_stack_new();
    gtk_widget_set_name(stack, "sersifModalContent");
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_widget_set_vexpand(stack, TRUE);
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(stack), 140);
    gtk_box_append(GTK_BOX(body), stack);

    struct NavDef {
        const char* id;
        const char* label;
    };
    const std::array<NavDef, 4> navDefs = {{
            {"themes", "🎨  Thèmes & Studio"},
            {"pen", "✒  Stylo & Écriture"},
            {"workspace", "⊞  Espace & Barre"},
            {"system", "⚡  Sersif & Avancé"},
    }};
    GtkRadioButton* navGroup = nullptr;
    std::array<GtkWidget*, 4> navBtns{};
    for (size_t i = 0; i < navDefs.size(); ++i) {
        GtkWidget* nb = gtk_radio_button_new_from_widget(navGroup);
        navGroup = GTK_RADIO_BUTTON(nb);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(nb), FALSE);
        gtk_widget_set_can_focus(nb, FALSE);
        gtk_widget_add_css_class(nb, "sersif-modal-nav-btn");
        GtkWidget* lbl = gtk_label_new(navDefs[i].label);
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
    // TAB 0: THÈMES & STUDIO (6 FULL LIVE VISUAL THEMES!)
    // =========================================================================
    GtkWidget* themesPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(themesPage, "sersif-modal-page");

    GtkWidget* themeHdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* themeSec = makeSecLbl("🎨", "Apparence & Thèmes Sersif Studio (6 thèmes)");
    gtk_widget_set_hexpand(themeSec, TRUE);
    GtkWidget* livePill = gtk_label_new("Application en direct");
    gtk_widget_add_css_class(livePill, "sersif-pop-badge");
    gtk_box_append(GTK_BOX(themeHdrRow), themeSec);
    gtk_box_append(GTK_BOX(themeHdrRow), livePill);
    gtk_box_append(GTK_BOX(themesPage), themeHdrRow);

    GtkWidget* themeHint = gtk_label_new(
            "Choisissez l'ambiance de votre studio : 4 thèmes néon exclusifs, Blanc Classique pur ou Dark Mode Pro.");
    gtk_widget_set_halign(themeHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(themeHint, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(themesPage), themeHint);

    GtkWidget* themeGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(themeGrid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(themeGrid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(themeGrid), TRUE);

    const std::string activeTheme = settings ? settings->getSersifTheme() : std::string("crimson");
    struct ThemeState {
        GtkWidget* modal = nullptr;
        std::array<GtkWidget*, 6> buttons{};
        std::array<GtkWidget*, 6> badges{};
        std::function<void(const std::string&)> applyFn;
        bool guard = false;
    };
    auto* tState = new ThemeState();
    tState->modal = modal;
    tState->applyFn = std::move(onApplyTheme);
    g_object_set_data_full(G_OBJECT(modal), "sersif-theme-state", tState,
                           +[](gpointer p) { delete static_cast<ThemeState*>(p); });

    for (size_t i = 0; i < SERSIF_THEMES.size(); ++i) {
        const auto& t = SERSIF_THEMES[i];
        const bool isActive = (activeTheme == t.id) || (i == 0 && activeTheme.empty());

        GtkWidget* card = gtk_toggle_button_new();
        gtk_widget_set_can_focus(card, FALSE);
        gtk_widget_add_css_class(card, "sersif-theme-card");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(card), isActive ? TRUE : FALSE);

        GtkWidget* cv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        GtkWidget* ov = gtk_overlay_new();
        gtk_container_add(GTK_CONTAINER(ov), createThemePreviewImage(sp, t, 184, 96));

        GtkWidget* ck = gtk_label_new("✓");
        gtk_widget_add_css_class(ck, "sersif-modal-check-badge");
        gtk_widget_set_halign(ck, GTK_ALIGN_END);
        gtk_widget_set_valign(ck, GTK_ALIGN_START);
        gtk_widget_set_margin_top(ck, 5);
        gtk_widget_set_margin_end(ck, 6);
        gtk_widget_set_no_show_all(ck, TRUE);
        gtk_widget_set_visible(ck, isActive ? TRUE : FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), ck);

        GtkWidget* meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget* titleLbl = gtk_label_new(t.title);
        gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(titleLbl, TRUE);
        gtk_widget_add_css_class(titleLbl, "sersif-theme-title");
        GtkWidget* badgeLbl = gtk_label_new(t.badge);
        gtk_widget_add_css_class(badgeLbl, "sersif-theme-badge");
        gtk_box_append(GTK_BOX(meta), titleLbl);
        gtk_box_append(GTK_BOX(meta), badgeLbl);

        gtk_box_append(GTK_BOX(cv), ov);
        gtk_box_append(GTK_BOX(cv), meta);
        gtk_button_set_child(GTK_BUTTON(card), cv);

        tState->buttons[i] = card;
        tState->badges[i] = ck;

        struct ClickCtx {
            ThemeState* state;
            size_t idx;
            const char* themeId;
        };
        g_signal_connect_data(
                card, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* cc = static_cast<ClickCtx*>(d);
                    if (cc->state->guard) {
                        return;
                    }
                    if (!gtk_toggle_button_get_active(b)) {
                        cc->state->guard = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        cc->state->guard = false;
                        return;
                    }
                    cc->state->guard = true;
                    for (size_t k = 0; k < cc->state->buttons.size(); ++k) {
                        const bool sel = (k == cc->idx);
                        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cc->state->buttons[k]), sel ? TRUE : FALSE);
                        gtk_widget_set_visible(cc->state->badges[k], sel ? TRUE : FALSE);
                    }
                    cc->state->guard = false;
                    if (cc->state->modal) {
                        GtkStyleContext* sctx = gtk_widget_get_style_context(cc->state->modal);
                        for (const char* cls: {"sersif-theme-crimson", "sersif-theme-cyan", "sersif-theme-violet",
                                               "sersif-theme-gold", "sersif-theme-light", "sersif-theme-dark"}) {
                            gtk_style_context_remove_class(sctx, cls);
                        }
                        gtk_style_context_add_class(sctx, (std::string("sersif-theme-") + cc->themeId).c_str());
                    }
                    if (cc->state->applyFn) {
                        cc->state->applyFn(cc->themeId);
                    }
                }),
                new ClickCtx{tState, i, t.id}, +[](gpointer d, GClosure*) { delete static_cast<ClickCtx*>(d); },
                GConnectFlags(0));

        gtk_grid_attach(GTK_GRID(themeGrid), card, static_cast<gint>(i % 3), static_cast<gint>(i / 3), 1, 1);
    }
    gtk_box_append(GTK_BOX(themesPage), themeGrid);
    gtk_stack_add_named(GTK_STACK(stack), themesPage, "themes");

    // =========================================================================
    // TAB 1: STYLO & ÉCRITURE
    // =========================================================================
    GtkWidget* penPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(penPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(penPage), makeSecLbl("✒", "Confort d'écriture & Stylet tablette"));

    GtkWidget* penCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(penCard, "sersif-modal-card");

    GtkWidget* pInfo = gtk_label_new(
            "Le profil par défaut est optimisé pour une latence minimale (<4 ms) sur tablette graphique.");
    gtk_widget_set_halign(pInfo, GTK_ALIGN_START);
    gtk_widget_add_css_class(pInfo, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(penCard), pInfo);

    GtkWidget* pSwitchRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* pLbl = gtk_label_new("Sensibilité à la pression du stylet");
    gtk_widget_set_hexpand(pLbl, TRUE);
    gtk_widget_set_halign(pLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(pLbl, "sersif-pop-inline-lbl");
    GtkWidget* pSw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(pSw), settings && settings->isPressureSensitivity() ? TRUE : FALSE);
    g_signal_connect_data(
            pSw, "notify::active",
            G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer sPtr) {
                if (auto* s = static_cast<Settings*>(sPtr)) {
                    s->setPressureSensitivity(gtk_switch_get_active(GTK_SWITCH(sw)) == TRUE);
                }
            }),
            settings, nullptr, GConnectFlags(0));
    gtk_box_append(GTK_BOX(pSwitchRow), pLbl);
    gtk_box_append(GTK_BOX(pSwitchRow), pSw);
    gtk_box_append(GTK_BOX(penCard), pSwitchRow);

    GtkWidget* finRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* finLbl = gtk_label_new("Compléter la fin du trait au lever du stylet");
    gtk_widget_set_hexpand(finLbl, TRUE);
    gtk_widget_set_halign(finLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(finLbl, "sersif-pop-inline-lbl");
    GtkWidget* finSw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(finSw), settings && settings->getStabilizerFinalizeStroke() ? TRUE : FALSE);
    g_signal_connect_data(
            finSw, "notify::active",
            G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer sPtr) {
                if (auto* s = static_cast<Settings*>(sPtr)) {
                    s->setStabilizerFinalizeStroke(gtk_switch_get_active(GTK_SWITCH(sw)) == TRUE);
                }
            }),
            settings, nullptr, GConnectFlags(0));
    gtk_box_append(GTK_BOX(finRow), finLbl);
    gtk_box_append(GTK_BOX(finRow), finSw);
    gtk_box_append(GTK_BOX(penCard), finRow);
    gtk_box_append(GTK_BOX(penPage), penCard);
    gtk_stack_add_named(GTK_STACK(stack), penPage, "pen");

    // =========================================================================
    // TAB 2: ESPACE & BARRE
    // =========================================================================
    GtkWidget* wsPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(wsPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(wsPage), makeSecLbl("⊞", "Disposition du Studio & Sauvegarde"));

    GtkWidget* wsCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(wsCard, "sersif-modal-card");

    GtkWidget* sbRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* sbLbl = gtk_label_new("Afficher le volet des vignettes (Pages)");
    gtk_widget_set_hexpand(sbLbl, TRUE);
    gtk_widget_set_halign(sbLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(sbLbl, "sersif-pop-inline-lbl");
    GtkWidget* sbSw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sbSw), settings && settings->isSidebarVisible() ? TRUE : FALSE);
    using SbPair = std::pair<GtkWindow*, Settings*>;
    auto* sbPair = new SbPair(parent, settings);
    g_signal_connect_data(
            sbSw, "notify::active",
            G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer d) {
                auto* pair = static_cast<SbPair*>(d);
                const bool vis = (gtk_switch_get_active(GTK_SWITCH(sw)) == TRUE);
                if (pair->first && G_IS_ACTION_GROUP(pair->first)) {
                    g_action_group_change_action_state(G_ACTION_GROUP(pair->first), "show-sidebar",
                                                       g_variant_new_boolean(vis ? TRUE : FALSE));
                } else if (pair->second) {
                    pair->second->setSidebarVisible(vis);
                }
            }),
            sbPair, +[](gpointer d, GClosure*) { delete static_cast<SbPair*>(d); }, GConnectFlags(0));
    gtk_box_append(GTK_BOX(sbRow), sbLbl);
    gtk_box_append(GTK_BOX(sbRow), sbSw);
    gtk_box_append(GTK_BOX(wsCard), sbRow);

    GtkWidget* autoRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* autoLbl = gtk_label_new("Sauvegarde automatique de secours");
    gtk_widget_set_hexpand(autoLbl, TRUE);
    gtk_widget_set_halign(autoLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(autoLbl, "sersif-pop-inline-lbl");
    GtkWidget* autoSw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(autoSw), settings && settings->isAutosaveEnabled() ? TRUE : FALSE);
    g_signal_connect_data(
            autoSw, "notify::active",
            G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer sPtr) {
                if (auto* s = static_cast<Settings*>(sPtr)) {
                    s->setAutosaveEnabled(gtk_switch_get_active(GTK_SWITCH(sw)) == TRUE);
                }
            }),
            settings, nullptr, GConnectFlags(0));
    gtk_box_append(GTK_BOX(autoRow), autoLbl);
    gtk_box_append(GTK_BOX(autoRow), autoSw);
    gtk_box_append(GTK_BOX(wsCard), autoRow);
    gtk_box_append(GTK_BOX(wsPage), wsCard);
    gtk_stack_add_named(GTK_STACK(stack), wsPage, "workspace");

    // =========================================================================
    // TAB 3: SYSTÈME & AVANCÉ
    // =========================================================================
    GtkWidget* sysPage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(sysPage, "sersif-modal-page");
    gtk_box_append(GTK_BOX(sysPage), makeSecLbl("⚡", "Sersif Studio — Modules & Préférences avancées"));

    GtkWidget* sysCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(sysCard, "sersif-modal-card");
    GtkWidget* aboutLbl = gtk_label_new(
            "Sersif Board Studio • Édition Sersif Académie\n"
            "Architecture modulaire prête pour les prochains modules : Sersif Axiome AI, Export Cloud & Raccourcis.");
    gtk_widget_set_halign(aboutLbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(aboutLbl), TRUE);
    gtk_label_set_xalign(GTK_LABEL(aboutLbl), 0.0f);
    gtk_widget_add_css_class(aboutLbl, "sersif-pen-sub");
    gtk_box_append(GTK_BOX(sysCard), aboutLbl);

    GtkWidget* openPrefsBtn = gtk_button_new_with_label("⚙  Ouvrir les Préférences Système complètes...");
    gtk_widget_set_can_focus(openPrefsBtn, FALSE);
    gtk_widget_add_css_class(openPrefsBtn, "sersif-modal-cfg-btn");
    using OpenPrefsPair = std::pair<GtkWidget*, std::function<void()>>;
    auto* prefsCb = new OpenPrefsPair(modal, std::move(onOpenSystemPrefs));
    g_signal_connect_data(
            openPrefsBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer d) {
                auto* pair = static_cast<OpenPrefsPair*>(d);
                auto fn = std::move(pair->second);
                gtk_widget_destroy(pair->first);
                if (fn) {
                    fn();
                }
            }),
            prefsCb, +[](gpointer d, GClosure*) { delete static_cast<OpenPrefsPair*>(d); }, GConnectFlags(0));
    gtk_box_append(GTK_BOX(sysCard), openPrefsBtn);
    gtk_box_append(GTK_BOX(sysPage), sysCard);
    gtk_stack_add_named(GTK_STACK(stack), sysPage, "system");

    // 3. FOOTER
    GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(footer, "sersifModalFooter");
    GtkWidget* footNote = gtk_label_new("Les modifications s'appliquent instantanément et sont enregistrées.");
    gtk_widget_set_hexpand(footNote, TRUE);
    gtk_widget_set_halign(footNote, GTK_ALIGN_START);
    gtk_widget_add_css_class(footNote, "sersif-pen-sub");
    GtkWidget* doneBtn = gtk_button_new_with_label("✓  Terminer");
    gtk_widget_set_can_focus(doneBtn, FALSE);
    gtk_widget_add_css_class(doneBtn, "sersif-pop-btn-primary");
    g_signal_connect_swapped(doneBtn, "clicked", G_CALLBACK(gtk_widget_destroy), modal);
    gtk_box_append(GTK_BOX(footer), footNote);
    gtk_box_append(GTK_BOX(footer), doneBtn);
    gtk_box_append(GTK_BOX(outer), footer);

    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(navBtns[0]), TRUE);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "themes");

    gtk_widget_show_all(modal);
}

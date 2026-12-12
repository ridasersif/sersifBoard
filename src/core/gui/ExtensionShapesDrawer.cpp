#include "ExtensionShapesDrawer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <utility>

#include <gdk-pixbuf/gdk-pixbuf.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "extensions/ExtensionManifest.h"
#include "gui/Floating3DInspectorPanel.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/MainWindow.h"
#include "util/i18n.h"

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c: s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    const std::string h = toLowerAscii(haystack);
    const std::string n = toLowerAscii(needle);
    return h.find(n) != std::string::npos;
}

std::string normalizePrimaryLocale(std::string_view raw) {
    const size_t sep = raw.find_first_of("_-@.");
    const std::string_view sub = (sep == std::string_view::npos) ? raw : raw.substr(0, sep);
    std::string out = toLowerAscii(sub);
    if (out.empty() || out == "c" || out == "posix") {
        return "en";
    }
    return out;
}

std::string extractModelId(const srb::ext::ShapeContribution& shape) {
    const std::string_view entry = shape.webviewEntry;
    const size_t q = entry.find('?');
    if (q != std::string_view::npos) {
        const size_t hash = entry.find('#', q);
        std::string_view query =
                (hash == std::string_view::npos) ? entry.substr(q + 1) : entry.substr(q + 1, hash - q - 1);
        while (!query.empty()) {
            const size_t amp = query.find('&');
            const std::string_view pair = (amp == std::string_view::npos) ? query : query.substr(0, amp);
            if (pair.rfind("model=", 0) == 0 && pair.size() > 6) {
                return std::string(pair.substr(6));
            }
            if (amp == std::string_view::npos) {
                break;
            }
            query.remove_prefix(amp + 1);
        }
    }
    return shape.id;
}

std::string normalizeCategoryKey(std::string_view rawGroup) {
    const std::string g = toLowerAscii(rawGroup);
    if (g == "solids" || g == "solid" || g == "polyhedra" || g == "geometry") return "solids";
    if (g == "surfaces" || g == "surface" || g == "analytic" || g == "conics") return "surfaces";
    if (g == "coords" || g == "vectors" || g == "linear" || g == "coordinates") return "coords";
    if (g == "mechanics" || g == "mech" || g == "engineering") return "mechanics";
    if (g == "thermo" || g == "thermodynamics" || g == "fluids" || g == "fluid" || g == "heat") return "thermo";
    if (g == "em" || g == "electricity" || g == "magnetism" || g == "electromagnetism") return "em";
    if (g == "optics" || g == "waves" || g == "optics-waves") return "optics";
    if (g == "relativity" || g == "nuclear" || g == "particle" || g == "astrophysics") return "relativity";
    if (g == "atomic" || g == "quantum" || g == "crystal" || g == "crystals") return "atomic";
    if (g == "custom" || g == "import" || g == "models") return "custom";
    return g;
}

const char* localizedCategoryLabel(std::string_view catKey, std::string_view locale) {
    struct CatTr {
        const char* key;
        const char* en;
        const char* ar;
        const char* fr;
    };
    static constexpr std::array<CatTr, 11> kCats = {{
            {"all", "All", "الكل", "Tous"},
            {"coords", "Vectors & Coords", "الإحداثيات والمتجهات", "Repères & Vecteurs"},
            {"mechanics", "Mechanics", "ميكانيكا النقطة والصلب", "Mécanique"},
            {"em", "Electromagnetism", "الكهرومغناطيسية", "Électromagnétisme"},
            {"optics", "Optics & Waves", "البصريات والموجات", "Optique & Ondes"},
            {"thermo", "Thermo & Fluids", "الحرارية والمائعة", "Thermo & Fluides"},
            {"relativity", "Relativity & Nuclear", "النسبية والنووية", "Relativité & Nucléaire"},
            {"atomic", "Atomic & Crystals", "الذرة والبلورات", "Atome & Cristaux"},
            {"surfaces", "Math & Surfaces", "السطوح والمعادلات", "Surfaces Analytiques"},
            {"solids", "Solids & Polyhedra", "المجسمات ومتعددات الوجوه", "Solides 3D"},
            {"custom", "Custom 3D Model", "استيراد مجسم 3D", "Modèle 3D"},
    }};
    for (const auto& c: kCats) {
        if (catKey == c.key) {
            if (locale == "ar") return c.ar;
            if (locale == "fr") return c.fr;
            return c.en;
        }
    }
    return nullptr;
}

size_t categoryPriorityRank(std::string_view catKey) {
    static constexpr std::array<std::string_view, 11> kOrder = {{
            "all",
            "coords",
            "mechanics",
            "em",
            "optics",
            "thermo",
            "relativity",
            "atomic",
            "surfaces",
            "solids",
            "custom",
    }};
    for (size_t i = 0; i < kOrder.size(); ++i) {
        if (catKey == kOrder[i]) {
            return i;
        }
    }
    return kOrder.size();
}

void setCairoColorFromStyle(cairo_t* cr, GtkWidget* w) {
    GtkWidget* parent = gtk_widget_get_parent(w);
    GtkWidget* styleTarget = (parent && GTK_IS_BUTTON(parent)) ? parent : w;
    GdkRGBA fg{0.9, 0.9, 0.9, 1.0};
    gtk_style_context_get_color(gtk_widget_get_style_context(styleTarget), gtk_widget_get_state_flags(styleTarget),
                                &fg);
    gdk_cairo_set_source_rgba(cr, &fg);
}

GtkWidget* createVectorIcon(int sizePx, gboolean (*drawCb)(GtkWidget*, cairo_t*, gpointer), gpointer data = nullptr) {
    GtkWidget* da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, sizePx, sizePx);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(da, GTK_ALIGN_CENTER);
    g_signal_connect(da, "draw", G_CALLBACK(drawCb), data);
    return da;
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

gboolean drawCube3DIcon(GtkWidget* w, cairo_t* cr, gpointer) {
    setCairoColorFromStyle(cr, w);
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    const double cx = s * 0.5;
    const double cy = s * 0.5;
    const double r = s * 0.40;
    const double dx = r * 0.866;
    const double dy = r * 0.5;
    cairo_set_line_width(cr, 1.45);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, cx, cy - r);
    cairo_line_to(cr, cx + dx, cy - dy);
    cairo_line_to(cr, cx + dx, cy + dy);
    cairo_line_to(cr, cx, cy + r);
    cairo_line_to(cr, cx - dx, cy + dy);
    cairo_line_to(cr, cx - dx, cy - dy);
    cairo_close_path(cr);
    cairo_move_to(cr, cx - dx, cy - dy);
    cairo_line_to(cr, cx, cy);
    cairo_line_to(cr, cx + dx, cy - dy);
    cairo_move_to(cr, cx, cy);
    cairo_line_to(cr, cx, cy + r);
    cairo_stroke(cr);
    return TRUE;
}

gboolean drawForwardArrowIcon(GtkWidget* w, cairo_t* cr, gpointer) {
    setCairoColorFromStyle(cr, w);
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    const bool rtl = (gtk_widget_get_direction(w) == GTK_TEXT_DIR_RTL);
    cairo_save(cr);
    if (rtl) {
        cairo_translate(cr, s, 0.0);
        cairo_scale(cr, -1.0, 1.0);
    }
    cairo_set_line_width(cr, 1.65);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(cr, s * 0.34, s * 0.22);
    cairo_line_to(cr, s * 0.68, s * 0.5);
    cairo_line_to(cr, s * 0.34, s * 0.78);
    cairo_stroke(cr);
    cairo_restore(cr);
    return TRUE;
}

gboolean drawDetachOrDockIcon(GtkWidget* w, cairo_t* cr, gpointer d) {
    setCairoColorFromStyle(cr, w);
    const auto* self = static_cast<const ExtensionShapesDrawer*>(d);
    const bool isDetached = self && self->isDetached();
    const double s = static_cast<double>(std::min(gtk_widget_get_allocated_width(w),
                                                  gtk_widget_get_allocated_height(w)));
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    if (isDetached) {
        // Dock-to-left-sidebar icon: panel outline with left sidebar bar & inward arrow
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
        // Outward diagonal popout arrows (⤢)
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

GtkWidget* createScaledIconWidget(const fs::path& installDir, std::string_view relIcon, int sizePx) {
    if (!relIcon.empty()) {
        if (auto p = srb::ext::resolveSafeExtensionAssetPath(installDir, relIcon)) {
            const auto u8 = p->u8string();
            const std::string pathStr(reinterpret_cast<const char*>(u8.data()), u8.size());
            if (GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(pathStr.c_str(), sizePx, sizePx, TRUE, nullptr)) {
                GtkWidget* img = gtk_image_new_from_pixbuf(pb);
                g_object_unref(pb);
                return img;
            }
        }
    }
    GtkWidget* img = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_image_set_pixel_size(GTK_IMAGE(img), sizePx);
    return img;
}

}  // namespace

ExtensionShapesDrawer::ExtensionShapesDrawer(MainWindow* mainWindow, Control* control,
                                             Floating3DOverlayController* overlayCtrl):
        mainWindow(mainWindow), control(control), overlayCtrl(overlayCtrl) {
    buildUi();
    updateTheme(this->mainWindow && !this->mainWindow->isDarkTheme());
}

ExtensionShapesDrawer::~ExtensionShapesDrawer() {
    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(nullptr);
    }
    if (cssProvider) {
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(cssProvider));
        }
        g_object_unref(cssProvider);
        cssProvider = nullptr;
    }
    if (viewStack) {
        g_object_remove_weak_pointer(G_OBJECT(viewStack), reinterpret_cast<gpointer*>(&viewStack));
        viewStack = nullptr;
    }
    if (detachedWindow) {
        GtkWidget* dw = detachedWindow;
        g_object_remove_weak_pointer(G_OBJECT(dw), reinterpret_cast<gpointer*>(&detachedWindow));
        detachedWindow = nullptr;
        gtk_widget_destroy(dw);
    }
    if (revealer) {
        GtkWidget* rev = revealer;
        g_object_remove_weak_pointer(G_OBJECT(rev), reinterpret_cast<gpointer*>(&revealer));
        revealer = nullptr;
        gtk_widget_destroy(rev);
    }
}

std::string ExtensionShapesDrawer::resolveLocale() const {
    if (control && control->getSettings()) {
        const auto& pref = control->getSettings()->getPreferredLocale();
        if (!pref.empty()) {
            return normalizePrimaryLocale(pref);
        }
    }
    const gchar* const* langs = g_get_language_names();
    if (langs) {
        for (size_t i = 0; langs[i] != nullptr; ++i) {
            if (langs[i][0] != '\0' && std::string_view(langs[i]) != "C" && std::string_view(langs[i]) != "POSIX") {
                return normalizePrimaryLocale(langs[i]);
            }
        }
    }
    return "en";
}

void ExtensionShapesDrawer::buildUi() {
    revealer = gtk_revealer_new();
    g_object_add_weak_pointer(G_OBJECT(revealer), reinterpret_cast<gpointer*>(&revealer));
    gtk_widget_set_name(revealer, "sersifExtensionShapesDrawerRevealer");
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 160);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
    gtk_widget_set_no_show_all(revealer, TRUE);
    gtk_widget_set_vexpand(revealer, TRUE);

    viewStack = gtk_stack_new();
    g_object_add_weak_pointer(G_OBJECT(viewStack), reinterpret_cast<gpointer*>(&viewStack));
    gtk_widget_set_name(viewStack, "sersifExtensionShapesDrawer");
    gtk_stack_set_transition_type(GTK_STACK(viewStack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(viewStack), 160);
    gtk_widget_set_size_request(viewStack, 272, -1);
    gtk_widget_set_vexpand(viewStack, TRUE);
    gtk_container_add(GTK_CONTAINER(revealer), viewStack);

    drawerBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_size_request(drawerBox, 272, -1);
    gtk_widget_set_vexpand(drawerBox, TRUE);
    gtk_stack_add_named(GTK_STACK(viewStack), drawerBox, "shapes");

    // Header
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "sersif-drawer-hdr");

    headerIcon = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(headerIcon), 20);
    gtk_box_pack_start(GTK_BOX(hdr), headerIcon, FALSE, FALSE, 0);

    headerTitle = gtk_label_new(_("Shapes"));
    gtk_widget_set_halign(headerTitle, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(headerTitle), 0.5f);
    gtk_label_set_ellipsize(GTK_LABEL(headerTitle), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(headerTitle), "sersif-drawer-title");
    gtk_box_pack_start(GTK_BOX(hdr), headerTitle, TRUE, TRUE, 0);

    detachBtn = gtk_button_new();
    gtk_widget_set_can_focus(detachBtn, FALSE);
    gtk_widget_set_tooltip_text(detachBtn, _("Detach Window"));
    gtk_style_context_add_class(gtk_widget_get_style_context(detachBtn), "sersif-drawer-hdr-btn");
    gtk_container_add(GTK_CONTAINER(detachBtn), createVectorIcon(14, drawDetachOrDockIcon, this));
    g_signal_connect(detachBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<ExtensionShapesDrawer*>(d)) {
                             self->toggleDetached();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(hdr), detachBtn, FALSE, FALSE, 0);

    GtkWidget* closeBtn = gtk_button_new();
    gtk_widget_set_can_focus(closeBtn, FALSE);
    gtk_widget_set_tooltip_text(closeBtn, _("Close"));
    gtk_style_context_add_class(gtk_widget_get_style_context(closeBtn), "sersif-drawer-hdr-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(closeBtn), "sersif-drawer-close");
    gtk_container_add(GTK_CONTAINER(closeBtn), createVectorIcon(14, drawCloseIcon));
    g_signal_connect(closeBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<ExtensionShapesDrawer*>(d)) {
                             self->closeDrawer();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(hdr), closeBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(drawerBox), hdr, FALSE, FALSE, 0);

    // Quick banner to jump back to the active 3D shape settings when browsing shapes
    activeShapeBannerBtn = gtk_button_new();
    gtk_widget_set_can_focus(activeShapeBannerBtn, FALSE);
    gtk_widget_set_no_show_all(activeShapeBannerBtn, TRUE);
    gtk_widget_set_margin_start(activeShapeBannerBtn, 8);
    gtk_widget_set_margin_end(activeShapeBannerBtn, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(activeShapeBannerBtn), "sersif-drawer-active-btn");
    GtkWidget* bannerBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(bannerBox), createVectorIcon(14, drawCube3DIcon), FALSE, FALSE, 0);
    GtkWidget* bannerLbl = gtk_label_new(_("Active 3D Shape Settings"));
    gtk_widget_set_halign(bannerLbl, GTK_ALIGN_START);
    gtk_label_set_yalign(GTK_LABEL(bannerLbl), 0.5f);
    gtk_label_set_ellipsize(GTK_LABEL(bannerLbl), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(bannerBox), bannerLbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bannerBox), createVectorIcon(12, drawForwardArrowIcon), FALSE, FALSE, 0);
    gtk_widget_show_all(bannerBox);
    gtk_container_add(GTK_CONTAINER(activeShapeBannerBtn), bannerBox);
    g_signal_connect(activeShapeBannerBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
                         if (auto* self = static_cast<ExtensionShapesDrawer*>(d)) {
                             self->showInspectorView();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(drawerBox), activeShapeBannerBtn, FALSE, FALSE, 0);

    // Search entry
    searchEntry = gtk_search_entry_new();
    gtk_widget_set_margin_start(searchEntry, 8);
    gtk_widget_set_margin_end(searchEntry, 8);
    gtk_entry_set_placeholder_text(GTK_ENTRY(searchEntry), _("Search shapes..."));
    g_signal_connect(searchEntry, "search-changed", G_CALLBACK(+[](GtkSearchEntry* e, gpointer d) {
                         auto* self = static_cast<ExtensionShapesDrawer*>(d);
                         if (!self) return;
                         const char* txt = gtk_entry_get_text(GTK_ENTRY(e));
                         self->searchQuery = txt ? txt : "";
                         self->rebuildGrid();
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(drawerBox), searchEntry, FALSE, FALSE, 0);

    // Category filter pills
    categoryBox = gtk_flow_box_new();
    gtk_widget_set_margin_start(categoryBox, 8);
    gtk_widget_set_margin_end(categoryBox, 8);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(categoryBox), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(categoryBox), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(categoryBox), 4);
    gtk_box_pack_start(GTK_BOX(drawerBox), categoryBox, FALSE, FALSE, 0);

    // Grid scroll container
    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroller, TRUE);

    GtkWidget* gridWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(gridWrap, 8);
    gtk_widget_set_margin_end(gridWrap, 8);
    gtk_widget_set_margin_bottom(gridWrap, 10);

    flowBox = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flowBox), GTK_SELECTION_NONE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flowBox), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flowBox), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flowBox), 6);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flowBox), 6);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flowBox), TRUE);
    gtk_box_pack_start(GTK_BOX(gridWrap), flowBox, FALSE, FALSE, 0);

    emptyLabel = gtk_label_new(_("No matching shapes."));
    gtk_style_context_add_class(gtk_widget_get_style_context(emptyLabel), "sersif-drawer-empty");
    gtk_widget_set_no_show_all(emptyLabel, TRUE);
    gtk_box_pack_start(GTK_BOX(gridWrap), emptyLabel, FALSE, FALSE, 8);

    gtk_container_add(GTK_CONTAINER(scroller), gridWrap);
    gtk_box_pack_start(GTK_BOX(drawerBox), scroller, TRUE, TRUE, 0);

    gtk_widget_show_all(drawerBox);
    gtk_widget_show(viewStack);
}

void ExtensionShapesDrawer::attachInspectorPanel(Floating3DInspectorPanel* inspector) {
    embeddedInspector = inspector;
    if (!embeddedInspector || !viewStack) {
        return;
    }
    GtkWidget* inspWidget = embeddedInspector->getWidget();
    if (!inspWidget) {
        return;
    }
    if (GtkWidget* parent = gtk_widget_get_parent(inspWidget)) {
        g_object_ref(inspWidget);
        gtk_container_remove(GTK_CONTAINER(parent), inspWidget);
        gtk_stack_add_named(GTK_STACK(viewStack), inspWidget, "inspector");
        g_object_unref(inspWidget);
    } else {
        gtk_stack_add_named(GTK_STACK(viewStack), inspWidget, "inspector");
    }
    embeddedInspector->setEmbeddedCallbacks(
            [this]() { this->showShapesView(); },
            [this]() { this->showInspectorView(); },
            [this]() {
                if (this->cachedShapes.size() <= 1) {
                    this->closeDrawer();
                    return;
                }
                if (this->activeShapeBannerBtn) {
                    gtk_widget_hide(this->activeShapeBannerBtn);
                }
                if (this->viewStack) {
                    gtk_stack_set_visible_child_name(GTK_STACK(this->viewStack), "shapes");
                }
            },
            [this]() { this->toggleDetached(); });
    embeddedInspector->setEmbeddedDetachedState(detached);
}

void ExtensionShapesDrawer::showShapesView() {
    if (!detached && control && control->getWindow() && control->getSettings() &&
        control->getSettings()->isSidebarVisible()) {
        control->setShowSidebar(false);
    }
    if (activeShapeBannerBtn) {
        if (overlayCtrl && overlayCtrl->isOpen()) {
            gtk_widget_show(activeShapeBannerBtn);
        } else {
            gtk_widget_hide(activeShapeBannerBtn);
        }
    }
    if (detached && detachedWindow && viewStack) {
        gtk_widget_show(viewStack);
        gtk_widget_show(detachedWindow);
        gtk_window_present(GTK_WINDOW(detachedWindow));
    } else if (revealer) {
        gtk_widget_show(revealer);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
    if (viewStack) {
        gtk_stack_set_visible_child_name(GTK_STACK(viewStack), "shapes");
    }
}

void ExtensionShapesDrawer::showInspectorView() {
    if (!viewStack) {
        return;
    }
    if (!embeddedInspector) {
        showShapesView();
        return;
    }
    if (!detached && control && control->getWindow() && control->getSettings() &&
        control->getSettings()->isSidebarVisible()) {
        control->setShowSidebar(false);
    }
    if (detached && detachedWindow) {
        gtk_widget_show(viewStack);
        gtk_widget_show(detachedWindow);
        gtk_window_present(GTK_WINDOW(detachedWindow));
    } else if (revealer) {
        gtk_widget_show(revealer);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(viewStack), "inspector");
}

void ExtensionShapesDrawer::toggleDetached() {
    if (detached) {
        dockBack();
    } else {
        detachToWindow();
    }
}

void ExtensionShapesDrawer::detachToWindow() {
    if (detached || !viewStack) {
        return;
    }
    if (!detachedWindow) {
        detachedWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        g_object_add_weak_pointer(G_OBJECT(detachedWindow), reinterpret_cast<gpointer*>(&detachedWindow));
        gtk_widget_set_name(detachedWindow, "sersifExtensionDrawerWindow");
        gtk_window_set_type_hint(GTK_WINDOW(detachedWindow), GDK_WINDOW_TYPE_HINT_UTILITY);
        gtk_window_set_skip_taskbar_hint(GTK_WINDOW(detachedWindow), TRUE);
        gtk_window_set_default_size(GTK_WINDOW(detachedWindow), 288, 620);
        if (mainWindow && mainWindow->getWindow()) {
            gtk_window_set_transient_for(GTK_WINDOW(detachedWindow), GTK_WINDOW(mainWindow->getWindow()));
        }
        g_signal_connect(detachedWindow, "delete-event",
                         G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                             if (auto* self = static_cast<ExtensionShapesDrawer*>(d)) {
                                 self->dockBack();
                             }
                             return TRUE;
                         }),
                         this);
    }
    const char* hdrTxt = headerTitle ? gtk_label_get_text(GTK_LABEL(headerTitle)) : nullptr;
    gtk_window_set_title(GTK_WINDOW(detachedWindow), (hdrTxt && *hdrTxt) ? hdrTxt : _("3D Physics & Math"));

    g_object_ref(viewStack);
    if (GtkWidget* p = gtk_widget_get_parent(viewStack)) {
        gtk_container_remove(GTK_CONTAINER(p), viewStack);
    }
    gtk_container_add(GTK_CONTAINER(detachedWindow), viewStack);
    g_object_unref(viewStack);

    if (revealer) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
        gtk_widget_hide(revealer);
    }
    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(detachedWindow);
    }

    detached = true;
    if (detachBtn) {
        gtk_widget_set_tooltip_text(detachBtn, _("Dock to Left Sidebar"));
        gtk_widget_queue_draw(detachBtn);
    }
    if (embeddedInspector) {
        embeddedInspector->setEmbeddedDetachedState(true);
    }

    gtk_widget_show(viewStack);
    gtk_widget_show(detachedWindow);
    gtk_window_present(GTK_WINDOW(detachedWindow));
}

void ExtensionShapesDrawer::dockBack() {
    if (!detached) {
        return;
    }
    if (viewStack && revealer) {
        g_object_ref(viewStack);
        if (GtkWidget* p = gtk_widget_get_parent(viewStack)) {
            gtk_container_remove(GTK_CONTAINER(p), viewStack);
        }
        gtk_container_add(GTK_CONTAINER(revealer), viewStack);
        g_object_unref(viewStack);
        gtk_widget_show(viewStack);
    }
    if (detachedWindow) {
        gtk_widget_hide(detachedWindow);
    }
    if (overlayCtrl) {
        overlayCtrl->setInspectorWindow(nullptr);
    }

    detached = false;
    if (detachBtn) {
        gtk_widget_set_tooltip_text(detachBtn, _("Detach Window"));
        gtk_widget_queue_draw(detachBtn);
    }
    if (embeddedInspector) {
        embeddedInspector->setEmbeddedDetachedState(false);
    }

    if (control && control->getWindow() && control->getSettings() && control->getSettings()->isSidebarVisible()) {
        control->setShowSidebar(false);
    }
    if (revealer) {
        gtk_widget_show(revealer);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    }
}

void ExtensionShapesDrawer::onMainSidebarShown() {
    if (!detached && isOpen()) {
        closeDrawer();
    }
}

bool ExtensionShapesDrawer::isOpen() const noexcept {
    if (detached) {
        return detachedWindow && gtk_widget_get_visible(detachedWindow);
    }
    return revealer && gtk_widget_get_visible(revealer) &&
           gtk_revealer_get_reveal_child(GTK_REVEALER(revealer)) != FALSE;
}

void ExtensionShapesDrawer::syncForOverlayExtension(std::string_view extId) {
    if (extId.empty()) {
        return;
    }
    if (activeExtId != extId) {
        activeExtId = std::string(extId);
        activeCategory = "all";
        searchQuery.clear();
        if (searchEntry) {
            gtk_entry_set_text(GTK_ENTRY(searchEntry), "");
        }
    }
    refreshShapes();
    if (embeddedInspector) {
        embeddedInspector->setShowBackButton(cachedShapes.size() > 1);
    }
}

void ExtensionShapesDrawer::toggleForExtension(std::string_view extId) {
    auto* svc = control ? control->getExtensionService() : nullptr;
    std::vector<srb::ext::RegisteredShapeItem> extShapes;
    if (svc) {
        for (auto& item: svc->getShapesContributions()) {
            if (item.extensionId == extId) {
                extShapes.push_back(std::move(item));
            }
        }
    }
    if (extShapes.size() == 1 && !extShapes[0].spec.webviewEntry.empty()) {
        if (overlayCtrl && overlayCtrl->isOpen() && overlayCtrl->getActiveExtensionId() == extId) {
            overlayCtrl->close();
            closeDrawer();
        } else {
            const bool isNoInspector = (extShapes[0].spec.inspectorMode == "none");
            if (!isNoInspector) {
                syncForOverlayExtension(extId);
            }
            if (svc) {
                std::string err;
                (void)svc->openShapeWebview(extId, extShapes[0].spec, &err);
            }
            if (isNoInspector) {
                closeDrawer();
            }
        }
        return;
    }

    if (embeddedInspector) {
        embeddedInspector->setShowBackButton(true);
    }
    if (isOpen() && activeExtId == extId) {
        const char* curPage = viewStack ? gtk_stack_get_visible_child_name(GTK_STACK(viewStack)) : nullptr;
        if (curPage && std::string_view(curPage) == "inspector") {
            showShapesView();
            return;
        }
        closeDrawer();
    } else {
        openForExtension(extId);
    }
}

void ExtensionShapesDrawer::openForExtension(std::string_view extId) {
    activeExtId = std::string(extId);
    activeCategory = "all";
    searchQuery.clear();
    if (searchEntry) {
        gtk_entry_set_text(GTK_ENTRY(searchEntry), "");
    }
    refreshShapes();
    showShapesView();
}

void ExtensionShapesDrawer::openInspectorForExtension(std::string_view extId) {
    if (!extId.empty() && (activeExtId != extId || cachedShapes.empty())) {
        activeExtId = std::string(extId);
        activeCategory = "all";
        searchQuery.clear();
        if (searchEntry) {
            gtk_entry_set_text(GTK_ENTRY(searchEntry), "");
        }
        refreshShapes();
    }
    showInspectorView();
}

void ExtensionShapesDrawer::closeDrawer() {
    if (detached && detachedWindow) {
        gtk_widget_hide(detachedWindow);
    }
    if (revealer) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
        gtk_widget_hide(revealer);
    }
}

void ExtensionShapesDrawer::refreshShapes() {
    cachedShapes.clear();
    auto* svc = control ? control->getExtensionService() : nullptr;
    if (!svc || activeExtId.empty()) {
        rebuildCategoryPills();
        rebuildGrid();
        return;
    }

    const std::string locale = resolveLocale();
    if (auto rec = svc->findExtension(activeExtId)) {
        const std::string disp = rec->manifest.displayName.resolve(locale);
        if (headerTitle) {
            const char* titleTxt = disp.empty() ? activeExtId.c_str() : disp.c_str();
            gtk_label_set_text(GTK_LABEL(headerTitle), titleTxt);
            if (detachedWindow) {
                gtk_window_set_title(GTK_WINDOW(detachedWindow), titleTxt);
            }
        }
        if (headerIcon) {
            GtkWidget* parent = gtk_widget_get_parent(headerIcon);
            if (parent && GTK_IS_BOX(parent)) {
                GtkWidget* newIcon = createScaledIconWidget(rec->manifest.installDir, rec->manifest.icon, 20);
                gtk_box_pack_start(GTK_BOX(parent), newIcon, FALSE, FALSE, 0);
                gtk_box_reorder_child(GTK_BOX(parent), newIcon, 0);
                gtk_widget_destroy(headerIcon);
                headerIcon = newIcon;
                gtk_widget_show(headerIcon);
            }
        }
    }

    for (auto& item: svc->getShapesContributions()) {
        if (item.extensionId == activeExtId) {
            cachedShapes.push_back(std::move(item));
        }
    }

    rebuildCategoryPills();
    rebuildGrid();
}

void ExtensionShapesDrawer::rebuildCategoryPills() {
    if (!categoryBox) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(categoryBox));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
    categoryPills.clear();

    const std::string locale = resolveLocale();
    std::vector<std::string> categories = {"all"};
    for (const auto& item: cachedShapes) {
        const std::string cat = normalizeCategoryKey(item.spec.group);
        if (!cat.empty() && std::find(categories.begin(), categories.end(), cat) == categories.end()) {
            categories.push_back(cat);
        }
    }
    std::stable_sort(categories.begin(), categories.end(), [](const std::string& a, const std::string& b) {
        return categoryPriorityRank(a) < categoryPriorityRank(b);
    });

    for (const auto& catKey: categories) {
        const char* loc = localizedCategoryLabel(catKey, locale);
        const std::string btnText = loc ? std::string(loc) : catKey;
        GtkWidget* pill = gtk_toggle_button_new_with_label(btnText.c_str());
        gtk_widget_set_can_focus(pill, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), "sersif-drawer-pill");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pill), (catKey == activeCategory) ? TRUE : FALSE);

        using CatCtx = std::pair<ExtensionShapesDrawer*, std::string>;
        g_signal_connect_data(
                pill, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer d) {
                    auto* ctx = static_cast<CatCtx*>(d);
                    if (!ctx || !ctx->first || ctx->first->syncingCategory) return;
                    if (gtk_toggle_button_get_active(b)) {
                        ctx->first->activeCategory = ctx->second;
                        ctx->first->syncingCategory = true;
                        for (const auto& p: ctx->first->categoryPills) {
                            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.btn),
                                                         (p.key == ctx->second) ? TRUE : FALSE);
                        }
                        ctx->first->syncingCategory = false;
                        ctx->first->rebuildGrid();
                    } else if (ctx->first->activeCategory == ctx->second) {
                        ctx->first->syncingCategory = true;
                        gtk_toggle_button_set_active(b, TRUE);
                        ctx->first->syncingCategory = false;
                    }
                }),
                new CatCtx(this, catKey), +[](gpointer d, GClosure*) { delete static_cast<CatCtx*>(d); },
                GConnectFlags(0));

        gtk_flow_box_insert(GTK_FLOW_BOX(categoryBox), pill, -1);
        categoryPills.push_back({catKey, pill});
    }
    gtk_widget_show_all(categoryBox);
}

void ExtensionShapesDrawer::rebuildGrid() {
    if (!flowBox) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(flowBox));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    const std::string locale = resolveLocale();
    size_t shown = 0;

    for (const auto& item: cachedShapes) {
        const std::string cat = normalizeCategoryKey(item.spec.group);
        if (activeCategory != "all" && cat != activeCategory) {
            continue;
        }
        const std::string labelText = item.spec.label.resolve(locale);
        if (!searchQuery.empty() && !containsCaseInsensitive(labelText, searchQuery) &&
            !containsCaseInsensitive(item.spec.id, searchQuery) && !containsCaseInsensitive(cat, searchQuery)) {
            continue;
        }

        GtkWidget* tile = gtk_button_new();
        gtk_widget_set_can_focus(tile, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(tile), "sersif-drawer-tile");
        gtk_widget_set_tooltip_text(tile, labelText.c_str());

        GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);
        GtkWidget* thumb = createScaledIconWidget(item.installDir, item.spec.icon, 40);
        gtk_widget_set_halign(thumb, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(vbox), thumb, FALSE, FALSE, 0);

        GtkWidget* lbl = gtk_label_new(labelText.c_str());
        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 13);
        gtk_label_set_justify(GTK_LABEL(lbl), GTK_JUSTIFY_CENTER);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.5f);
        gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "sersif-drawer-tile-lbl");
        gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 0);

        gtk_container_add(GTK_CONTAINER(tile), vbox);

        using TileCtx = std::pair<ExtensionShapesDrawer*, srb::ext::RegisteredShapeItem>;
        g_signal_connect_data(
                tile, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<TileCtx*>(d);
                    if (!ctx || !ctx->first) return;
                    auto* self = ctx->first;
                    const auto& reg = ctx->second;
                    if (self->overlayCtrl && self->overlayCtrl->isOpen() &&
                        self->overlayCtrl->getActiveExtensionId() == reg.extensionId) {
                        self->overlayCtrl->switchModel(extractModelId(reg.spec));
                        self->overlayCtrl->syncGeometry();
                        self->overlayCtrl->updateAirspaceVisibility();
                        self->showInspectorView();
                        return;
                    }
                    if (auto* svc = self->control ? self->control->getExtensionService() : nullptr) {
                        std::string err;
                        if (!reg.spec.webviewEntry.empty()) {
                            (void)svc->openShapeWebview(reg.extensionId, reg.spec, &err);
                        } else if (!reg.spec.asset.empty()) {
                            (void)svc->insertShapeAsset(reg.extensionId, reg.spec, &err);
                        } else if (!reg.spec.command.empty()) {
                            (void)svc->executeCommand(reg.extensionId, reg.spec.command, srb::json::JsonValue::object(),
                                                      &err);
                        }
                    }
                }),
                new TileCtx(this, item), +[](gpointer d, GClosure*) { delete static_cast<TileCtx*>(d); },
                GConnectFlags(0));

        gtk_flow_box_insert(GTK_FLOW_BOX(flowBox), tile, -1);
        ++shown;
    }

    gtk_widget_show_all(flowBox);
    if (emptyLabel) {
        if (shown == 0) {
            gtk_widget_show(emptyLabel);
        } else {
            gtk_widget_hide(emptyLabel);
        }
    }
}

void ExtensionShapesDrawer::updateTheme(bool isLight) {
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
    const std::string border = isLight ? "#cbd5e1" : "#2b3b52";
    const std::string text = isLight ? "#0f172a" : "#f1f5f9";
    const std::string muted = isLight ? "#64748b" : "#94a3b8";
    const std::string accent = isLight ? "#0284c7" : "#0ea5e9";
    const std::string hover = isLight ? "#e2e8f0" : "#26354d";
    const std::string activeBg = isLight ? "#e0f2fe" : "rgba(14, 165, 233, 0.22)";

    const std::string css =
            "#sersifExtensionShapesDrawer, window#sersifExtensionDrawerWindow { background-color: " + bg +
            "; color: " + text + "; }\n"
            "#sersifExtensionShapesDrawer { border-right: 1px solid " + border + "; }\n"
            "#sersifExtensionShapesDrawer:dir(rtl) { border-right: none; border-left: 1px solid " + border + "; }\n"
            "window#sersifExtensionDrawerWindow #sersifExtensionShapesDrawer, "
            "window#sersifExtensionDrawerWindow #sersifExtensionShapesDrawer:dir(rtl) { "
            "border-right: none; border-left: none; }\n"
            "#sersifExtensionShapesDrawer label, window#sersifExtensionDrawerWindow label { color: " + text + "; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-hdr, window#sersifExtensionDrawerWindow .sersif-drawer-hdr { "
            "background-color: " + surface + "; border-bottom: 1px solid " + border + "; padding: 8px 10px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-title, window#sersifExtensionDrawerWindow .sersif-drawer-title { "
            "font-weight: 700; font-size: 13px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-hdr-btn, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-hdr-btn { "
            "background-color: transparent; background-image: none; border: 1px solid transparent; "
            "border-radius: 6px; color: " + muted + "; padding: 4px 5px; min-width: 24px; min-height: 24px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-hdr-btn:hover, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-hdr-btn:hover { background-color: " + hover +
            "; border-color: " + border + "; color: " + text + "; }\n"
            "#sersifExtensionShapesDrawer entry, window#sersifExtensionDrawerWindow entry { background-color: " + surface +
            "; color: " + text + "; border: 1px solid " + border + "; border-radius: 7px; padding: 3px 8px; }\n"
            "#sersifExtensionShapesDrawer entry:focus, window#sersifExtensionDrawerWindow entry:focus { border-color: " +
            accent + "; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-pill, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-pill { background-color: " + surface +
            "; background-image: none; border: 1px solid " + border + "; border-radius: 999px; color: " + text +
            "; padding: 2px 7px; font-size: 10.5px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-pill:hover, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-pill:hover { background-color: " + hover +
            "; border-color: " + accent + "; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-pill:checked, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-pill:checked { background-color: " + activeBg +
            "; border-color: " + accent + "; color: " + accent + "; font-weight: 700; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-tile, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-tile { background-color: " + surface +
            "; background-image: none; border: 1px solid " + border + "; border-radius: 9px; padding: 8px 6px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-tile:hover, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-tile:hover { background-color: " + hover +
            "; border-color: " + accent + "; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-tile-lbl, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-tile-lbl { font-size: 11px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-empty, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-empty { color: " + muted + "; font-size: 12px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-active-btn, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-active-btn { background-color: " + activeBg +
            "; background-image: none; border: 1px solid " + accent + "; border-radius: 8px; color: " + accent +
            "; font-weight: 700; font-size: 11.5px; padding: 6px 10px; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-active-btn label, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-active-btn label { color: " + accent + "; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-active-btn:hover, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-active-btn:hover { background-color: " + accent +
            "; color: #ffffff; }\n"
            "#sersifExtensionShapesDrawer .sersif-drawer-active-btn:hover label, "
            "window#sersifExtensionDrawerWindow .sersif-drawer-active-btn:hover label { color: #ffffff; }\n"
            "#sersifExtensionShapesDrawer scrollbar slider, "
            "window#sersifExtensionDrawerWindow scrollbar slider { background-color: " + border +
            "; border-radius: 999px; min-width: 6px; }\n";

    gtk_css_provider_load_from_data(cssProvider, css.c_str(), static_cast<gssize>(css.size()), nullptr);
}

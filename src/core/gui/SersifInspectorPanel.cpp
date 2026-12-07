#include "SersifInspectorPanel.h"

#include <algorithm>
#include <string>
#include <utility>

#include "control/Control.h"
#include "control/PageBackgroundChangeController.h"
#include "control/pagetype/PageTypeHandler.h"
#include "control/settings/Settings.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "model/Document.h"
#include "model/XojPage.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"
#include "view/background/BackgroundView.h"

namespace {
constexpr int PANEL_WIDTH = 264;
constexpr double PAPER_THUMB_W = 46.0;
constexpr double PAPER_THUMB_H = 58.0;

struct SwatchPreset {
    Color color;
    const char* tooltip;
};

constexpr std::array<SwatchPreset, 9> COLOR_PRESETS = {{
        {Color{0xffffffU}, "Blanc (Cahier classique)"},
        {Color{0xf4f5f7U}, "Papier Froissé (texture réaliste)"},
        {Color{0xfef9c3U}, "Crème (Papier doux)"},
        {Color{0xfce7f3U}, "Rose pastel"},
        {Color{0xe0f2feU}, "Bleu ciel"},
        {Color{0xf1f5f9U}, "Gris perle"},
        {Color{0x0f141bU}, "Tableau Noir (Craie auto)"},
        {Color{0x0f3224U}, "Tableau Vert (Craie auto)"},
        {Color{0x1e293bU}, "Ardoise sombre"},
}};

GtkWidget* createSectionTitle(const char* text) {
    GtkWidget* lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(lbl, "sersif-section-label");
    return lbl;
}

GtkWidget* createMiniPaperThumb(const PageType& pt, Color bg) {
    const int w = static_cast<int>(PAPER_THUMB_W);
    const int h = static_cast<int>(PAPER_THUMB_H);
    const double zoom = 0.24;

    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h), xoj::util::adopt);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    cairo_save(cr.get());
    cairo_scale(cr.get(), zoom, zoom);
    auto bgView = xoj::view::BackgroundView::createRuled(w / zoom, h / zoom, bg, pt, 1.0 / zoom);
    bgView->draw(cr.get());
    cairo_restore(cr.get());

    cairo_set_source_rgba(cr.get(), 0.78, 0.81, 0.86, 1.0);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_rectangle(cr.get(), 0.5, 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr.get());

    xoj::util::GObjectSPtr<GdkPixbuf> pb(gdk_pixbuf_get_from_surface(surf.get(), 0, 0, w, h), xoj::util::adopt);
    return gtk_image_new_from_pixbuf(pb.get());
}

GtkWidget* createColorDot(Color color, bool checkerboardWhite) {
    constexpr int S = 24;
    xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, S, S), xoj::util::adopt);
    xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);

    double cx = S * 0.5;
    double cy = S * 0.5;
    double r = S * 0.5 - 2.0;

    Util::cairo_set_source_rgbi(cr.get(), color, 1.0);
    cairo_arc(cr.get(), cx, cy, r, 0, 2.0 * G_PI);
    cairo_fill_preserve(cr.get());

    if (checkerboardWhite) {
        cairo_set_source_rgba(cr.get(), 0.72, 0.75, 0.80, 1.0);
    } else {
        cairo_set_source_rgba(cr.get(), 0.0, 0.0, 0.0, 0.18);
    }
    cairo_set_line_width(cr.get(), 1.2);
    cairo_stroke(cr.get());

    xoj::util::GObjectSPtr<GdkPixbuf> pb(gdk_pixbuf_get_from_surface(surf.get(), 0, 0, S, S), xoj::util::adopt);
    return gtk_image_new_from_pixbuf(pb.get());
}

GtkWidget* createBrandingThumb(const fs::path& pngPath, int w, int h, const char* fallbackLabel) {
    if (!pngPath.empty() && fs::exists(pngPath)) {
        GError* err = nullptr;
        xoj::util::GObjectSPtr<GdkPixbuf> pb(
                gdk_pixbuf_new_from_file_at_scale(pngPath.string().c_str(), w, h, TRUE, &err), xoj::util::adopt);
        if (err) {
            g_error_free(err);
        }
        if (pb) {
            xoj::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h), xoj::util::adopt);
            xoj::util::CairoSPtr cr(cairo_create(surf.get()), xoj::util::adopt);
            cairo_set_source_rgb(cr.get(), 0.99, 0.99, 1.0);
            cairo_rectangle(cr.get(), 0, 0, w, h);
            cairo_fill(cr.get());

            int pw = gdk_pixbuf_get_width(pb.get());
            int ph = gdk_pixbuf_get_height(pb.get());
            gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), (w - pw) * 0.5, (h - ph) * 0.5);
            cairo_paint(cr.get());

            xoj::util::GObjectSPtr<GdkPixbuf> out(gdk_pixbuf_get_from_surface(surf.get(), 0, 0, w, h), xoj::util::adopt);
            return gtk_image_new_from_pixbuf(out.get());
        }
    }
    GtkWidget* lbl = gtk_label_new(fallbackLabel);
    gtk_widget_add_css_class(lbl, "sersif-thumb-none");
    return lbl;
}
}  // namespace

SersifInspectorPanel::SersifInspectorPanel(Control* control): control(control) {
    PaperFormatUtils::loadDefaultPaperSizes(this->paperSizes);
    this->customFormatIdx = this->paperSizes.size();
    this->paperSizes.emplace_back(_("Custom"));
    buildUi();
    syncFromCurrentPage();
}

SersifInspectorPanel::~SersifInspectorPanel() = default;

GtkWidget* SersifInspectorPanel::getWidget() const { return this->rootWidget.get(); }

void SersifInspectorPanel::setVisible(bool visible) {
    if (this->rootWidget) {
        gtk_widget_set_visible(this->rootWidget.get(), visible);
    }
}

bool SersifInspectorPanel::isVisible() const {
    return this->rootWidget && gtk_widget_get_visible(this->rootWidget.get());
}

void SersifInspectorPanel::buildUi() {
    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(root, "sersifInspectorPanel");
    gtk_widget_set_size_request(root, PANEL_WIDTH, -1);
    gtk_widget_set_hexpand(root, false);
    this->rootWidget.reset(root, xoj::util::adopt);

    // En-tête : Onglets segmentés ("Page" | "Tableau")
    GtkWidget* tabBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_name(tabBar, "sersifInspectorTabs");

    this->tabBtnPage = gtk_button_new_with_label("Page");
    gtk_widget_add_css_class(this->tabBtnPage, "sersif-seg-btn");
    gtk_widget_set_hexpand(this->tabBtnPage, true);
    g_signal_connect(this->tabBtnPage, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->switchTab("page");
                     }),
                     this);

    this->tabBtnBrand = gtk_button_new_with_label("Tableau");
    gtk_widget_add_css_class(this->tabBtnBrand, "sersif-seg-btn");
    gtk_widget_set_hexpand(this->tabBtnBrand, true);
    g_signal_connect(this->tabBtnBrand, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->switchTab("brand");
                     }),
                     this);

    gtk_box_append(GTK_BOX(tabBar), this->tabBtnPage);
    gtk_box_append(GTK_BOX(tabBar), this->tabBtnBrand);
    gtk_box_append(GTK_BOX(root), tabBar);

    this->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(this->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(this->stack), 140);
    gtk_stack_add_named(GTK_STACK(this->stack), buildPageTab(), "page");
    gtk_stack_add_named(GTK_STACK(this->stack), buildBrandTab(), "brand");

    GtkWidget* scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), this->stack);
    gtk_widget_set_vexpand(scroller, true);
    gtk_box_append(GTK_BOX(root), scroller);

    switchTab("page");
    gtk_widget_show_all(root);
}

GtkWidget* SersifInspectorPanel::buildPageTab() {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(vbox, "sersif-inspector-body");

    // 1. Format de page
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("Format de la page"));
    this->formatCombo = gtk_combo_box_new();
    gtk_widget_add_css_class(this->formatCombo, "sersif-combo");
    PaperFormatUtils::fillPaperFormatDropDown(this->paperSizes, GTK_COMBO_BOX(this->formatCombo));
    g_signal_connect(this->formatCombo, "changed", G_CALLBACK(+[](GtkComboBox*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onPaperSizeChanged();
                     }),
                     this);
    gtk_box_append(GTK_BOX(vbox), this->formatCombo);

    // 2. Orientation
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("Orientation"));
    GtkWidget* orientBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    this->btnPortrait = gtk_button_new_with_label("Portrait");
    gtk_widget_add_css_class(this->btnPortrait, "sersif-seg-btn");
    gtk_widget_set_hexpand(this->btnPortrait, true);
    g_signal_connect(this->btnPortrait, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onOrientationClicked(true);
                     }),
                     this);

    this->btnLandscape = gtk_button_new_with_label("Paysage");
    gtk_widget_add_css_class(this->btnLandscape, "sersif-seg-btn");
    gtk_widget_set_hexpand(this->btnLandscape, true);
    g_signal_connect(this->btnLandscape, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onOrientationClicked(false);
                     }),
                     this);

    gtk_box_append(GTK_BOX(orientBox), this->btnPortrait);
    gtk_box_append(GTK_BOX(orientBox), this->btnLandscape);
    gtk_box_append(GTK_BOX(vbox), orientBox);

    // 3. Fond de page (grille 4x2 visuelle)
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("Fond de page"));
    GtkWidget* patternGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(patternGrid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(patternGrid), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(patternGrid), true);

    if (auto* pth = this->control->getPageTypes()) {
        const auto& pageTypes = pth->getPageTypes();
        size_t count = std::min<size_t>(pageTypes.size(), 8);
        for (size_t i = 0; i < count; i++) {
            const auto& info = pageTypes[i];
            GtkWidget* btn = gtk_button_new();
            gtk_widget_add_css_class(btn, "sersif-pattern-tile");
            gtk_widget_set_tooltip_text(btn, info->name.c_str());
            gtk_button_set_child(GTK_BUTTON(btn), createMiniPaperThumb(info->page, Colors::white));

            using PatternPair = std::pair<SersifInspectorPanel*, size_t>;
            auto* pairData = new PatternPair(this, i);
            g_signal_connect_data(
                    btn, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer d) {
                        auto* data = static_cast<PatternPair*>(d);
                        data->first->onPatternClicked(data->second);
                    }),
                    pairData,
                    +[](gpointer d, GClosure*) { delete static_cast<PatternPair*>(d); },
                    GConnectFlags(0));

            gtk_grid_attach(GTK_GRID(patternGrid), btn, static_cast<int>(i % 4), static_cast<int>(i / 4), 1, 1);
            this->patternButtons.emplace_back(btn, info->page);
        }
    }
    gtk_box_append(GTK_BOX(vbox), patternGrid);

    // 4. Couleur de fond (pastilles instantanées + sélecteur libre)
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("Couleur de fond"));
    GtkWidget* colorGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(colorGrid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(colorGrid), 6);

    for (size_t i = 0; i < COLOR_PRESETS.size(); i++) {
        const auto& preset = COLOR_PRESETS[i];
        GtkWidget* btn = gtk_button_new();
        gtk_widget_add_css_class(btn, "sersif-color-dot");
        gtk_widget_set_tooltip_text(btn, preset.tooltip);
        gtk_button_set_child(GTK_BUTTON(btn), createColorDot(preset.color, i == 0));

        using ColorPair = std::pair<SersifInspectorPanel*, Color>;
        auto* pairData = new ColorPair(this, preset.color);
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* data = static_cast<ColorPair*>(d);
                    data->first->onColorSwatchClicked(data->second);
                }),
                pairData,
                +[](gpointer d, GClosure*) { delete static_cast<ColorPair*>(d); },
                GConnectFlags(0));

        gtk_grid_attach(GTK_GRID(colorGrid), btn, static_cast<int>(i % 5), static_cast<int>(i / 5), 1, 1);
        this->colorButtons.emplace_back(btn, preset.color);
    }

    GtkWidget* btnCustomColor = gtk_button_new_with_label("+");
    gtk_widget_add_css_class(btnCustomColor, "sersif-color-dot");
    gtk_widget_add_css_class(btnCustomColor, "sersif-color-custom");
    gtk_widget_set_tooltip_text(btnCustomColor, "Choisir une couleur personnalisée");
    g_signal_connect(btnCustomColor, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onCustomColorClicked();
                     }),
                     this);
    gtk_grid_attach(GTK_GRID(colorGrid), btnCustomColor, 4, 1, 1, 1);
    gtk_box_append(GTK_BOX(vbox), colorGrid);

    // 5. Appliquer à toutes les pages
    GtkWidget* applyAllBtn = gtk_button_new_with_label("Appliquer à toutes les pages");
    gtk_widget_add_css_class(applyAllBtn, "sersif-apply-all-btn");
    gtk_widget_set_margin_top(applyAllBtn, 6);
    g_signal_connect(applyAllBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onApplyToAllClicked();
                     }),
                     this);
    gtk_box_append(GTK_BOX(vbox), applyAllBtn);

    return vbox;
}

GtkWidget* SersifInspectorPanel::buildBrandTab() {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(vbox, "sersif-inspector-body");

    auto* sp = this->control->getGladeSearchPath();

    // En-tête Sersif Académie
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("En-tête (Header)"));
    GtkWidget* hdrGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(hdrGrid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(hdrGrid), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(hdrGrid), true);

    const char* hdrTips[5] = {"Sans en-tête", "Modèle 1 : Pills Pro", "Modèle 2 : Minimaliste",
                              "Modèle 3 : Bandeau Vert/Or", "Modèle 4 : Badge Coin"};
    for (int i = 0; i <= 4; i++) {
        GtkWidget* btn = gtk_button_new();
        gtk_widget_add_css_class(btn, "sersif-brand-tile");
        gtk_widget_set_tooltip_text(btn, hdrTips[i]);
        fs::path p = (i > 0 && sp) ? sp->findFile("branding", "header-" + std::to_string(i) + "-light.png") : fs::path{};
        gtk_button_set_child(GTK_BUTTON(btn), createBrandingThumb(p, 96, 30, "Aucun"));

        using StylePair = std::pair<SersifInspectorPanel*, int>;
        auto* pairData = new StylePair(this, i);
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* data = static_cast<StylePair*>(d);
                    data->first->onHeaderStyleClicked(data->second);
                }),
                pairData, +[](gpointer d, GClosure*) { delete static_cast<StylePair*>(d); },
                GConnectFlags(0));

        if (i == 0) {
            gtk_grid_attach(GTK_GRID(hdrGrid), btn, 0, 0, 2, 1);
        } else {
            gtk_grid_attach(GTK_GRID(hdrGrid), btn, (i - 1) % 2, 1 + (i - 1) / 2, 1, 1);
        }
        this->headerButtons[i] = btn;
    }
    gtk_box_append(GTK_BOX(vbox), hdrGrid);

    // Watermark Sersif Académie
    gtk_box_append(GTK_BOX(vbox), createSectionTitle("Filigrane (Watermark)"));
    GtkWidget* wmGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(wmGrid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(wmGrid), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(wmGrid), true);

    const char* wmTips[5] = {"Sans filigrane", "1 : Centre 26°", "2 : Mosaïque", "3 : Marge droite", "4 : Sceau officiel"};
    for (int i = 0; i <= 4; i++) {
        GtkWidget* btn = gtk_button_new();
        gtk_widget_add_css_class(btn, "sersif-brand-tile");
        gtk_widget_set_tooltip_text(btn, wmTips[i]);
        fs::path p = (i > 0 && sp) ? sp->findFile("branding", "wm-" + std::to_string(i) + "-light.png") : fs::path{};
        gtk_button_set_child(GTK_BUTTON(btn), createBrandingThumb(p, 84, 38, "Aucun"));

        using StylePair = std::pair<SersifInspectorPanel*, int>;
        auto* pairData = new StylePair(this, i);
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* data = static_cast<StylePair*>(d);
                    data->first->onWmStyleClicked(data->second);
                }),
                pairData, +[](gpointer d, GClosure*) { delete static_cast<StylePair*>(d); },
                GConnectFlags(0));

        if (i == 0) {
            gtk_grid_attach(GTK_GRID(wmGrid), btn, 0, 0, 2, 1);
        } else {
            gtk_grid_attach(GTK_GRID(wmGrid), btn, (i - 1) % 2, 1 + (i - 1) / 2, 1, 1);
        }
        this->wmButtons[i] = btn;
    }
    gtk_box_append(GTK_BOX(vbox), wmGrid);

    GtkWidget* applyAllBtn = gtk_button_new_with_label("Appliquer à toutes les pages");
    gtk_widget_add_css_class(applyAllBtn, "sersif-apply-all-btn");
    gtk_widget_set_margin_top(applyAllBtn, 6);
    g_signal_connect(applyAllBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         static_cast<SersifInspectorPanel*>(selfPtr)->onApplyToAllClicked();
                     }),
                     this);
    gtk_box_append(GTK_BOX(vbox), applyAllBtn);

    updateHeaderSelectionStyles(this->selectedHeader);
    updateWmSelectionStyles(this->selectedWm);

    return vbox;
}

void SersifInspectorPanel::switchTab(const char* tabName) {
    if (this->stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(this->stack), tabName);
    }
    updateTabButtonStyles(tabName);
}

void SersifInspectorPanel::updateTabButtonStyles(const char* activeName) {
    bool isPage = std::string(activeName) == "page";
    auto toggle = [](GtkWidget* w, bool active) {
        if (!w) {
            return;
        }
        if (active) {
            gtk_widget_add_css_class(w, "sersif-seg-active");
        } else {
            gtk_widget_remove_css_class(w, "sersif-seg-active");
        }
    };
    toggle(this->tabBtnPage, isPage);
    toggle(this->tabBtnBrand, !isPage);
}

void SersifInspectorPanel::updateOrientationButtonStyles(bool portrait) {
    auto toggle = [](GtkWidget* w, bool active) {
        if (!w) {
            return;
        }
        if (active) {
            gtk_widget_add_css_class(w, "sersif-seg-active");
        } else {
            gtk_widget_remove_css_class(w, "sersif-seg-active");
        }
    };
    toggle(this->btnPortrait, portrait);
    toggle(this->btnLandscape, !portrait);
}

void SersifInspectorPanel::updatePatternSelectionStyles(const std::optional<PageType>& activePt) {
    for (const auto& [btn, pt]: this->patternButtons) {
        if (activePt && pt == *activePt) {
            gtk_widget_add_css_class(btn, "sersif-tile-active");
        } else {
            gtk_widget_remove_css_class(btn, "sersif-tile-active");
        }
    }
}

void SersifInspectorPanel::updateColorSelectionStyles(Color activeColor) {
    for (const auto& [btn, c]: this->colorButtons) {
        if (c == activeColor) {
            gtk_widget_add_css_class(btn, "sersif-color-active");
        } else {
            gtk_widget_remove_css_class(btn, "sersif-color-active");
        }
    }
}

void SersifInspectorPanel::updateHeaderSelectionStyles(int activeIdx) {
    for (int i = 0; i <= 4; i++) {
        if (this->headerButtons[i]) {
            if (i == activeIdx) {
                gtk_widget_add_css_class(this->headerButtons[i], "sersif-tile-active");
            } else {
                gtk_widget_remove_css_class(this->headerButtons[i], "sersif-tile-active");
            }
        }
    }
}

void SersifInspectorPanel::updateWmSelectionStyles(int activeIdx) {
    for (int i = 0; i <= 4; i++) {
        if (this->wmButtons[i]) {
            if (i == activeIdx) {
                gtk_widget_add_css_class(this->wmButtons[i], "sersif-tile-active");
            } else {
                gtk_widget_remove_css_class(this->wmButtons[i], "sersif-tile-active");
            }
        }
    }
}

void SersifInspectorPanel::syncFromCurrentPage() {
    if (!this->control) {
        return;
    }
    this->syncing = true;

    PageRef curPage = this->control->getCurrentPage();
    if (curPage) {
        double w = curPage->getWidth();
        double h = curPage->getHeight();
        bool isPortrait = h >= w;
        updateOrientationButtonStyles(isPortrait);

        PaperSize curSize(w, h);
        size_t matchedIdx = this->customFormatIdx;
        for (size_t i = 0; i < this->customFormatIdx; i++) {
            const auto& ps = std::get<xoj::util::GtkPaperSizeUPtr>(this->paperSizes[i]);
            if (curSize.equalDimensions(PaperSize(ps))) {
                matchedIdx = i;
                break;
            }
        }
        if (this->formatCombo) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(this->formatCombo), static_cast<gint>(matchedIdx));
        }

        if (!curPage->getBackgroundType().isSpecial()) {
            updatePatternSelectionStyles(curPage->getBackgroundType());
            updateColorSelectionStyles(curPage->getBackgroundColor());
        } else {
            updatePatternSelectionStyles(std::nullopt);
        }
    }

    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        this->selectedHeader = ctrl->getHeaderStyleForNewPages();
        this->selectedWm = ctrl->getWmStyleForNewPages();
        updateHeaderSelectionStyles(this->selectedHeader);
        updateWmSelectionStyles(this->selectedWm);
    }

    this->syncing = false;
}

void SersifInspectorPanel::onPaperSizeChanged() {
    if (this->syncing || !this->formatCombo || !this->control) {
        return;
    }
    int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(this->formatCombo));
    if (idx < 0 || static_cast<size_t>(idx) >= this->customFormatIdx) {
        return;
    }
    PageRef curPage = this->control->getCurrentPage();
    bool keepPortrait = curPage ? (curPage->getHeight() >= curPage->getWidth()) : true;

    PaperSize ps(std::get<xoj::util::GtkPaperSizeUPtr>(this->paperSizes[static_cast<size_t>(idx)]));
    if ((ps.height >= ps.width) != keepPortrait) {
        ps.swapWidthHeight();
    }

    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        if (!curPage || !curPage->getBackgroundType().isSpecial()) {
            ctrl->changeCurrentPageSize(ps);
        }
        ctrl->setPaperSizeForNewPages(ps);
    }
    updateOrientationButtonStyles(keepPortrait);
}

void SersifInspectorPanel::onOrientationClicked(bool portrait) {
    if (this->syncing || !this->control) {
        return;
    }
    PageRef curPage = this->control->getCurrentPage();
    if (!curPage || curPage->getBackgroundType().isSpecial()) {
        return;
    }
    PaperSize ps(curPage->getWidth(), curPage->getHeight());
    bool currentlyPortrait = ps.height >= ps.width;
    if (currentlyPortrait != portrait) {
        ps.swapWidthHeight();
        if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
            ctrl->changeCurrentPageSize(ps);
            ctrl->setPaperSizeForNewPages(ps);
        }
    }
    updateOrientationButtonStyles(portrait);
}

void SersifInspectorPanel::onPatternClicked(size_t index) {
    if (index >= this->patternButtons.size() || !this->control) {
        return;
    }
    const PageType& pt = this->patternButtons[index].second;
    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        ctrl->changeCurrentPageBackground(pt);
        ctrl->setPageTypeForNewPages(pt);
    }
    updatePatternSelectionStyles(pt);
}

void SersifInspectorPanel::onColorSwatchClicked(Color color) {
    if (!this->control) {
        return;
    }
    size_t curIdx = this->control->getCurrentPageNo();
    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        ctrl->applyBoardColorToPage(curIdx, color);
        ctrl->setBoardColorForNewPages(color);
        if (this->selectedHeader > 0 || this->selectedWm > 0) {
            ctrl->applySersifBrandingToPage(curIdx, this->selectedHeader, this->selectedWm);
        }
    }
    updateColorSelectionStyles(color);
}

void SersifInspectorPanel::onCustomColorClicked() {
    if (!this->control) {
        return;
    }
    GtkWindow* parent = this->control->getGtkWindow();
    GtkWidget* dlg = gtk_color_chooser_dialog_new("Couleur de la page", parent);
    PageRef curPage = this->control->getCurrentPage();
    if (curPage) {
        GdkRGBA rgba = Util::rgb_to_GdkRGBA(curPage->getBackgroundColor());
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(dlg), &rgba);
    }
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        GdkRGBA rgba{};
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(dlg), &rgba);
        Color chosen = Util::GdkRGBA_to_rgb(rgba);
        onColorSwatchClicked(chosen);
    }
    gtk_widget_destroy(dlg);
}

void SersifInspectorPanel::onHeaderStyleClicked(int styleId) {
    if (!this->control) {
        return;
    }
    this->selectedHeader = styleId;
    size_t curIdx = this->control->getCurrentPageNo();
    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        ctrl->setHeaderStyleForNewPages(styleId);
        ctrl->applySersifBrandingToPage(curIdx, styleId, -1);
    }
    updateHeaderSelectionStyles(styleId);
}

void SersifInspectorPanel::onWmStyleClicked(int styleId) {
    if (!this->control) {
        return;
    }
    this->selectedWm = styleId;
    size_t curIdx = this->control->getCurrentPageNo();
    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        ctrl->setWmStyleForNewPages(styleId);
        ctrl->applySersifBrandingToPage(curIdx, -1, styleId);
    }
    updateWmSelectionStyles(styleId);
}

void SersifInspectorPanel::onApplyToAllClicked() {
    if (!this->control) {
        return;
    }
    PageRef curPage = this->control->getCurrentPage();
    if (!curPage) {
        return;
    }
    if (auto* ctrl = this->control->getPageBackgroundChangeController()) {
        if (!curPage->getBackgroundType().isSpecial()) {
            ctrl->applyBackgroundToAllPages(curPage->getBackgroundType());
            ctrl->applyPageSizeToAllPages(PaperSize(curPage->getWidth(), curPage->getHeight()));
            ctrl->applyBoardColorToAllPages(curPage->getBackgroundColor());
        }
        ctrl->applySersifBrandingToAllPages(this->selectedHeader, this->selectedWm);
    }
}

#include "SersifSmartInkDialog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <sstream>
#include <type_traits>
#include <utility>

#include <pango/pango.h>

#include "control/Control.h"
#include "gui/MainWindow.h"
#include "plugin/Plugin.h"
#include "util/gtk4_helper.h"

namespace {

template <typename Fn>
void connectBtnClick(GtkWidget* btn, Fn&& fn) {
    using FnType = std::decay_t<Fn>;
    auto* heapFn = new FnType(std::forward<Fn>(fn));
    g_signal_connect_data(
            btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
}

template <typename Fn>
void connectSignal0(gpointer obj, const char* sig, Fn&& fn) {
    using FnType = std::decay_t<Fn>;
    auto* heapFn = new FnType(std::forward<Fn>(fn));
    g_signal_connect_data(
            obj, sig, G_CALLBACK(+[](gpointer, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
}

struct ConfigUiState {
    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    sersif::service::SmartInkConfig cfg;
    GtkWidget* dialog = nullptr;
    GtkWidget* previewLabel = nullptr;
    GtkWidget* fontCombo = nullptr;
    GtkWidget* autoSizeCheck = nullptr;
    GtkWidget* sizeScale = nullptr;
    GtkWidget* langCombo = nullptr;
    GtkWidget* colorModeCombo = nullptr;
    GtkWidget* colorBtn = nullptr;
    GtkWidget* spellCheck = nullptr;
    GtkWidget* shapeCheck = nullptr;
    GtkWidget* alignCheck = nullptr;
    GtkWidget* engineCombo = nullptr;
    GtkWidget* modelEntry = nullptr;
    GtkWidget* keyEntry = nullptr;
    GtkWidget* endpointEntry = nullptr;
    std::vector<std::pair<std::string, GtkWidget*>> presetBtns;
    bool updatingPresets = false;
};

void updateLivePreview(ConfigUiState* st) {
    if (!st || !st->previewLabel || !GTK_IS_LABEL(st->previewLabel)) {
        return;
    }
    double sz = st->cfg.fontSize > 1.0 ? std::clamp(st->cfg.fontSize, 14.0, 38.0) : 23.0;
    std::string fontDesc = st->cfg.fontName + " " + std::to_string(static_cast<int>(std::round(sz)));

    std::string hexCol = "#38bdf8";
    if (st->cfg.colorMode == "fixed") {
        char buf[16];
        g_snprintf(buf, sizeof(buf), "#%06x", static_cast<unsigned int>(st->cfg.fixedColor & 0xFFFFFFU));
        hexCol = buf;
    } else if (st->cfg.colorMode == "harmonize") {
        hexCol = "#e2e8f0";
    }

    const char* sample = (st->cfg.language == "en-US") ?
                                 "Newton's Law : F = m × a — Energy & Waves" :
                                 "Loi de Newton : F = m × a — Mécanique & Optique";

    gchar* escDesc = g_markup_escape_text(fontDesc.c_str(), -1);
    gchar* escSample = g_markup_escape_text(sample, -1);
    gchar* markup = g_strdup_printf("<span font_desc=\"%s\" foreground=\"%s\">%s</span>",
                                    escDesc ? escDesc : "Caveat 23", hexCol.c_str(), escSample ? escSample : sample);
    gtk_label_set_markup(GTK_LABEL(st->previewLabel), markup);
    g_free(markup);
    g_free(escSample);
    g_free(escDesc);

    for (const auto& [name, btn]: st->presetBtns) {
        if (!btn || !GTK_IS_TOGGLE_BUTTON(btn)) {
            continue;
        }
        st->updatingPresets = true;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), name == st->cfg.fontName);
        st->updatingPresets = false;
    }
}

void triggerAsyncAndNotify(MainWindow* mw, Control* ctrl, sersif::service::SmartInkScope scope,
                           const sersif::service::SmartInkConfig& cfg) {
    sersif::service::SmartInkService::beautifyAsync(
            ctrl, scope, cfg, [mw](sersif::service::SmartInkResult res) {
                if (mw && mw->getSelectionBarManager()) {
                    if (res.ok) {
                        mw->getSelectionBarManager()->showToast("✨ " + res.summaryMessage + "  (Ctrl+Z)", false);
                    } else {
                        mw->getSelectionBarManager()->showToast(res.errorMessage, true);
                    }
                }
            });
}

}  // namespace

SersifSelectionBarManager::SersifSelectionBarManager(MainWindow* mainWindow, Control* control):
        mainWindow(mainWindow), control(control) {
    if (this->mainWindow) {
        this->canvasOverlay = this->mainWindow->getSersifCanvasOverlay();
    }
    if (this->canvasOverlay && GTK_IS_OVERLAY(this->canvasOverlay)) {
        this->overlayPosHandlerId = g_signal_connect(this->canvasOverlay, "get-child-position",
                                                     G_CALLBACK(onOverlayGetChildPosition), this);
    }

    // Build reusable auto-hiding toast pill
    this->toastWidget = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(this->toastWidget, "sersif-smartink-toast");
    gtk_widget_set_halign(this->toastWidget, GTK_ALIGN_START);
    gtk_widget_set_valign(this->toastWidget, GTK_ALIGN_START);
    this->toastLabel = gtk_label_new("");
    gtk_box_append(GTK_BOX(this->toastWidget), this->toastLabel);

    if (this->canvasOverlay && GTK_IS_OVERLAY(this->canvasOverlay)) {
        gtk_overlay_add_overlay(GTK_OVERLAY(this->canvasOverlay), this->toastWidget);
        gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(this->canvasOverlay), this->toastWidget, TRUE);
        gtk_widget_show_all(this->toastWidget);
        gtk_widget_hide(this->toastWidget);
    }
}

SersifSelectionBarManager::~SersifSelectionBarManager() {
    if (this->toastTimerId != 0) {
        g_source_remove(this->toastTimerId);
        this->toastTimerId = 0;
    }
    if (this->canvasOverlay && GTK_IS_WIDGET(this->canvasOverlay)) {
        if (this->overlayPosHandlerId != 0) {
            g_signal_handler_disconnect(this->canvasOverlay, this->overlayPosHandlerId);
            this->overlayPosHandlerId = 0;
        }
        if (this->barWidget && GTK_IS_WIDGET(this->barWidget)) {
            gtk_container_remove(GTK_CONTAINER(this->canvasOverlay), this->barWidget);
        }
        if (this->toastWidget && GTK_IS_WIDGET(this->toastWidget)) {
            gtk_container_remove(GTK_CONTAINER(this->canvasOverlay), this->toastWidget);
        }
    }
    this->barWidget = nullptr;
    this->toastWidget = nullptr;
}

void SersifSelectionBarManager::registerAction(const SersifSelectionActionSpec& spec) {
    for (auto& existing: this->actions) {
        if (existing.id == spec.id) {
            existing = spec;
            rebuildBar();
            return;
        }
    }
    this->actions.push_back(spec);
    rebuildBar();
}

void SersifSelectionBarManager::unregisterActionsForPlugin(Plugin* plugin) {
    this->actions.erase(std::remove_if(this->actions.begin(), this->actions.end(),
                                       [plugin](const auto& a) { return a.plugin == plugin; }),
                        this->actions.end());
    rebuildBar();
}

void SersifSelectionBarManager::clearActions() {
    this->actions.clear();
    rebuildBar();
}

void SersifSelectionBarManager::setSelectionActive(bool hasStrokesSelected) {
    if (this->selectionActive == hasStrokesSelected) {
        return;
    }
    this->selectionActive = hasStrokesSelected;
    if (!this->barWidget || !GTK_IS_WIDGET(this->barWidget)) {
        return;
    }
    if (this->selectionActive && !this->actions.empty()) {
        gtk_widget_show_all(this->barWidget);
        if (this->canvasOverlay) {
            gtk_widget_queue_allocate(this->canvasOverlay);
        }
    } else {
        gtk_widget_hide(this->barWidget);
    }
}

void SersifSelectionBarManager::showToast(const std::string& message, bool isError) {
    if (!this->toastWidget || !this->toastLabel || !GTK_IS_WIDGET(this->toastWidget)) {
        return;
    }
    if (this->toastTimerId != 0) {
        g_source_remove(this->toastTimerId);
        this->toastTimerId = 0;
    }
    gtk_label_set_text(GTK_LABEL(this->toastLabel), message.c_str());
    gtk_widget_remove_css_class(this->toastWidget, "sersif-smartink-toast-err");
    if (isError) {
        gtk_widget_add_css_class(this->toastWidget, "sersif-smartink-toast-err");
    }
    gtk_widget_show_all(this->toastWidget);
    if (this->canvasOverlay) {
        gtk_widget_queue_resize(this->canvasOverlay);
    }

    this->toastTimerId = g_timeout_add(3600,
                                       +[](gpointer data) -> gboolean {
                                           auto* self = static_cast<SersifSelectionBarManager*>(data);
                                           if (self) {
                                               self->toastTimerId = 0;
                                               if (self->toastWidget && GTK_IS_WIDGET(self->toastWidget)) {
                                                   gtk_widget_hide(self->toastWidget);
                                               }
                                           }
                                           return G_SOURCE_REMOVE;
                                       },
                                       this);
}

void SersifSelectionBarManager::rebuildBar() {
    if (!this->canvasOverlay && this->mainWindow) {
        this->canvasOverlay = this->mainWindow->getSersifCanvasOverlay();
    }
    if (!this->canvasOverlay || !GTK_IS_OVERLAY(this->canvasOverlay)) {
        return;
    }
    if (this->barWidget && GTK_IS_WIDGET(this->barWidget)) {
        gtk_container_remove(GTK_CONTAINER(this->canvasOverlay), this->barWidget);
        this->barWidget = nullptr;
    }
    if (this->actions.empty()) {
        return;
    }

    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(box, "sersif-selection-plugin-bar");
    gtk_widget_set_halign(box, GTK_ALIGN_START);
    gtk_widget_set_valign(box, GTK_ALIGN_START);

    for (const auto& act: this->actions) {
        Plugin* pl = act.plugin;
        std::string cbName = act.callback;
        GtkWidget* btn = gtk_button_new_with_label(act.label.c_str());
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_add_css_class(btn, "sersif-sel-pill-primary");
        connectBtnClick(btn, [pl, cbName]() {
            if (pl && !cbName.empty()) {
                pl->callFunction(cbName);
            }
        });
        gtk_box_append(GTK_BOX(box), btn);

        if (!act.secondaryLabel.empty() && !act.secondaryCallback.empty()) {
            std::string cb2 = act.secondaryCallback;
            GtkWidget* btn2 = gtk_button_new_with_label(act.secondaryLabel.c_str());
            gtk_widget_set_can_focus(btn2, FALSE);
            gtk_widget_add_css_class(btn2, "sersif-sel-pill-btn");
            connectBtnClick(btn2, [pl, cb2]() {
                if (pl && !cb2.empty()) {
                    pl->callFunction(cb2);
                }
            });
            gtk_box_append(GTK_BOX(box), btn2);
        }
    }

    // Always include quick Page & Config triggers cleanly when selection bar is shown
    MainWindow* mw = this->mainWindow;
    Control* ctrl = this->control;
    GtkWidget* pageBtn = gtk_button_new_with_label("📄 Page");
    gtk_widget_set_can_focus(pageBtn, FALSE);
    gtk_widget_add_css_class(pageBtn, "sersif-sel-pill-btn");
    gtk_widget_set_tooltip_text(pageBtn, "Convertir toute la page actuelle");
    connectBtnClick(pageBtn, [mw, ctrl]() {
        triggerAsyncAndNotify(mw, ctrl, sersif::service::SmartInkScope::CurrentPage,
                              sersif::service::SmartInkService::loadConfig());
    });
    gtk_box_append(GTK_BOX(box), pageBtn);

    GtkWidget* cfgBtn = gtk_button_new_with_label("⚙");
    gtk_widget_set_can_focus(cfgBtn, FALSE);
    gtk_widget_add_css_class(cfgBtn, "sersif-sel-pill-btn");
    gtk_widget_set_tooltip_text(cfgBtn, "Configurer Plume Intelligente & Police manuscrite");
    connectBtnClick(cfgBtn, [mw, ctrl]() { showSersifSmartInkConfigDialog(mw, ctrl); });
    gtk_box_append(GTK_BOX(box), cfgBtn);

    this->barWidget = box;
    gtk_overlay_add_overlay(GTK_OVERLAY(this->canvasOverlay), box);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(this->canvasOverlay), box, FALSE);
    if (this->selectionActive) {
        gtk_widget_show_all(box);
    } else {
        gtk_widget_hide(box);
    }
}

gboolean SersifSelectionBarManager::onOverlayGetChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                                              gpointer userData) {
    auto* self = static_cast<SersifSelectionBarManager*>(userData);
    if (!self || !overlay || !child || !alloc) {
        return FALSE;
    }
    if (child != self->barWidget && child != self->toastWidget) {
        return FALSE;
    }

    int ovW = std::max(400, gtk_widget_get_allocated_width(GTK_WIDGET(overlay)));
    GtkRequisition minReq{}, natReq{};
    gtk_widget_get_preferred_size(child, &minReq, &natReq);
    int w = std::max(120, natReq.width);
    int h = std::max(28, natReq.height);

    alloc->x = std::max(12, (ovW - w) / 2);
    alloc->y = (child == self->toastWidget) ? 56 : 14;
    alloc->width = w;
    alloc->height = h;
    return TRUE;
}

void showSersifSmartInkConfigDialog(MainWindow* mainWindow, Control* control) {
    auto st = std::make_shared<ConfigUiState>();
    st->mainWindow = mainWindow;
    st->control = control;
    st->cfg = sersif::service::SmartInkService::loadConfig();

    GtkWindow* parent = mainWindow ? GTK_WINDOW(mainWindow->getWindow()) : nullptr;
    GtkWidget* dlg = gtk_dialog_new_with_buttons("Plume Intelligente — Configuration & Polices Manuscrites",
                                                 parent, GTK_DIALOG_MODAL, nullptr, nullptr);
    st->dialog = dlg;
    gtk_window_set_default_size(GTK_WINDOW(dlg), 660, 560);
    gtk_widget_add_css_class(dlg, "sersif-smartink-dialog");

    GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_box_set_spacing(GTK_BOX(content), 14);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);
    gtk_widget_set_margin_top(content, 16);
    gtk_widget_set_margin_bottom(content, 16);

    // 1. Live Chalkboard Preview Card
    GtkWidget* prevFrame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(prevFrame, "sersif-smartink-preview-box");
    GtkWidget* prevCap = gtk_label_new("APERÇU EN DIRECT SUR LE TABLEAU");
    gtk_widget_add_css_class(prevCap, "sersif-ext-detail-sub");
    gtk_widget_set_halign(prevCap, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(prevFrame), prevCap);

    st->previewLabel = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(st->previewLabel), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(st->previewLabel), TRUE);
    gtk_box_append(GTK_BOX(prevFrame), st->previewLabel);
    gtk_box_append(GTK_BOX(content), prevFrame);

    // 2. Handwriting Font Presets ("bhal khat lyad tamamam")
    GtkWidget* fontTitle = gtk_label_new("Police manuscrite (écritures réalistes à la main)");
    gtk_widget_add_css_class(fontTitle, "sersif-smartink-sec-title");
    gtk_widget_set_halign(fontTitle, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), fontTitle);

    GtkWidget* presetRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const std::array<std::pair<const char*, const char*>, 4> presets = {{
            {"Caveat", "Caveat (Style feutre)"},
            {"Patrick Hand", "Patrick Hand (Cahier)"},
            {"Kalam", "Kalam (Stylo bille)"},
            {"Indie Flower", "Indie Flower (Tableau)"},
    }};

    for (const auto& [family, label]: presets) {
        GtkWidget* tbtn = gtk_toggle_button_new();
        gtk_widget_set_can_focus(tbtn, FALSE);
        gtk_widget_add_css_class(tbtn, "sersif-smartink-font-chip");
        GtkWidget* chipLbl = gtk_label_new("");
        std::string chipFont = std::string(family) + " 16";
        gchar* escFam = g_markup_escape_text(chipFont.c_str(), -1);
        gchar* escTxt = g_markup_escape_text(label, -1);
        gchar* mk = g_strdup_printf("<span font_desc=\"%s\">%s</span>", escFam, escTxt);
        gtk_label_set_markup(GTK_LABEL(chipLbl), mk);
        g_free(mk);
        g_free(escTxt);
        g_free(escFam);
        gtk_container_add(GTK_CONTAINER(tbtn), chipLbl);

        std::string famStr = family;
        connectSignal0(tbtn, "toggled", [st, famStr, tbtn]() {
            if (st->updatingPresets) {
                return;
            }
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tbtn))) {
                st->cfg.fontName = famStr;
                // Sync combo box if present
                if (st->fontCombo && GTK_IS_COMBO_BOX_TEXT(st->fontCombo)) {
                    gtk_combo_box_set_active_id(GTK_COMBO_BOX(st->fontCombo), famStr.c_str());
                }
                updateLivePreview(st.get());
            } else if (st->cfg.fontName == famStr) {
                st->updatingPresets = true;
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tbtn), TRUE);
                st->updatingPresets = false;
            }
        });
        st->presetBtns.push_back({famStr, tbtn});
        gtk_box_append(GTK_BOX(presetRow), tbtn);
    }
    gtk_box_append(GTK_BOX(content), presetRow);

    // Other system fonts dropdown
    GtkWidget* sysRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* sysLbl = gtk_label_new("Autre police système :");
    gtk_box_append(GTK_BOX(sysRow), sysLbl);

    st->fontCombo = gtk_combo_box_text_new();
    gtk_widget_set_hexpand(st->fontCombo, TRUE);
    for (const auto& rec: sersif::service::SmartInkService::getRecommendedHandwritingFonts()) {
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->fontCombo), rec.c_str(), rec.c_str());
    }
    PangoFontMap* fontMap = pango_cairo_font_map_get_default();
    if (fontMap) {
        PangoFontFamily** families = nullptr;
        int nFam = 0;
        pango_font_map_list_families(fontMap, &families, &nFam);
        std::vector<std::string> names;
        names.reserve(static_cast<size_t>(std::max(0, nFam)));
        for (int i = 0; i < nFam; ++i) {
            if (const char* nm = pango_font_family_get_name(families[i])) {
                if (nm != std::string("Caveat") && nm != std::string("Patrick Hand") && nm != std::string("Kalam") &&
                    nm != std::string("Indie Flower")) {
                    names.emplace_back(nm);
                }
            }
        }
        g_free(families);
        std::sort(names.begin(), names.end());
        for (const auto& nm: names) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->fontCombo), nm.c_str(), nm.c_str());
        }
    }
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(st->fontCombo), st->cfg.fontName.c_str());
    connectSignal0(st->fontCombo, "changed", [st]() {
        gchar* act = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(st->fontCombo));
        if (act && *act) {
            st->cfg.fontName = act;
            updateLivePreview(st.get());
        }
        g_free(act);
    });
    gtk_box_append(GTK_BOX(sysRow), st->fontCombo);
    gtk_box_append(GTK_BOX(content), sysRow);

    // 3. Size & Color Harmony Grid
    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    // Row 0: Size
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Taille du texte :"), 0, 0, 1, 1);
    GtkWidget* sizeBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    st->autoSizeCheck = gtk_check_button_new_with_label("Auto (selon l'écriture)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->autoSizeCheck), st->cfg.fontSize <= 1.0);
    st->sizeScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 12.0, 44.0, 1.0);
    gtk_widget_set_hexpand(st->sizeScale, TRUE);
    gtk_range_set_value(GTK_RANGE(st->sizeScale), st->cfg.fontSize > 1.0 ? st->cfg.fontSize : 20.0);
    gtk_widget_set_sensitive(st->sizeScale, st->cfg.fontSize > 1.0);

    connectSignal0(st->autoSizeCheck, "toggled", [st]() {
        bool isAuto = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->autoSizeCheck)) != FALSE;
        gtk_widget_set_sensitive(st->sizeScale, !isAuto);
        st->cfg.fontSize = isAuto ? 0.0 : gtk_range_get_value(GTK_RANGE(st->sizeScale));
        updateLivePreview(st.get());
    });
    connectSignal0(st->sizeScale, "value-changed", [st]() {
        if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->autoSizeCheck))) {
            st->cfg.fontSize = gtk_range_get_value(GTK_RANGE(st->sizeScale));
            updateLivePreview(st.get());
        }
    });
    gtk_box_append(GTK_BOX(sizeBox), st->autoSizeCheck);
    gtk_box_append(GTK_BOX(sizeBox), st->sizeScale);
    gtk_grid_attach(GTK_GRID(grid), sizeBox, 1, 0, 1, 1);

    // Row 1: Colors
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Harmonie des couleurs :"), 0, 1, 1, 1);
    GtkWidget* colBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    st->colorModeCombo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->colorModeCombo), "preserve", "Conserver mes couleurs d'origine");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->colorModeCombo), "harmonize", "Harmoniser automatiquement");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->colorModeCombo), "fixed", "Couleur fixe personnalisée");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(st->colorModeCombo), st->cfg.colorMode.c_str());

    GdkRGBA rgba{};
    rgba.red = static_cast<double>((st->cfg.fixedColor >> 16) & 0xFFU) / 255.0;
    rgba.green = static_cast<double>((st->cfg.fixedColor >> 8) & 0xFFU) / 255.0;
    rgba.blue = static_cast<double>(st->cfg.fixedColor & 0xFFU) / 255.0;
    rgba.alpha = 1.0;
    st->colorBtn = gtk_color_button_new_with_rgba(&rgba);
    gtk_widget_set_sensitive(st->colorBtn, st->cfg.colorMode == "fixed");

    connectSignal0(st->colorModeCombo, "changed", [st]() {
        if (const char* id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(st->colorModeCombo))) {
            st->cfg.colorMode = id;
            gtk_widget_set_sensitive(st->colorBtn, st->cfg.colorMode == "fixed");
            updateLivePreview(st.get());
        }
    });
    connectSignal0(st->colorBtn, "color-set", [st]() {
        GdkRGBA c{};
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(st->colorBtn), &c);
        uint32_t r = static_cast<uint32_t>(std::round(c.red * 255.0)) & 0xFFU;
        uint32_t g = static_cast<uint32_t>(std::round(c.green * 255.0)) & 0xFFU;
        uint32_t b = static_cast<uint32_t>(std::round(c.blue * 255.0)) & 0xFFU;
        st->cfg.fixedColor = (r << 16) | (g << 8) | b;
        updateLivePreview(st.get());
    });
    gtk_box_append(GTK_BOX(colBox), st->colorModeCombo);
    gtk_box_append(GTK_BOX(colBox), st->colorBtn);
    gtk_grid_attach(GTK_GRID(grid), colBox, 1, 1, 1, 1);

    // Row 2: Language
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Langue de reconnaissance :"), 0, 2, 1, 1);
    st->langCombo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->langCombo), "fr-FR", "Français (fr-FR)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->langCombo), "en-US", "English (en-US)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->langCombo), "auto", "Auto (FR / EN)");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(st->langCombo), st->cfg.language.c_str());
    connectSignal0(st->langCombo, "changed", [st]() {
        if (const char* id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(st->langCombo))) {
            st->cfg.language = id;
            updateLivePreview(st.get());
        }
    });
    gtk_grid_attach(GTK_GRID(grid), st->langCombo, 1, 2, 1, 1);

    // Row 3: AI Vision Engine
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Moteur de lecture IA :"), 0, 3, 1, 1);
    st->engineCombo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->engineCombo), "gemini",
                              "Gemini Vision (Recommandé — Maths, Chiffres & Français)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->engineCombo), "ollama",
                              "Ollama Local (Gratuit 100% hors-ligne sur votre PC)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->engineCombo), "openai",
                              "API Compatible OpenAI (OpenAI / Groq / OpenRouter)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(st->engineCombo), "offline",
                              "Windows Ink Hors-ligne (Basique, sans maths avancées)");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(st->engineCombo), st->cfg.engineMode.c_str());
    gtk_grid_attach(GTK_GRID(grid), st->engineCombo, 1, 3, 1, 1);

    // Row 4: Model & Endpoint
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Modèle & Endpoint :"), 0, 4, 1, 1);
    GtkWidget* modBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    st->modelEntry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(st->modelEntry), "gemini-2.5-flash");
    gtk_entry_set_text(GTK_ENTRY(st->modelEntry), st->cfg.modelName.c_str());
    gtk_widget_set_size_request(st->modelEntry, 175, -1);

    st->endpointEntry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(st->endpointEntry), "Endpoint par défaut (optionnel)");
    gtk_entry_set_text(GTK_ENTRY(st->endpointEntry), st->cfg.apiEndpoint.c_str());
    gtk_widget_set_hexpand(st->endpointEntry, TRUE);
    gtk_box_append(GTK_BOX(modBox), st->modelEntry);
    gtk_box_append(GTK_BOX(modBox), st->endpointEntry);
    gtk_grid_attach(GTK_GRID(grid), modBox, 1, 4, 1, 1);

    // Row 5: API Key
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Clé API (Gemini / OpenAI) :"), 0, 5, 1, 1);
    st->keyEntry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(st->keyEntry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(st->keyEntry),
                                   "Collez votre clé API ici (ou variable GEMINI_API_KEY)");
    gtk_entry_set_text(GTK_ENTRY(st->keyEntry), st->cfg.apiKey.c_str());
    gtk_widget_set_hexpand(st->keyEntry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), st->keyEntry, 1, 5, 1, 1);

    auto syncEngineWidgets = [st]() {
        bool isOff = (st->cfg.engineMode == "offline");
        bool needsKey = (st->cfg.engineMode == "gemini" || st->cfg.engineMode == "openai");
        gtk_widget_set_sensitive(st->modelEntry, !isOff);
        gtk_widget_set_sensitive(st->endpointEntry, !isOff);
        gtk_widget_set_sensitive(st->keyEntry, needsKey);
    };
    syncEngineWidgets();

    connectSignal0(st->engineCombo, "changed", [st, syncEngineWidgets]() {
        if (const char* id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(st->engineCombo))) {
            st->cfg.engineMode = id;
            if (st->cfg.engineMode == "gemini") {
                gtk_entry_set_text(GTK_ENTRY(st->modelEntry), "gemini-2.5-flash");
                gtk_entry_set_text(GTK_ENTRY(st->endpointEntry), "");
            } else if (st->cfg.engineMode == "ollama") {
                gtk_entry_set_text(GTK_ENTRY(st->modelEntry), "qwen2.5vl:7b");
                gtk_entry_set_text(GTK_ENTRY(st->endpointEntry), "http://localhost:11434/api/chat");
            } else if (st->cfg.engineMode == "openai") {
                gtk_entry_set_text(GTK_ENTRY(st->modelEntry), "gpt-4o-mini");
                gtk_entry_set_text(GTK_ENTRY(st->endpointEntry), "https://api.openai.com/v1/chat/completions");
            }
            syncEngineWidgets();
        }
    });
    gtk_box_append(GTK_BOX(content), grid);

    // 4. Smart Intelligence Toggles
    st->spellCheck = gtk_check_button_new_with_label("Corriger automatiquement les fautes d'orthographe et accents");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->spellCheck), st->cfg.fixSpelling);
    st->shapeCheck = gtk_check_button_new_with_label("Redresser les formes géométriques (cercles, rectangles, triangles, droites)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->shapeCheck), st->cfg.beautifyShapes);
    st->alignCheck = gtk_check_button_new_with_label("Aligner proprement les lignes et paragraphes");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->alignCheck), st->cfg.alignLines);

    connectSignal0(st->spellCheck, "toggled", [st]() {
        st->cfg.fixSpelling = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->spellCheck)) != FALSE;
    });
    connectSignal0(st->shapeCheck, "toggled", [st]() {
        st->cfg.beautifyShapes = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->shapeCheck)) != FALSE;
    });
    connectSignal0(st->alignCheck, "toggled", [st]() {
        st->cfg.alignLines = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->alignCheck)) != FALSE;
    });

    gtk_box_append(GTK_BOX(content), st->spellCheck);
    gtk_box_append(GTK_BOX(content), st->shapeCheck);
    gtk_box_append(GTK_BOX(content), st->alignCheck);

    // 5. Action Buttons Row
    GtkWidget* actRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(actRow, 8);

    GtkWidget* selBtn = gtk_button_new_with_label("✨ Sélection");
    GtkWidget* pageBtn = gtk_button_new_with_label("📄 Cette page");
    GtkWidget* allBtn = gtk_button_new_with_label("📚 Toutes les pages");
    GtkWidget* saveBtn = gtk_button_new_with_label("💾 Enregistrer");
    gtk_widget_add_css_class(selBtn, "sersif-ext-back-btn");
    gtk_widget_add_css_class(pageBtn, "sersif-ext-back-btn");
    gtk_widget_add_css_class(allBtn, "sersif-ext-back-btn");
    gtk_widget_add_css_class(saveBtn, "sersif-ext-install-btn");
    gtk_widget_set_hexpand(saveBtn, TRUE);
    gtk_widget_set_halign(saveBtn, GTK_ALIGN_END);

    auto syncEntriesToCfg = [st]() {
        st->cfg.modelName = gtk_entry_get_text(GTK_ENTRY(st->modelEntry));
        st->cfg.apiEndpoint = gtk_entry_get_text(GTK_ENTRY(st->endpointEntry));
        st->cfg.apiKey = gtk_entry_get_text(GTK_ENTRY(st->keyEntry));
    };

    auto runAndClose = [st, syncEntriesToCfg](sersif::service::SmartInkScope scope) {
        syncEntriesToCfg();
        sersif::service::SmartInkService::saveConfig(st->cfg);
        MainWindow* mw = st->mainWindow;
        Control* ctrl = st->control;
        auto cfgCopy = st->cfg;
        gtk_dialog_response(GTK_DIALOG(st->dialog), GTK_RESPONSE_OK);
        triggerAsyncAndNotify(mw, ctrl, scope, cfgCopy);
    };

    connectBtnClick(selBtn, [runAndClose]() { runAndClose(sersif::service::SmartInkScope::Selection); });
    connectBtnClick(pageBtn, [runAndClose]() { runAndClose(sersif::service::SmartInkScope::CurrentPage); });
    connectBtnClick(allBtn, [runAndClose]() { runAndClose(sersif::service::SmartInkScope::AllPages); });
    connectBtnClick(saveBtn, [st, syncEntriesToCfg]() {
        syncEntriesToCfg();
        sersif::service::SmartInkService::saveConfig(st->cfg);
        if (st->mainWindow && st->mainWindow->getSelectionBarManager()) {
            st->mainWindow->getSelectionBarManager()->showToast("⚙ Préférences « Plume Intelligente » enregistrées.");
        }
        gtk_dialog_response(GTK_DIALOG(st->dialog), GTK_RESPONSE_OK);
    });

    gtk_box_append(GTK_BOX(actRow), selBtn);
    gtk_box_append(GTK_BOX(actRow), pageBtn);
    gtk_box_append(GTK_BOX(actRow), allBtn);
    gtk_box_append(GTK_BOX(actRow), saveBtn);
    gtk_box_append(GTK_BOX(content), actRow);

    updateLivePreview(st.get());
    gtk_widget_show_all(dlg);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

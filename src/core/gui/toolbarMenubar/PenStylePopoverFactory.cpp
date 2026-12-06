#include "PenStylePopoverFactory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "control/settings/Settings.h"
#include "control/tools/StrokeStabilizerEnum.h"
#include "enums/Action.enum.h"
#include "util/GtkUtil.h"
#include "util/gtk4_helper.h"

namespace {
struct WritingPreset {
    const char* title;
    const char* subtitle;
    StrokeStabilizer::AveragingMethod avg;
    StrokeStabilizer::Preprocessor prep;
    double sigma;
    double deadzone;
    size_t bufferSize;
    double drag;
    double mass;
    int smoothnessPct;
    bool pressure;
};

constexpr std::array<WritingPreset, 4> WRITING_PRESETS = {{
        {"Direct (Brut)", "0% latence • Suivi 1:1 instantané", StrokeStabilizer::AveragingMethod::NONE,
         StrokeStabilizer::Preprocessor::NONE, 0.30, 0.60, 2, 0.25, 2.5, 0, true},
        {"Écriture Douce ★", "Zéro lag (<4ms) • Lissage léger", StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN,
         StrokeStabilizer::Preprocessor::NONE, 0.65, 0.80, 3, 0.30, 3.2, 22, true},
        {"Calligraphie", "Plume souple • Courbes veloutées", StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN,
         StrokeStabilizer::Preprocessor::INERTIA, 1.80, 1.00, 7, 0.42, 4.0, 68, true},
        {"Maths & Schémas", "Traits nets • Réactivité immédiate", StrokeStabilizer::AveragingMethod::ARITHMETIC,
         StrokeStabilizer::Preprocessor::NONE, 0.55, 0.70, 2, 0.28, 3.0, 16, true},
}};

int detectActivePreset(const Settings* s) {
    if (!s) {
        return 1;
    }
    const auto avg = s->getStabilizerAveragingMethod();
    const auto prep = s->getStabilizerPreprocessor();
    if (avg == StrokeStabilizer::AveragingMethod::NONE && prep == StrokeStabilizer::Preprocessor::NONE) {
        return 0;
    }
    if (avg == StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN && prep == StrokeStabilizer::Preprocessor::INERTIA) {
        return 2;
    }
    if (avg == StrokeStabilizer::AveragingMethod::ARITHMETIC) {
        return 3;
    }
    return 1;
}

int computeSmoothnessPct(const Settings* s) {
    if (!s) {
        return 22;
    }
    if (s->getStabilizerAveragingMethod() == StrokeStabilizer::AveragingMethod::NONE &&
        s->getStabilizerPreprocessor() == StrokeStabilizer::Preprocessor::NONE) {
        return 0;
    }
    double norm = (s->getStabilizerSigma() - 0.30) / 2.20;
    return std::clamp(static_cast<int>(std::lround(norm * 100.0)), 8, 100);
}

void applySmoothnessValue(Settings* s, int pct) {
    if (!s) {
        return;
    }
    if (pct <= 4) {
        s->setStabilizerAveragingMethod(StrokeStabilizer::AveragingMethod::NONE);
        s->setStabilizerPreprocessor(StrokeStabilizer::Preprocessor::NONE);
        return;
    }
    const double t = static_cast<double>(pct) / 100.0;
    if (s->getStabilizerAveragingMethod() == StrokeStabilizer::AveragingMethod::NONE) {
        s->setStabilizerAveragingMethod(StrokeStabilizer::AveragingMethod::VELOCITY_GAUSSIAN);
    }
    if (s->getStabilizerPreprocessor() == StrokeStabilizer::Preprocessor::DEADZONE) {
        s->setStabilizerPreprocessor(StrokeStabilizer::Preprocessor::NONE);
    }
    s->setStabilizerSigma(0.30 + t * 2.20);
    s->setStabilizerDeadzoneRadius(0.70);
    s->setStabilizerBuffersize(static_cast<size_t>(std::max<long>(2, std::lround(2.0 + t * 8.0))));
    s->setStabilizerDrag(0.26 + t * 0.24);
    s->setStabilizerMass(2.8 + t * 2.0);
    s->setStabilizerCuspDetection(true);
    s->setStabilizerFinalizeStroke(true);
}
}  // namespace

PenStylePopoverFactory::PenStylePopoverFactory(Settings* settings,
                                               std::vector<StylePopoverFactory::Entry> lineStyleEntries):
        settings(settings), lineStyleEntries(std::move(lineStyleEntries)) {}

GtkWidget* PenStylePopoverFactory::createPopover() const {
    GtkWidget* popover = gtk_popover_new();
    gtk_widget_set_name(popover, "sersifPenPopover");

    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(root, "sersif-pop-root");
    gtk_widget_set_size_request(root, 286, -1);
    gtk_popover_set_child(GTK_POPOVER(popover), root);

    // 1. Type de trait (compact horizontal segmented bar)
    GtkWidget* lineTitle = gtk_label_new("Type de trait");
    gtk_widget_set_halign(lineTitle, GTK_ALIGN_START);
    gtk_widget_add_css_class(lineTitle, "sersif-pop-section");
    gtk_box_append(GTK_BOX(root), lineTitle);

    GtkWidget* lineRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkRadioButton* group = nullptr;
    const char* actionName = Action_toString(Action::TOOL_PEN_LINE_STYLE);
    for (const auto& e: lineStyleEntries) {
        GtkWidget* btn = gtk_radio_button_new_from_widget(group);
        group = GTK_RADIO_BUTTON(btn);
        gtk_widget_add_css_class(btn, "sersif-pen-line-pill");
        gtk_widget_set_tooltip_text(btn, e.name.c_str());
        xoj::util::gtk::setRadioButtonActionName(GTK_RADIO_BUTTON(btn), "win", actionName);
        gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), e.target.get());
        if (!e.icon.empty()) {
            gtk_button_set_child(GTK_BUTTON(btn),
                                 gtk_image_new_from_icon_name(e.icon.c_str(), GTK_ICON_SIZE_MENU));
        } else {
            gtk_button_set_label(GTK_BUTTON(btn), e.name.c_str());
        }
        g_signal_connect_object(btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer pop) {
                                    gtk_popover_popdown(GTK_POPOVER(pop));
                                }),
                                popover, GConnectFlags(0));
        gtk_box_append(GTK_BOX(lineRow), btn);
    }
    gtk_box_append(GTK_BOX(root), lineRow);

    gtk_box_append(GTK_BOX(root), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    // 2. Confort d'écriture & Lissage (Handwriting Studio Presets)
    GtkWidget* comfortTitle = gtk_label_new("Confort d'écriture (Stylet)");
    gtk_widget_set_halign(comfortTitle, GTK_ALIGN_START);
    gtk_widget_add_css_class(comfortTitle, "sersif-pop-section");
    gtk_box_append(GTK_BOX(root), comfortTitle);

    GtkWidget* slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 5.0);
    gtk_scale_set_draw_value(GTK_SCALE(slider), false);
    gtk_widget_set_hexpand(slider, true);
    gtk_range_set_value(GTK_RANGE(slider), computeSmoothnessPct(settings));

    GtkWidget* smoothValueLbl =
            gtk_label_new((std::to_string(computeSmoothnessPct(settings)) + "%").c_str());
    gtk_widget_add_css_class(smoothValueLbl, "sersif-pop-badge");

    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 5);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), true);

    const int activePreset = detectActivePreset(settings);
    GtkRadioButton* presetGroup = nullptr;
    struct PresetState {
        Settings* settings;
        GtkWidget* slider;
        GtkWidget* valLbl;
        int idx;
        bool* updating;
    };
    auto* updatingFlag = new bool(false);
    g_object_set_data_full(G_OBJECT(popover), "sersif-pen-updating", updatingFlag,
                           +[](gpointer p) { delete static_cast<bool*>(p); });

    for (int i = 0; i < static_cast<int>(WRITING_PRESETS.size()); ++i) {
        const auto& preset = WRITING_PRESETS[static_cast<size_t>(i)];
        GtkWidget* pbtn = gtk_radio_button_new_from_widget(presetGroup);
        presetGroup = GTK_RADIO_BUTTON(pbtn);
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(pbtn), false);
        gtk_widget_add_css_class(pbtn, "sersif-pop-special-pill");
        gtk_widget_set_tooltip_text(pbtn, preset.subtitle);

        GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        GtkWidget* tLbl = gtk_label_new(preset.title);
        gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
        gtk_widget_add_css_class(tLbl, "sersif-pop-inline-lbl");
        GtkWidget* sLbl = gtk_label_new(preset.subtitle);
        gtk_widget_set_halign(sLbl, GTK_ALIGN_START);
        gtk_widget_add_css_class(sLbl, "sersif-pen-sub");
        gtk_box_append(GTK_BOX(vbox), tLbl);
        gtk_box_append(GTK_BOX(vbox), sLbl);
        gtk_button_set_child(GTK_BUTTON(pbtn), vbox);

        if (i == activePreset) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pbtn), true);
        }

        auto* st = new PresetState{settings, slider, smoothValueLbl, i, updatingFlag};
        g_signal_connect_data(
                pbtn, "toggled",
                G_CALLBACK(+[](GtkToggleButton* b, gpointer data) {
                    if (!gtk_toggle_button_get_active(b)) {
                        return;
                    }
                    auto* st = static_cast<PresetState*>(data);
                    if (!st->settings) {
                        return;
                    }
                    const auto& p = WRITING_PRESETS[static_cast<size_t>(st->idx)];
                    st->settings->setStabilizerAveragingMethod(p.avg);
                    st->settings->setStabilizerPreprocessor(p.prep);
                    st->settings->setStabilizerSigma(p.sigma);
                    st->settings->setStabilizerDeadzoneRadius(p.deadzone);
                    st->settings->setStabilizerBuffersize(p.bufferSize);
                    st->settings->setStabilizerDrag(p.drag);
                    st->settings->setStabilizerMass(p.mass);
                    st->settings->setStabilizerCuspDetection(true);
                    st->settings->setStabilizerFinalizeStroke(true);
                    st->settings->setPressureSensitivity(p.pressure);
                    *(st->updating) = true;
                    gtk_range_set_value(GTK_RANGE(st->slider), p.smoothnessPct);
                    gtk_label_set_text(GTK_LABEL(st->valLbl), (std::to_string(p.smoothnessPct) + "%").c_str());
                    *(st->updating) = false;
                }),
                st, +[](gpointer data, GClosure*) { delete static_cast<PresetState*>(data); }, GConnectFlags(0));

        gtk_grid_attach(GTK_GRID(grid), pbtn, i % 2, i / 2, 1, 1);
    }
    gtk_box_append(GTK_BOX(root), grid);

    // 3. Smoothness intensity slider
    GtkWidget* smoothRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* smoothLbl = gtk_label_new("Lissage du tracé");
    gtk_widget_add_css_class(smoothLbl, "sersif-pop-inline-lbl");
    gtk_widget_set_hexpand(smoothLbl, true);
    gtk_widget_set_halign(smoothLbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(smoothRow), smoothLbl);
    gtk_box_append(GTK_BOX(smoothRow), smoothValueLbl);
    gtk_box_append(GTK_BOX(root), smoothRow);
    gtk_box_append(GTK_BOX(root), slider);

    struct SliderData {
        Settings* settings;
        GtkWidget* valLbl;
        bool* updating;
    };
    auto* sdata = new SliderData{settings, smoothValueLbl, updatingFlag};
    g_signal_connect_data(
            slider, "value-changed",
            G_CALLBACK(+[](GtkRange* r, gpointer data) {
                auto* sd = static_cast<SliderData*>(data);
                int pct = static_cast<int>(std::lround(gtk_range_get_value(r)));
                gtk_label_set_text(GTK_LABEL(sd->valLbl), (std::to_string(pct) + "%").c_str());
                if (*(sd->updating) || !sd->settings) {
                    return;
                }
                applySmoothnessValue(sd->settings, pct);
            }),
            sdata, +[](gpointer data, GClosure*) { delete static_cast<SliderData*>(data); }, GConnectFlags(0));

    // 4. Pressure sensitivity switch
    GtkWidget* pressRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* pressLbl = gtk_label_new("Sensibilité à la pression");
    gtk_widget_add_css_class(pressLbl, "sersif-pop-inline-lbl");
    gtk_widget_set_hexpand(pressLbl, true);
    gtk_widget_set_halign(pressLbl, GTK_ALIGN_START);
    GtkWidget* pressSwitch = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(pressSwitch), settings ? settings->isPressureSensitivity() : TRUE);
    g_signal_connect_data(
            pressSwitch, "notify::active",
            G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer ptr) {
                if (auto* s = static_cast<Settings*>(ptr)) {
                    s->setPressureSensitivity(gtk_switch_get_active(GTK_SWITCH(sw)));
                }
            }),
            settings, nullptr, GConnectFlags(0));
    gtk_box_append(GTK_BOX(pressRow), pressLbl);
    gtk_box_append(GTK_BOX(pressRow), pressSwitch);
    gtk_box_append(GTK_BOX(root), pressRow);

    gtk_widget_show_all(root);
    return popover;
}

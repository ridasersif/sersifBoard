#include "SersifAiPanel.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

#include <gdk-pixbuf/gdk-pixbuf.h>

#include "control/Control.h"
#include "filesystem.h"
#include "gui/GladeSearchpath.h"
#include "util/gtk4_helper.h"

namespace {
GtkWidget* loadHiDpiIcon(GladeSearchpath* sp, const char* fileName, int px) {
    if (!sp) {
        return nullptr;
    }
    fs::path p = sp->findFile("branding", fileName);
    if (p.empty() || !fs::exists(p)) {
        return nullptr;
    }
    GError* err = nullptr;
    constexpr int SCALE = 2;
    xoj::util::GObjectSPtr<GdkPixbuf> pb(
            gdk_pixbuf_new_from_file_at_scale(p.string().c_str(), px * SCALE, px * SCALE, TRUE, &err),
            xoj::util::adopt);
    if (err) {
        g_error_free(err);
        return nullptr;
    }
    if (!pb) {
        return nullptr;
    }
    if (cairo_surface_t* surf = gdk_cairo_surface_create_from_pixbuf(pb.get(), SCALE, nullptr)) {
        GtkWidget* img = gtk_image_new_from_surface(surf);
        cairo_surface_destroy(surf);
        return img;
    }
    return gtk_image_new_from_pixbuf(pb.get());
}

std::string toLowerCopy(std::string s) {
    for (char& ch: s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}
}  // namespace

SersifAiPanel::SersifAiPanel(Control* control, std::function<void()> onCloseRequested):
        control(control), onCloseRequested(std::move(onCloseRequested)) {
    buildUi();
}

SersifAiPanel::~SersifAiPanel() = default;

GtkWidget* SersifAiPanel::getWidget() const { return rootWidget.get(); }

void SersifAiPanel::focusInput() {
    if (promptEntry) {
        gtk_widget_grab_focus(promptEntry);
    }
}

void SersifAiPanel::switchTab(int idx) {
    const char* names[4] = {"chat", "calcul", "analyse", "generer"};
    if (idx < 0 || idx >= 4 || !modeStack) {
        return;
    }
    gtk_stack_set_visible_child_name(GTK_STACK(modeStack), names[idx]);
    for (int i = 0; i < 4; ++i) {
        if (tabBtns[i]) {
            if (i == idx) {
                gtk_widget_add_css_class(tabBtns[i], "active");
            } else {
                gtk_widget_remove_css_class(tabBtns[i], "active");
            }
        }
    }
}

void SersifAiPanel::resetConversation() {
    if (chatHistoryBox) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(chatHistoryBox));
        for (GList* it = children; it != nullptr; it = it->next) {
            gtk_widget_destroy(GTK_WIDGET(it->data));
        }
        g_list_free(children);
        gtk_widget_hide(chatHistoryBox);
    }
    if (resetChatBtn) {
        gtk_widget_hide(resetChatBtn);
    }
    if (welcomeBox) {
        gtk_widget_show_all(welcomeBox);
    }
    switchTab(0);
}

std::string SersifAiPanel::buildMockReply(const std::string& prompt) const {
    const std::string low = toLowerCopy(prompt);
    if (low.find("calcul") != std::string::npos || low.find("50/3") != std::string::npos) {
        return "Résultat calculé (Aperçu) :\n\n50 / 3 = 16,6667  (16 + 2/3)\n\n"
               "Astuce : En mode connecté Sersif Axiome, SymPy évaluera directement vos formules et intégrales.";
    }
    if (low.find("équat") != std::string::npos || low.find("equat") != std::string::npos ||
        low.find("solve") != std::string::npos) {
        return "Résolution symbolique (Aperçu) :\n\n• Δ = b² - 4ac\n• x₁ = (-b - √Δ) / 2a,  x₂ = (-b + √Δ) / 2a\n\n"
               "Écrivez votre équation sur la page ou saisissez-la ici dans la version connectée.";
    }
    if (low.find("schéma") != std::string::npos || low.find("schema") != std::string::npos ||
        low.find("ressort") != std::string::npos || low.find("pendule") != std::string::npos ||
        low.find("circuit") != std::string::npos) {
        return "Générateur vectoriel (Aperçu) :\n\nSchéma prêt : Pendule / Ressort / Dipôle RLC avec vecteurs P⃗, T⃗ et repère (O, i⃗, j⃗).\n"
               "L'insertion automatique sur la planche sera connectée prochainement.";
    }
    if (low.find("courbe") != std::string::npos || low.find("graph") != std::string::npos ||
        low.find("parabol") != std::string::npos) {
        return "Tracé de courbe (Aperçu) :\n\nf(x) = a·x² + b·x + c\nAsymptotes, tangentes et tableau de variations prêts à être générés sur le tableau.";
    }
    if (low.find("sélection") != std::string::npos || low.find("selection") != std::string::npos ||
        low.find("analy") != std::string::npos || low.find("page") != std::string::npos) {
        return "Analyse de zone (Aperçu) :\n\nSélectionnez une zone manuscrite ou un exercice PDF pour obtenir l'OCR LaTeX, la correction étape par étape et des indices pédagogiques.";
    }
    return "Réponse Aperçu — Sersif AI Assistant :\n\nVotre question « " + prompt +
           " » a bien été reçue.\n\nCe panneau est actuellement en mode maquette UI et sera bientôt relié au moteur Sersif Axiome (Maths, Physique-Chimie & CRMEF).";
}

void SersifAiPanel::appendBubble(bool fromUser, const std::string& header, const std::string& body) {
    if (!chatHistoryBox) {
        return;
    }
    GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(card, fromUser ? "sersif-ai-msg-user" : "sersif-ai-msg-bot");
    gtk_widget_set_halign(card, fromUser ? GTK_ALIGN_END : GTK_ALIGN_FILL);

    GtkWidget* hdr = gtk_label_new(header.c_str());
    gtk_widget_set_halign(hdr, GTK_ALIGN_START);
    gtk_widget_add_css_class(hdr, "sersif-ai-msg-hdr");
    gtk_box_append(GTK_BOX(card), hdr);

    GtkWidget* lbl = gtk_label_new(body.c_str());
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(lbl), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
    gtk_widget_add_css_class(lbl, "sersif-ai-msg-txt");
    gtk_box_append(GTK_BOX(card), lbl);

    gtk_box_append(GTK_BOX(chatHistoryBox), card);
    gtk_widget_show_all(card);
}

void SersifAiPanel::sendUserPrompt(const std::string& promptText) {
    std::string trimmed = promptText;
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) {
        trimmed.erase(trimmed.begin());
    }
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) {
        trimmed.pop_back();
    }
    if (trimmed.empty()) {
        return;
    }

    switchTab(0);
    if (welcomeBox) {
        gtk_widget_hide(welcomeBox);
    }
    if (chatHistoryBox) {
        gtk_widget_show(chatHistoryBox);
    }
    if (resetChatBtn) {
        gtk_widget_show(resetChatBtn);
    }

    appendBubble(true, "Vous", trimmed);
    appendBubble(false, "✨ Sersif AI  •  Aperçu", buildMockReply(trimmed));

    if (promptEntry) {
        gtk_entry_set_text(GTK_ENTRY(promptEntry), "");
    }
    if (chatScroll) {
        GtkAdjustment* adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(chatScroll));
        if (adj) {
            g_idle_add(
                    +[](gpointer adjPtr) -> gboolean {
                        GtkAdjustment* a = GTK_ADJUSTMENT(adjPtr);
                        gtk_adjustment_set_value(a, gtk_adjustment_get_upper(a));
                        return G_SOURCE_REMOVE;
                    },
                    adj);
        }
    }
}

GtkWidget* SersifAiPanel::buildWelcomeSection() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

    // Gradient Welcome Hero Card with glowing avatar mascot
    GtkWidget* hero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(hero, "sersif-ai-hero");

    GtkWidget* avatar = loadHiDpiIcon(control ? control->getGladeSearchPath() : nullptr, "sersif-ai-avatar.png", 56);
    if (!avatar) {
        avatar = gtk_label_new("🤖");
    }
    gtk_widget_set_valign(avatar, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hero), avatar);

    GtkWidget* heroText = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_valign(heroText, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(heroText, TRUE);
    GtkWidget* hiLbl = gtk_label_new("Bonjour ! 👋");
    gtk_widget_set_halign(hiLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(hiLbl, "sersif-ai-hero-title");
    GtkWidget* subLbl = gtk_label_new("Je suis votre assistant intelligent pour les mathématiques et la physique.");
    gtk_widget_set_halign(subLbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(subLbl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(subLbl), 28);
    gtk_label_set_xalign(GTK_LABEL(subLbl), 0.0f);
    gtk_widget_add_css_class(subLbl, "sersif-ai-hero-sub");
    gtk_box_append(GTK_BOX(heroText), hiLbl);
    gtk_box_append(GTK_BOX(heroText), subLbl);
    gtk_box_append(GTK_BOX(hero), heroText);
    gtk_box_append(GTK_BOX(box), hero);

    GtkWidget* listTitle = gtk_label_new("Je peux vous aider à :");
    gtk_widget_set_halign(listTitle, GTK_ALIGN_START);
    gtk_widget_add_css_class(listTitle, "sersif-ai-sec-title");
    gtk_box_append(GTK_BOX(box), listTitle);

    struct CapItem {
        const char* icon;
        const char* label;
        const char* prompt;
    };
    const std::array<CapItem, 6> items = {{
            {"🧮", "Calculer des expressions (ex : 50/3)", "Calculer : 50/3"},
            {"𝑓ₓ", "Résoudre des équations", "Résoudre l'équation : x² - 5x + 6 = 0"},
            {"📖", "Expliquer un concept ou un cours", "Expliquer le théorème d'énergie cinétique"},
            {"🖼", "Analyser une sélection de la page", "Analyser la sélection active de la page"},
            {"📈", "Tracer des courbes et des graphiques", "Tracer la courbe f(x) = x² - 2x"},
            {"📐", "Générer des schémas (ressort, pendule, etc.)", "Générer un schéma de pendule simple"},
    }};

    for (const auto& item: items) {
        GtkWidget* btn = gtk_button_new();
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_add_css_class(btn, "sersif-ai-action-row");

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
        GtkWidget* ico = gtk_label_new(item.icon);
        gtk_widget_set_size_request(ico, 22, -1);
        gtk_widget_add_css_class(ico, "sersif-ai-row-ico");
        GtkWidget* lbl = gtk_label_new(item.label);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(lbl, TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 24);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(lbl, "sersif-ai-row-lbl");
        gtk_box_append(GTK_BOX(row), ico);
        gtk_box_append(GTK_BOX(row), lbl);
        gtk_button_set_child(GTK_BUTTON(btn), row);

        struct PromptCtx {
            SersifAiPanel* self;
            std::string prompt;
        };
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<PromptCtx*>(d);
                    ctx->self->sendUserPrompt(ctx->prompt);
                }),
                new PromptCtx{this, item.prompt},
                +[](gpointer d, GClosure*) { delete static_cast<PromptCtx*>(d); }, GConnectFlags(0));

        gtk_box_append(GTK_BOX(box), btn);
    }

    return box;
}

GtkWidget* SersifAiPanel::buildToolPreviewPage(const char* badge, const char* title, const char* desc,
                                             const char* const* chipLabels, const char* const* chipPrompts, int count) {
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(page, "sersif-ai-mode-card");

    GtkWidget* bLbl = gtk_label_new(badge);
    gtk_widget_set_halign(bLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(bLbl, "sersif-ai-badge");
    gtk_box_append(GTK_BOX(page), bLbl);

    GtkWidget* tLbl = gtk_label_new(title);
    gtk_widget_set_halign(tLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(tLbl, "sersif-ai-hero-title");
    gtk_box_append(GTK_BOX(page), tLbl);

    GtkWidget* dLbl = gtk_label_new(desc);
    gtk_widget_set_halign(dLbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(dLbl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(dLbl), 28);
    gtk_label_set_xalign(GTK_LABEL(dLbl), 0.0f);
    gtk_widget_add_css_class(dLbl, "sersif-ai-hero-sub");
    gtk_box_append(GTK_BOX(page), dLbl);

    for (int i = 0; i < count; ++i) {
        GtkWidget* btn = gtk_button_new_with_label(chipLabels[i]);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_add_css_class(btn, "sersif-ai-action-row");
        struct ChipCtx {
            SersifAiPanel* self;
            std::string prompt;
        };
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<ChipCtx*>(d);
                    ctx->self->sendUserPrompt(ctx->prompt);
                }),
                new ChipCtx{this, chipPrompts[i]},
                +[](gpointer d, GClosure*) { delete static_cast<ChipCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(page), btn);
    }

    return page;
}

void SersifAiPanel::buildUi() {
    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_name(root, "sersifAiPanel");
    gtk_widget_set_size_request(root, 220, -1);
    gtk_widget_set_vexpand(root, TRUE);
    this->rootWidget.reset(root, xoj::util::adopt);

    // 1. Panel Header: Sparkles + Title + New/Reset + Close
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(hdr, "sersif-ai-panel-hdr");
    GtkWidget* hdrIco = gtk_label_new("✨");
    gtk_widget_add_css_class(hdrIco, "sersif-ai-sparkle");
    GtkWidget* hdrTitle = gtk_label_new("Sersif AI Assistant");
    gtk_widget_set_halign(hdrTitle, GTK_ALIGN_START);
    gtk_widget_set_hexpand(hdrTitle, TRUE);
    gtk_widget_add_css_class(hdrTitle, "sersif-ai-panel-title");

    this->resetChatBtn = gtk_button_new_with_label("↺");
    gtk_widget_set_can_focus(this->resetChatBtn, FALSE);
    gtk_widget_set_tooltip_text(this->resetChatBtn, "Nouvelle conversation");
    gtk_widget_add_css_class(this->resetChatBtn, "sersif-ai-close-btn");
    g_signal_connect_swapped(this->resetChatBtn, "clicked",
                             G_CALLBACK(+[](SersifAiPanel* self) { self->resetConversation(); }), this);

    GtkWidget* closeBtn = gtk_button_new_with_label("✕");
    gtk_widget_set_can_focus(closeBtn, FALSE);
    gtk_widget_set_tooltip_text(closeBtn, "Fermer l'assistant IA");
    gtk_widget_add_css_class(closeBtn, "sersif-ai-close-btn");
    g_signal_connect_swapped(
            closeBtn, "clicked", G_CALLBACK(+[](SersifAiPanel* self) {
                if (self->onCloseRequested) {
                    self->onCloseRequested();
                }
            }),
            this);

    gtk_box_append(GTK_BOX(hdr), hdrIco);
    gtk_box_append(GTK_BOX(hdr), hdrTitle);
    gtk_box_append(GTK_BOX(hdr), this->resetChatBtn);
    gtk_box_append(GTK_BOX(hdr), closeBtn);
    gtk_box_append(GTK_BOX(root), hdr);

    // 2. Mode Switcher Tabs: Chat | Calcul | Analyse | Générer
    GtkWidget* tabsRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(tabsRow, "sersif-ai-tabs");
    const char* tabLabels[4] = {"💬 Chat", "🧮 Calcul", "◫ Analyse", "✎ Générer"};
    for (int i = 0; i < 4; ++i) {
        GtkWidget* tb = gtk_button_new_with_label(tabLabels[i]);
        gtk_widget_set_can_focus(tb, FALSE);
        gtk_widget_set_hexpand(tb, TRUE);
        gtk_widget_add_css_class(tb, "sersif-ai-tab-btn");
        if (i == 0) {
            gtk_widget_add_css_class(tb, "active");
        }
        struct TabCtx {
            SersifAiPanel* self;
            int idx;
        };
        g_signal_connect_data(
                tb, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* ctx = static_cast<TabCtx*>(d);
                    ctx->self->switchTab(ctx->idx);
                }),
                new TabCtx{this, i}, +[](gpointer d, GClosure*) { delete static_cast<TabCtx*>(d); }, GConnectFlags(0));
        this->tabBtns[i] = tb;
        gtk_box_append(GTK_BOX(tabsRow), tb);
    }
    gtk_box_append(GTK_BOX(root), tabsRow);

    // 3. Scrollable Content Area (GtkStack for 4 tabs)
    this->modeStack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(this->modeStack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(this->modeStack), 140);
    gtk_widget_set_vexpand(this->modeStack, TRUE);

    this->chatScroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(this->chatScroll, TRUE);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(this->chatScroll), FALSE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->chatScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget* chatBody = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(chatBody, "sersif-ai-body");
    this->welcomeBox = buildWelcomeSection();
    this->chatHistoryBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(chatBody), this->welcomeBox);
    gtk_box_append(GTK_BOX(chatBody), this->chatHistoryBox);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(this->chatScroll), chatBody);
    gtk_stack_add_named(GTK_STACK(this->modeStack), this->chatScroll, "chat");

    const char* calcLabels[3] = {"🧮 Évaluer 50 / 3", "𝑓ₓ Résoudre x² - 5x + 6 = 0", "∫ Intégrer sin²(x) dx"};
    const char* calcPrompts[3] = {"Calculer : 50/3", "Résoudre l'équation : x² - 5x + 6 = 0",
                                  "Calculer l'intégrale de sin²(x)"};
    gtk_stack_add_named(
            GTK_STACK(this->modeStack),
            buildToolPreviewPage("SymPy • Aperçu", "Calculatrice Scientifique IA",
                                 "Saisissez une expression ou testez un exemple pour visualiser le moteur symbolique.",
                                 calcLabels, calcPrompts, 3),
            "calcul");

    const char* anaLabels[3] = {"🖼 Analyser la zone sélectionnée", "📝 Convertir écriture en LaTeX",
                                "✓ Vérifier ma démonstration"};
    const char* anaPrompts[3] = {"Analyser la sélection active de la page",
                                 "Convertir ma sélection manuscrite en LaTeX",
                                 "Vérifier les étapes de ma démonstration"};
    gtk_stack_add_named(
            GTK_STACK(this->modeStack),
            buildToolPreviewPage("Vision • Aperçu", "Analyse & Correction de Page",
                                 "Inspecte les formules et exercices affichés sur le tableau blanc.",
                                 anaLabels, anaPrompts, 3),
            "analyse");

    const char* genLabels[3] = {"🌀 Schéma Ressort Vertical", "⏱ Pendule Simple + Vecteurs",
                                "📈 Parabole & Tangente"};
    const char* genPrompts[3] = {"Générer un schéma de ressort vertical avec forces",
                                 "Générer un schéma de pendule simple",
                                 "Tracer la courbe f(x) = x² - 2x"};
    gtk_stack_add_named(
            GTK_STACK(this->modeStack),
            buildToolPreviewPage("Vecteurs • Aperçu", "Générateur de Schémas & Courbes",
                                 "Crée automatiquement des figures pédagogiques propres de physique et maths.",
                                 genLabels, genPrompts, 3),
            "generer");

    gtk_box_append(GTK_BOX(root), this->modeStack);

    // 4. Bottom Interactive Prompt Composer Card
    GtkWidget* composer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(composer, "sersif-ai-composer");

    this->promptEntry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(this->promptEntry), "Posez votre question...");
    gtk_widget_add_css_class(this->promptEntry, "sersif-ai-entry");
    g_signal_connect_swapped(
            this->promptEntry, "activate",
            G_CALLBACK(+[](SersifAiPanel* self) {
                self->sendUserPrompt(gtk_entry_get_text(GTK_ENTRY(self->promptEntry)));
            }),
            this);
    gtk_box_append(GTK_BOX(composer), this->promptEntry);

    GtkWidget* compTools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    struct MiniBtn {
        const char* label;
        const char* tip;
        const char* prompt;
    };
    const std::array<MiniBtn, 4> miniBtns = {{
            {"+", "Nouvelle conversation", ""},
            {"◫", "Analyser une sélection (Aperçu)", "Analyser la sélection active de la page"},
            {"🖼", "Joindre une capture (Aperçu)", "Analyser une image d'exercice"},
            {"🎙", "Saisie vocale (Aperçu)", "Expliquer la loi de Newton simplement"},
    }};
    for (size_t i = 0; i < miniBtns.size(); ++i) {
        GtkWidget* mb = gtk_button_new_with_label(miniBtns[i].label);
        gtk_widget_set_can_focus(mb, FALSE);
        gtk_widget_set_tooltip_text(mb, miniBtns[i].tip);
        gtk_widget_add_css_class(mb, "sersif-ai-comp-ico");
        if (i == 0) {
            g_signal_connect_swapped(mb, "clicked",
                                     G_CALLBACK(+[](SersifAiPanel* self) { self->resetConversation(); }), this);
        } else {
            struct MiniCtx {
                SersifAiPanel* self;
                std::string text;
            };
            g_signal_connect_data(
                    mb, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer d) {
                        auto* ctx = static_cast<MiniCtx*>(d);
                        if (ctx->self->promptEntry) {
                            gtk_entry_set_text(GTK_ENTRY(ctx->self->promptEntry), ctx->text.c_str());
                            gtk_widget_grab_focus(ctx->self->promptEntry);
                        }
                    }),
                    new MiniCtx{this, miniBtns[i].prompt},
                    +[](gpointer d, GClosure*) { delete static_cast<MiniCtx*>(d); }, GConnectFlags(0));
        }
        gtk_box_append(GTK_BOX(compTools), mb);
    }

    GtkWidget* spc = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spc, TRUE);
    gtk_box_append(GTK_BOX(compTools), spc);

    GtkWidget* sendBtn = gtk_button_new_with_label("➤");
    gtk_widget_set_can_focus(sendBtn, FALSE);
    gtk_widget_set_tooltip_text(sendBtn, "Envoyer");
    gtk_widget_add_css_class(sendBtn, "sersif-ai-send-btn");
    g_signal_connect_swapped(
            sendBtn, "clicked",
            G_CALLBACK(+[](SersifAiPanel* self) {
                if (self->promptEntry) {
                    self->sendUserPrompt(gtk_entry_get_text(GTK_ENTRY(self->promptEntry)));
                }
            }),
            this);
    gtk_box_append(GTK_BOX(compTools), sendBtn);
    gtk_box_append(GTK_BOX(composer), compTools);
    gtk_box_append(GTK_BOX(root), composer);

    gtk_widget_show_all(root);
    gtk_widget_hide(this->chatHistoryBox);
    gtk_widget_hide(this->resetChatBtn);
}

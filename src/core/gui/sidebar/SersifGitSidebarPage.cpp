#include "SersifGitSidebarPage.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <utility>

#include <cairo.h>
#include <gdk/gdkkeysyms.h>
#include <pango/pango.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "model/Document.h"
#include "util/XojMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace {

std::string toUtf8(const fs::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

GtkWidget* makeActionIconBtn(const char* labelText, const char* tooltip, auto&& fn) {
    GtkWidget* b = gtk_button_new_with_label(labelText);
    gtk_widget_add_css_class(b, "sersif-git-ico-btn");
    gtk_widget_set_tooltip_text(b, tooltip);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);

    using FnType = std::decay_t<decltype(fn)>;
    auto* heapFn = new FnType(std::forward<decltype(fn)>(fn));
    g_signal_connect_data(
            b, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
    return b;
}

const char* statusBadgeCssClass(char code) {
    switch (code) {
        case '?':
        case 'A':
            return "sersif-git-st-added";
        case 'D':
            return "sersif-git-st-deleted";
        case 'R':
        case 'C':
            return "sersif-git-st-renamed";
        case 'U':
            return "sersif-git-st-conflict";
        case 'M':
        default:
            return "sersif-git-st-modified";
    }
}

char effectiveStatusChar(const sersif::service::GitFileChange& ch, bool stagedRow) {
    if (ch.isUntracked()) {
        return 'U';
    }
    return stagedRow ? ch.indexStatus : ch.worktreeStatus;
}

std::pair<std::string, std::string> splitFileAndDir(const std::string& relPath) {
    size_t slash = relPath.find_last_of('/');
    if (slash == std::string::npos) {
        return {relPath, ""};
    }
    return {relPath.substr(slash + 1), relPath.substr(0, slash)};
}

struct CommitGraphPaintData {
    int lane = 0;
    std::vector<int> passThroughLanes;
    std::vector<int> mergeFromLanes;
    std::vector<int> branchToLanes;
    bool isHead = false;
};

struct LaneColor {
    double r, g, b;
};

constexpr std::array<LaneColor, 8> kLanePalette{{
        {0.220, 0.741, 0.973},  // Sky blue (#38bdf8)
        {0.753, 0.518, 0.988},  // Purple (#c084fc)
        {0.204, 0.827, 0.600},  // Emerald (#34d399)
        {0.984, 0.749, 0.141},  // Amber (#fbbf24)
        {0.984, 0.443, 0.522},  // Rose (#fb7185)
        {0.376, 0.647, 0.980},  // Blue (#60a5fa)
        {0.957, 0.447, 0.714},  // Pink (#f472b6)
        {0.176, 0.831, 0.749},  // Teal (#2dd4bf)
}};

LaneColor colorForLane(int lane) {
    return kLanePalette[static_cast<size_t>(std::max(0, lane)) % kLanePalette.size()];
}

gboolean drawCommitGraphCell(GtkWidget* widget, cairo_t* cr, gpointer data) {
    const auto* info = static_cast<const CommitGraphPaintData*>(data);
    if (!info) {
        return FALSE;
    }

    GtkAllocation alloc{};
    gtk_widget_get_allocation(widget, &alloc);
    const double h = static_cast<double>(alloc.height);
    const double midY = h * 0.5;
    constexpr double kPadLeft = 8.0;
    constexpr double kPitch = 11.0;

    auto laneX = [](int l) -> double { return kPadLeft + static_cast<double>(l) * kPitch; };

    cairo_set_line_width(cr, 1.75);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    // 1. Pass-through vertical rails
    for (int l: info->passThroughLanes) {
        LaneColor c = colorForLane(l);
        cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.82);
        double x = laneX(l);
        cairo_move_to(cr, x, 0.0);
        cairo_line_to(cr, x, h);
        cairo_stroke(cr);
    }

    const double myX = laneX(info->lane);

    // 2. Incoming merge curves (from top down into this commit node)
    for (int fromLane: info->mergeFromLanes) {
        LaneColor c = colorForLane(fromLane);
        cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.90);
        double x0 = laneX(fromLane);
        cairo_move_to(cr, x0, 0.0);
        cairo_curve_to(cr, x0, midY * 0.55, myX, midY * 0.45, myX, midY);
        cairo_stroke(cr);
    }

    // 3. Incoming primary line from above if this isn't an orphan tip
    if (!info->isHead) {
        LaneColor mc = colorForLane(info->lane);
        cairo_set_source_rgba(cr, mc.r, mc.g, mc.b, 0.92);
        cairo_move_to(cr, myX, 0.0);
        cairo_line_to(cr, myX, midY);
        cairo_stroke(cr);
    }

    // 4. Outgoing branch lines toward parent commits below
    for (int toLane: info->branchToLanes) {
        LaneColor c = colorForLane(toLane == info->lane ? info->lane : toLane);
        cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.92);
        double x1 = laneX(toLane);
        if (toLane == info->lane) {
            cairo_move_to(cr, myX, midY);
            cairo_line_to(cr, myX, h);
        } else {
            cairo_move_to(cr, myX, midY);
            cairo_curve_to(cr, myX, midY + (h - midY) * 0.55, x1, midY + (h - midY) * 0.45, x1, h);
        }
        cairo_stroke(cr);
    }

    // 5. Commit dot
    LaneColor nodeColor = colorForLane(info->lane);
    if (info->isHead) {
        cairo_set_source_rgba(cr, nodeColor.r, nodeColor.g, nodeColor.b, 0.28);
        cairo_arc(cr, myX, midY, 6.0, 0, 2.0 * G_PI);
        cairo_fill(cr);
    }
    cairo_set_source_rgb(cr, nodeColor.r, nodeColor.g, nodeColor.b);
    cairo_arc(cr, myX, midY, info->isHead ? 4.0 : 3.4, 0, 2.0 * G_PI);
    cairo_fill(cr);

    return FALSE;
}

std::vector<std::string> splitRefsList(const std::string& refsRaw) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start < refsRaw.size()) {
        size_t comma = refsRaw.find(',', start);
        std::string item = comma == std::string::npos ? refsRaw.substr(start) : refsRaw.substr(start, comma - start);
        size_t first = item.find_first_not_of(' ');
        size_t last = item.find_last_not_of(' ');
        if (first != std::string::npos) {
            item = item.substr(first, last - first + 1);
            if (!item.empty()) {
                out.push_back(std::move(item));
            }
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
    return out;
}

}  // namespace

SersifGitSidebarPage::SersifGitSidebarPage(Control* control):
        AbstractSidebarPage(control), gitService(std::make_unique<sersif::service::GitService>()) {
    buildUi();
    registerListener(control);

    // Delayed startup warmup: lets the whiteboard paint & become interactive FIRST with zero lag
    this->startupTimerId = g_timeout_add(
            950,
            +[](gpointer data) -> gboolean {
                auto* self = static_cast<SersifGitSidebarPage*>(data);
                self->startupTimerId = 0;
                self->requestBackgroundRefresh();
                return G_SOURCE_REMOVE;
            },
            this);
}

SersifGitSidebarPage::~SersifGitSidebarPage() {
    if (this->startupTimerId != 0) {
        g_source_remove(this->startupTimerId);
        this->startupTimerId = 0;
    }
    if (this->debounceTimerId != 0) {
        g_source_remove(this->debounceTimerId);
        this->debounceTimerId = 0;
    }
    this->gitService.reset();
}

void SersifGitSidebarPage::buildUi() {
    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(this->rootBox, "sersifGitSidebarRoot");
    gtk_widget_add_css_class(this->rootBox, "sersif-vs-sidebar");
    gtk_widget_set_size_request(this->rootBox, 180, -1);

    // Top section titlebar ("Source Control" + Refresh / Pull / Push / Fetch)
    GtkWidget* topTitleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(topTitleRow, "sersif-vs-view-titlebar");

    GtkWidget* topLbl = gtk_label_new("Source Control");
    gtk_widget_set_halign(topLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(topLbl, TRUE);
    gtk_widget_add_css_class(topLbl, "sersif-vs-view-title");
    gtk_box_append(GTK_BOX(topTitleRow), topLbl);

    this->spinnerWidget = gtk_spinner_new();
    gtk_widget_set_no_show_all(this->spinnerWidget, TRUE);
    gtk_widget_hide(this->spinnerWidget);
    gtk_box_append(GTK_BOX(topTitleRow), this->spinnerWidget);

    gtk_box_append(GTK_BOX(topTitleRow),
                   makeActionIconBtn("↻", "Actualiser l'état Git", [this]() { this->requestBackgroundRefresh(); }));
    gtk_box_append(GTK_BOX(topTitleRow), makeActionIconBtn("↓", "Pull (récupérer les changements)", [this]() {
                       if (this->lastSnapshot.repoRoot.empty()) return;
                       this->setBusy(true);
                       this->gitService->pullAsync(this->lastSnapshot.repoRoot, [this](auto res) {
                           this->setBusy(false);
                           this->showStatusBanner(res.ok ? res.summary : (res.summary + ": " + res.output), !res.ok);
                           this->requestBackgroundRefresh();
                       });
                   }));
    gtk_box_append(GTK_BOX(topTitleRow), makeActionIconBtn("↑", "Push (envoyer vers le serveur)", [this]() {
                       if (this->lastSnapshot.repoRoot.empty()) return;
                       this->setBusy(true);
                       this->gitService->pushAsync(this->lastSnapshot.repoRoot, [this](auto res) {
                           this->setBusy(false);
                           this->showStatusBanner(res.ok ? res.summary : (res.summary + ": " + res.output), !res.ok);
                           this->requestBackgroundRefresh();
                       });
                   }));
    gtk_box_append(GTK_BOX(topTitleRow), makeActionIconBtn("☁", "Fetch (vérifier les mises à jour)", [this]() {
                       if (this->lastSnapshot.repoRoot.empty()) return;
                       this->setBusy(true);
                       this->gitService->fetchAsync(this->lastSnapshot.repoRoot, [this](auto res) {
                           this->setBusy(false);
                           this->showStatusBanner(res.ok ? res.summary : (res.summary + ": " + res.output), !res.ok);
                           this->requestBackgroundRefresh();
                       });
                   }));
    gtk_box_append(GTK_BOX(this->rootBox), topTitleRow);

    // Inline feedback banner (hidden by default)
    this->statusBanner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(this->statusBanner, "sersif-git-banner");
    gtk_widget_set_no_show_all(this->statusBanner, TRUE);
    this->statusBannerLbl = gtk_label_new("");
    gtk_widget_set_halign(this->statusBannerLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(this->statusBannerLbl, TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(this->statusBannerLbl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(this->statusBannerLbl), 32);
    gtk_box_append(GTK_BOX(this->statusBanner), this->statusBannerLbl);
    gtk_box_append(GTK_BOX(this->statusBanner), makeActionIconBtn("✕", "Fermer", [this]() {
                       gtk_widget_hide(this->statusBanner);
                   }));
    gtk_box_append(GTK_BOX(this->rootBox), this->statusBanner);

    // Stack: "empty" (non-repo / no git) vs "repo" (active repository)
    this->contentStack = gtk_stack_new();
    gtk_widget_set_vexpand(this->contentStack, TRUE);
    gtk_widget_set_hexpand(this->contentStack, TRUE);

    // Empty / Init Repository state
    this->emptyBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(this->emptyBox, "sersif-git-empty-box");
    gtk_widget_set_valign(this->emptyBox, GTK_ALIGN_START);

    this->emptyDescLbl = gtk_label_new("Le dossier de travail actuel n'est pas encore un dépôt Git.");
    gtk_label_set_line_wrap(GTK_LABEL(this->emptyDescLbl), TRUE);
    gtk_widget_set_halign(this->emptyDescLbl, GTK_ALIGN_START);
    gtk_widget_add_css_class(this->emptyDescLbl, "sersif-git-empty-desc");
    gtk_box_append(GTK_BOX(this->emptyBox), this->emptyDescLbl);

    this->initRepoBtn = gtk_button_new_with_label("Initialize Repository");
    gtk_widget_set_can_focus(this->initRepoBtn, FALSE);
    gtk_widget_add_css_class(this->initRepoBtn, "sersif-git-primary-btn");
    g_signal_connect_swapped(this->initRepoBtn, "clicked",
                             G_CALLBACK(+[](SersifGitSidebarPage* self) { self->onInitRepoClicked(); }), this);
    gtk_box_append(GTK_BOX(this->emptyBox), this->initRepoBtn);
    gtk_stack_add_named(GTK_STACK(this->contentStack), this->emptyBox, "empty");

    // Active Repository view inside scrolled container
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);

    this->repoBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(this->repoBox, "sersif-git-repo-box");

    // Branch + sync row
    GtkWidget* branchRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(branchRow, "sersif-git-branch-row");
    this->branchBtn = gtk_button_new();
    gtk_widget_set_can_focus(this->branchBtn, FALSE);
    gtk_button_set_relief(GTK_BUTTON(this->branchBtn), GTK_RELIEF_NONE);
    gtk_widget_add_css_class(this->branchBtn, "sersif-git-branch-btn");
    GtkWidget* brInner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    GtkWidget* brGlyph = gtk_label_new("⎇");
    this->branchLabel = gtk_label_new("main");
    gtk_label_set_ellipsize(GTK_LABEL(this->branchLabel), PANGO_ELLIPSIZE_END);
    GtkWidget* brCaret = gtk_label_new("▾");
    gtk_box_append(GTK_BOX(brInner), brGlyph);
    gtk_box_append(GTK_BOX(brInner), this->branchLabel);
    gtk_box_append(GTK_BOX(brInner), brCaret);
    gtk_button_set_child(GTK_BUTTON(this->branchBtn), brInner);
    g_signal_connect_swapped(this->branchBtn, "clicked",
                             G_CALLBACK(+[](SersifGitSidebarPage* self) { self->updateBranchMenu(); }), this);
    gtk_box_append(GTK_BOX(branchRow), this->branchBtn);

    this->syncBadgeLabel = gtk_label_new("");
    gtk_widget_add_css_class(this->syncBadgeLabel, "sersif-git-sync-pill");
    gtk_widget_set_halign(this->syncBadgeLabel, GTK_ALIGN_END);
    gtk_widget_set_hexpand(this->syncBadgeLabel, TRUE);
    gtk_box_append(GTK_BOX(branchRow), this->syncBadgeLabel);
    gtk_box_append(GTK_BOX(this->repoBox), branchRow);

    // Commit box (message input + blue Commit button)
    GtkWidget* commitBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(commitBox, "sersif-git-commit-box");

    this->commitEntry = gtk_entry_new();
    gtk_widget_add_css_class(this->commitEntry, "sersif-git-commit-entry");
    gtk_entry_set_placeholder_text(GTK_ENTRY(this->commitEntry), "Message (Entrée pour Commit)");
    g_signal_connect_swapped(this->commitEntry, "activate",
                             G_CALLBACK(+[](SersifGitSidebarPage* self) { self->onCommitClicked(); }), this);
    gtk_box_append(GTK_BOX(commitBox), this->commitEntry);

    this->commitBtn = gtk_button_new_with_label("✓  Commit");
    gtk_widget_set_can_focus(this->commitBtn, FALSE);
    gtk_widget_add_css_class(this->commitBtn, "sersif-git-primary-btn");
    g_signal_connect_swapped(this->commitBtn, "clicked",
                             G_CALLBACK(+[](SersifGitSidebarPage* self) { self->onCommitClicked(); }), this);
    gtk_box_append(GTK_BOX(commitBox), this->commitBtn);
    gtk_box_append(GTK_BOX(this->repoBox), commitBox);

    // Staged Changes accordion
    this->stagedSectionBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_no_show_all(this->stagedSectionBox, TRUE);
    {
        GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(hdr, "sersif-git-sec-hdr");
        GtkWidget* toggleBtn = gtk_button_new();
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_hexpand(toggleBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

        GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        this->stagedChevronLbl = gtk_label_new("▾");
        gtk_widget_add_css_class(this->stagedChevronLbl, "sersif-vs-chevron");
        GtkWidget* title = gtk_label_new("Staged Changes");
        gtk_widget_add_css_class(title, "sersif-git-sec-title");
        gtk_box_append(GTK_BOX(inner), this->stagedChevronLbl);
        gtk_box_append(GTK_BOX(inner), title);
        gtk_button_set_child(GTK_BUTTON(toggleBtn), inner);
        g_signal_connect_swapped(toggleBtn, "clicked", G_CALLBACK(+[](SersifGitSidebarPage* self) {
                                     self->stagedExpanded = !self->stagedExpanded;
                                     gtk_label_set_text(GTK_LABEL(self->stagedChevronLbl),
                                                        self->stagedExpanded ? "▾" : "▸");
                                     gtk_widget_set_visible(self->stagedListBox, self->stagedExpanded);
                                 }),
                                 this);

        this->stagedCountLbl = gtk_label_new("0");
        gtk_widget_add_css_class(this->stagedCountLbl, "sersif-git-count-pill");
        gtk_box_append(GTK_BOX(hdr), toggleBtn);
        gtk_box_append(GTK_BOX(hdr),
                       makeActionIconBtn("−", "Tout désindexer (Unstage All)", [this]() { this->onUnstageAllClicked(); }));
        gtk_box_append(GTK_BOX(hdr), this->stagedCountLbl);
        gtk_box_append(GTK_BOX(this->stagedSectionBox), hdr);

        this->stagedListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_append(GTK_BOX(this->stagedSectionBox), this->stagedListBox);
        gtk_widget_show_all(hdr);
        gtk_widget_show(this->stagedListBox);
    }
    gtk_box_append(GTK_BOX(this->repoBox), this->stagedSectionBox);

    // Working Tree Changes accordion
    this->changesSectionBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    {
        GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(hdr, "sersif-git-sec-hdr");
        GtkWidget* toggleBtn = gtk_button_new();
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_hexpand(toggleBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

        GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        this->changesChevronLbl = gtk_label_new("▾");
        gtk_widget_add_css_class(this->changesChevronLbl, "sersif-vs-chevron");
        GtkWidget* title = gtk_label_new("Changes");
        gtk_widget_add_css_class(title, "sersif-git-sec-title");
        gtk_box_append(GTK_BOX(inner), this->changesChevronLbl);
        gtk_box_append(GTK_BOX(inner), title);
        gtk_button_set_child(GTK_BUTTON(toggleBtn), inner);
        g_signal_connect_swapped(toggleBtn, "clicked", G_CALLBACK(+[](SersifGitSidebarPage* self) {
                                     self->changesExpanded = !self->changesExpanded;
                                     gtk_label_set_text(GTK_LABEL(self->changesChevronLbl),
                                                        self->changesExpanded ? "▾" : "▸");
                                     if (GtkWidget* sc = gtk_widget_get_ancestor(self->changesListBox, GTK_TYPE_SCROLLED_WINDOW)) {
                                         gtk_widget_set_visible(sc, self->changesExpanded && !self->lastSnapshot.unstagedChanges.empty());
                                     }
                                     gtk_widget_set_visible(self->changesListBox, self->changesExpanded);
                                 }),
                                 this);

        this->changesCountLbl = gtk_label_new("0");
        gtk_widget_add_css_class(this->changesCountLbl, "sersif-git-count-pill");
        gtk_box_append(GTK_BOX(hdr), toggleBtn);
        gtk_box_append(GTK_BOX(hdr), makeActionIconBtn("↺", "Annuler toutes les modifications",
                                                       [this]() { this->onDiscardAllClicked(); }));
        gtk_box_append(GTK_BOX(hdr),
                       makeActionIconBtn("+", "Tout indexer (Stage All)", [this]() { this->onStageAllClicked(); }));
        gtk_box_append(GTK_BOX(hdr), this->changesCountLbl);
        gtk_box_append(GTK_BOX(this->changesSectionBox), hdr);

        this->changesListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        GtkWidget* changesScroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(changesScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(changesScroll), TRUE);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(changesScroll), 240);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(changesScroll), this->changesListBox);
        gtk_box_append(GTK_BOX(this->changesSectionBox), changesScroll);

        this->cleanTreeLbl = gtk_label_new("Aucune modification en attente.");
        gtk_widget_add_css_class(this->cleanTreeLbl, "sersif-git-muted-note");
        gtk_widget_set_halign(this->cleanTreeLbl, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(this->changesSectionBox), this->cleanTreeLbl);
    }
    gtk_box_append(GTK_BOX(this->repoBox), this->changesSectionBox);

    // Graph accordion
    GtkWidget* graphSection = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(graphSection, "sersif-git-graph-section");
    {
        GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(hdr, "sersif-git-sec-hdr");
        GtkWidget* toggleBtn = gtk_button_new();
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_hexpand(toggleBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

        GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        this->graphChevronLbl = gtk_label_new("▾");
        gtk_widget_add_css_class(this->graphChevronLbl, "sersif-vs-chevron");
        GtkWidget* title = gtk_label_new("Graph");
        gtk_widget_add_css_class(title, "sersif-git-sec-title");
        gtk_box_append(GTK_BOX(inner), this->graphChevronLbl);
        gtk_box_append(GTK_BOX(inner), title);
        gtk_button_set_child(GTK_BUTTON(toggleBtn), inner);
        g_signal_connect_swapped(toggleBtn, "clicked", G_CALLBACK(+[](SersifGitSidebarPage* self) {
                                     self->graphExpanded = !self->graphExpanded;
                                     gtk_label_set_text(GTK_LABEL(self->graphChevronLbl),
                                                        self->graphExpanded ? "▾" : "▸");
                                     gtk_widget_set_visible(self->graphListBox, self->graphExpanded);
                                 }),
                                 this);
        gtk_box_append(GTK_BOX(hdr), toggleBtn);
        gtk_box_append(GTK_BOX(graphSection), hdr);

        this->graphListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_append(GTK_BOX(graphSection), this->graphListBox);
    }
    gtk_box_append(GTK_BOX(this->repoBox), graphSection);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), this->repoBox);
    gtk_stack_add_named(GTK_STACK(this->contentStack), scroll, "repo");
    gtk_box_append(GTK_BOX(this->rootBox), this->contentStack);

    gtk_widget_show_all(this->rootBox);
    gtk_widget_hide(this->statusBanner);
    gtk_widget_hide(this->spinnerWidget);
    gtk_widget_hide(this->stagedSectionBox);
    gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "empty");
}

void SersifGitSidebarPage::enableSidebar() {
    this->active = true;
    requestBackgroundRefresh();
}

void SersifGitSidebarPage::disableSidebar() { this->active = false; }

void SersifGitSidebarPage::layout() {}

std::string SersifGitSidebarPage::getName() { return "Source Control"; }

std::string SersifGitSidebarPage::getIconName() { return "sersif-act-git"; }

bool SersifGitSidebarPage::hasData() { return true; }

GtkWidget* SersifGitSidebarPage::getWidget() { return this->rootBox; }

void SersifGitSidebarPage::documentChanged(DocumentChangeType type) {
    if (type == DOCUMENT_CHANGE_COMPLETE || type == DOCUMENT_CHANGE_CLEARED) {
        requestBackgroundRefresh();
    }
}

void SersifGitSidebarPage::setChangeCountCallback(std::function<void(size_t)> cb) {
    this->changeCountCallback = std::move(cb);
}

std::string SersifGitSidebarPage::resolveWorkspaceDirectory() const {
    if (!this->control) {
        return {};
    }
    if (Settings* s = this->control->getSettings()) {
        const std::string& ws = s->getSersifWorkspaceFolder();
        if (!ws.empty()) {
            std::error_code ec;
            fs::path p(std::u8string_view(reinterpret_cast<const char8_t*>(ws.data()), ws.size()));
            if (fs::is_directory(p, ec)) {
                return ws;
            }
        }
    }
    if (Document* doc = this->control->getDocument()) {
        fs::path fp = doc->getFilepath();
        if (!fp.empty() && fp.has_parent_path()) {
            return toUtf8(fp.parent_path());
        }
    }
    return {};
}

void SersifGitSidebarPage::requestBackgroundRefresh() {
    if (!this->gitService) {
        return;
    }
    if (this->debounceTimerId != 0) {
        g_source_remove(this->debounceTimerId);
        this->debounceTimerId = 0;
    }
    std::string dir = resolveWorkspaceDirectory();
    if (this->active) {
        setBusy(true);
    }
    this->gitService->refreshAsync(std::move(dir), [this](sersif::service::GitRepoSnapshot snap) {
        this->setBusy(false);
        this->applySnapshot(std::move(snap));
    });
}

void SersifGitSidebarPage::scheduleDebouncedRefresh(guint delayMs) {
    if (this->debounceTimerId != 0) {
        g_source_remove(this->debounceTimerId);
        this->debounceTimerId = 0;
    }
    this->debounceTimerId = g_timeout_add(
            delayMs,
            +[](gpointer data) -> gboolean {
                auto* self = static_cast<SersifGitSidebarPage*>(data);
                self->debounceTimerId = 0;
                self->requestBackgroundRefresh();
                return G_SOURCE_REMOVE;
            },
            this);
}

void SersifGitSidebarPage::setBusy(bool isBusy, const std::string&) {
    this->busy = isBusy;
    if (!this->spinnerWidget) {
        return;
    }
    if (isBusy) {
        gtk_widget_show(this->spinnerWidget);
        gtk_spinner_start(GTK_SPINNER(this->spinnerWidget));
    } else {
        gtk_spinner_stop(GTK_SPINNER(this->spinnerWidget));
        gtk_widget_hide(this->spinnerWidget);
    }
}

void SersifGitSidebarPage::showStatusBanner(const std::string& text, bool isError) {
    if (!this->statusBanner || !this->statusBannerLbl) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(this->statusBannerLbl), text.c_str());
    gtk_widget_remove_css_class(this->statusBanner, "sersif-git-banner-err");
    gtk_widget_remove_css_class(this->statusBanner, "sersif-git-banner-ok");
    gtk_widget_add_css_class(this->statusBanner, isError ? "sersif-git-banner-err" : "sersif-git-banner-ok");
    gtk_widget_show_all(this->statusBanner);
}

void SersifGitSidebarPage::clearContainer(GtkWidget* box) {
    if (!box) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_container_remove(GTK_CONTAINER(box), GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

void SersifGitSidebarPage::applySnapshot(sersif::service::GitRepoSnapshot snap) {
    this->lastSnapshot = std::move(snap);

    if (this->changeCountCallback) {
        this->changeCountCallback(this->lastSnapshot.isRepo ? this->lastSnapshot.totalChanges() : 0);
    }

    if (!this->lastSnapshot.gitAvailable) {
        gtk_label_set_text(GTK_LABEL(this->emptyDescLbl),
                           "Git n'est pas détecté sur cet ordinateur. Installez Git pour activer Source Control.");
        gtk_widget_hide(this->initRepoBtn);
        gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "empty");
        return;
    }

    if (!this->lastSnapshot.isRepo) {
        gtk_label_set_text(GTK_LABEL(this->emptyDescLbl),
                           "Le dossier de travail actuel n'est pas encore initialisé avec Git.");
        gtk_widget_set_visible(this->initRepoBtn, !this->lastSnapshot.workspacePath.empty());
        gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "empty");
        return;
    }

    gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "repo");
    gtk_label_set_text(GTK_LABEL(this->branchLabel),
                       this->lastSnapshot.branch.empty() ? "HEAD" : this->lastSnapshot.branch.c_str());

    std::string syncTxt;
    if (this->lastSnapshot.ahead > 0) {
        syncTxt += "↑" + std::to_string(this->lastSnapshot.ahead);
    }
    if (this->lastSnapshot.behind > 0) {
        if (!syncTxt.empty()) syncTxt += " ";
        syncTxt += "↓" + std::to_string(this->lastSnapshot.behind);
    }
    gtk_label_set_text(GTK_LABEL(this->syncBadgeLabel), syncTxt.c_str());
    gtk_widget_set_visible(this->syncBadgeLabel, !syncTxt.empty());

    rebuildChangesLists();
    rebuildGraphList();
}

void SersifGitSidebarPage::rebuildChangesLists() {
    clearContainer(this->stagedListBox);
    clearContainer(this->changesListBox);

    auto makeFileRow = [this](const sersif::service::GitFileChange& ch, bool stagedRow) -> GtkWidget* {
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        gtk_widget_add_css_class(row, "sersif-git-file-row");

        auto [fileName, relDir] = splitFileAndDir(ch.path);

        GtkWidget* clickBtn = gtk_button_new();
        gtk_widget_set_can_focus(clickBtn, FALSE);
        gtk_widget_set_hexpand(clickBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(clickBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(clickBtn, "sersif-git-file-btn");
        gtk_widget_set_tooltip_text(clickBtn, (ch.path + " — Cliquer pour voir le diff").c_str());

        GtkWidget* textRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        GtkWidget* nameLbl = gtk_label_new(fileName.c_str());
        gtk_widget_add_css_class(nameLbl, "sersif-git-file-name");
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(textRow), nameLbl);

        if (!relDir.empty()) {
            GtkWidget* dirLbl = gtk_label_new(relDir.c_str());
            gtk_widget_add_css_class(dirLbl, "sersif-git-file-dir");
            gtk_label_set_ellipsize(GTK_LABEL(dirLbl), PANGO_ELLIPSIZE_MIDDLE);
            gtk_widget_set_halign(dirLbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(textRow), dirLbl);
        }
        gtk_button_set_child(GTK_BUTTON(clickBtn), textRow);

        std::string relCopy = ch.path;
        bool untracked = ch.isUntracked();
        struct DiffClickData {
            SersifGitSidebarPage* self;
            std::string path;
            bool staged;
            bool untracked;
        };
        auto* dc = new DiffClickData{this, relCopy, stagedRow, untracked};
        g_signal_connect_data(
                clickBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* p = static_cast<DiffClickData*>(d);
                    p->self->openDiffPreview(p->path, p->staged, p->untracked);
                }),
                dc, +[](gpointer d, GClosure*) { delete static_cast<DiffClickData*>(d); }, GConnectFlags(0));

        gtk_box_append(GTK_BOX(row), clickBtn);

        if (stagedRow) {
            gtk_box_append(GTK_BOX(row), makeActionIconBtn("−", "Désindexer (Unstage)", [this, relCopy]() {
                               this->setBusy(true);
                               this->gitService->unstageFilesAsync(
                                       this->lastSnapshot.repoRoot, {relCopy}, [this](auto res) {
                                           this->setBusy(false);
                                           if (!res.ok) this->showStatusBanner(res.output, true);
                                           this->requestBackgroundRefresh();
                                       });
                           }));
        } else {
            std::string repoRootCopy = this->lastSnapshot.repoRoot;
            gtk_box_append(
                    GTK_BOX(row),
                    makeActionIconBtn("↺", "Annuler les modifications", [this, relCopy, untracked, repoRootCopy]() {
                        GtkWindow* win = this->control ? this->control->getGtkWindow() : nullptr;
                        std::string msg =
                                untracked
                                        ? ("Supprimer définitivement le fichier non suivi « " + relCopy + " » ?")
                                        : ("Annuler toutes les modifications sur « " + relCopy + " » ?");
                        std::vector<XojMsgBox::Button> btns;
                        btns.emplace_back(_("Cancel"), GTK_RESPONSE_CANCEL);
                        btns.emplace_back(untracked ? "Supprimer" : "Restaurer", GTK_RESPONSE_YES);
                        XojMsgBox::askQuestion(
                                win, msg, "Cette action est irréversible.", btns,
                                [this, repoRootCopy, relCopy, untracked](int resp) {
                                    if (resp != GTK_RESPONSE_YES) {
                                        return;
                                    }
                                    this->setBusy(true);
                                    this->gitService->discardFilesAsync(
                                            repoRootCopy, {{relCopy, untracked}}, [this](auto res) {
                                                this->setBusy(false);
                                                if (!res.ok) this->showStatusBanner(res.output, true);
                                                this->requestBackgroundRefresh();
                                            });
                                });
                    }));
            gtk_box_append(GTK_BOX(row), makeActionIconBtn("+", "Indexer (Stage)", [this, relCopy]() {
                               this->setBusy(true);
                               this->gitService->stageFilesAsync(
                                       this->lastSnapshot.repoRoot, {relCopy}, [this](auto res) {
                                           this->setBusy(false);
                                           if (!res.ok) this->showStatusBanner(res.output, true);
                                           this->requestBackgroundRefresh();
                                       });
                           }));
        }

        char stChar = effectiveStatusChar(ch, stagedRow);
        char stBuf[2] = {stChar, '\0'};
        GtkWidget* stLbl = gtk_label_new(stBuf);
        gtk_widget_add_css_class(stLbl, "sersif-git-st-badge");
        gtk_widget_add_css_class(stLbl, statusBadgeCssClass(stChar));
        gtk_box_append(GTK_BOX(row), stLbl);

        gtk_widget_show_all(row);
        return row;
    };

    const bool hasStaged = !this->lastSnapshot.stagedChanges.empty();
    gtk_label_set_text(GTK_LABEL(this->stagedCountLbl), std::to_string(this->lastSnapshot.stagedChanges.size()).c_str());
    gtk_widget_set_visible(this->stagedSectionBox, hasStaged ? TRUE : FALSE);
    if (hasStaged) {
        for (const auto& ch: this->lastSnapshot.stagedChanges) {
            gtk_box_append(GTK_BOX(this->stagedListBox), makeFileRow(ch, true));
        }
        gtk_widget_set_visible(this->stagedListBox, this->stagedExpanded ? TRUE : FALSE);
    }

    const bool hasUnstaged = !this->lastSnapshot.unstagedChanges.empty();
    gtk_label_set_text(GTK_LABEL(this->changesCountLbl), std::to_string(this->lastSnapshot.unstagedChanges.size()).c_str());
    for (const auto& ch: this->lastSnapshot.unstagedChanges) {
        gtk_box_append(GTK_BOX(this->changesListBox), makeFileRow(ch, false));
    }
    const bool showChanges = (hasUnstaged && this->changesExpanded);
    if (GtkWidget* sc = gtk_widget_get_ancestor(this->changesListBox, GTK_TYPE_SCROLLED_WINDOW)) {
        gtk_widget_set_visible(sc, showChanges ? TRUE : FALSE);
    }
    gtk_widget_set_visible(this->changesListBox, showChanges ? TRUE : FALSE);
    gtk_widget_set_visible(this->cleanTreeLbl, (!hasStaged && !hasUnstaged) ? TRUE : FALSE);
}

void SersifGitSidebarPage::rebuildGraphList() {
    clearContainer(this->graphListBox);

    if (this->lastSnapshot.commits.empty()) {
        GtkWidget* emptyLbl = gtk_label_new("Aucun commit pour le moment.");
        gtk_widget_add_css_class(emptyLbl, "sersif-git-muted-note");
        gtk_widget_set_halign(emptyLbl, GTK_ALIGN_START);
        gtk_widget_show(emptyLbl);
        gtk_box_append(GTK_BOX(this->graphListBox), emptyLbl);
        return;
    }

    int globalMaxLanes = 1;
    for (const auto& c: this->lastSnapshot.commits) {
        globalMaxLanes = std::max(globalMaxLanes, c.maxLaneWidth);
    }
    const int graphAreaWidth = std::min(78, 16 + std::min(globalMaxLanes, 5) * 11);

    for (size_t idx = 0; idx < this->lastSnapshot.commits.size(); ++idx) {
        const auto& c = this->lastSnapshot.commits[idx];
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(row, "sersif-git-graph-row");

        std::string tip = c.shortHash + " — " + c.subject + "\n" + c.author + " • " + c.relDate;
        if (!c.refs.empty()) {
            tip += "\n[" + c.refs + "]";
        }
        gtk_widget_set_tooltip_text(row, tip.c_str());

        GtkWidget* canvas = gtk_drawing_area_new();
        gtk_widget_set_size_request(canvas, graphAreaWidth, 26);
        auto* paint = new CommitGraphPaintData{
                c.lane, c.passThroughLanes, c.mergeFromLanes, c.branchToLanes, idx == 0,
        };
        g_object_set_data_full(G_OBJECT(canvas), "sersif-graph-paint", paint,
                               +[](gpointer d) { delete static_cast<CommitGraphPaintData*>(d); });
        g_signal_connect(canvas, "draw", G_CALLBACK(drawCommitGraphCell), paint);
        gtk_box_append(GTK_BOX(row), canvas);

        GtkWidget* subjLbl = gtk_label_new(c.subject.c_str());
        gtk_widget_add_css_class(subjLbl, "sersif-git-commit-subj");
        gtk_widget_set_halign(subjLbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(subjLbl, TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(subjLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(row), subjLbl);

        if (!c.refs.empty()) {
            auto refs = splitRefsList(c.refs);
            if (!refs.empty()) {
                std::string primary = refs.front();
                if (primary.rfind("HEAD -> ", 0) == 0) {
                    primary = primary.substr(8);
                }
                GtkWidget* pill = gtk_label_new(primary.c_str());
                gtk_widget_add_css_class(pill, "sersif-git-ref-pill");
                gtk_label_set_ellipsize(GTK_LABEL(pill), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(pill), 12);
                gtk_box_append(GTK_BOX(row), pill);
            }
        }

        gtk_widget_show_all(row);
        gtk_box_append(GTK_BOX(this->graphListBox), row);
    }

    gtk_widget_set_visible(this->graphListBox, this->graphExpanded ? TRUE : FALSE);
}

void SersifGitSidebarPage::updateBranchMenu() {
    if (!this->lastSnapshot.isRepo || this->lastSnapshot.repoRoot.empty()) {
        return;
    }
    GtkWidget* menu = gtk_menu_new();
    for (const auto& br: this->lastSnapshot.branches) {
        std::string label = (br == this->lastSnapshot.branch) ? ("✓  " + br) : ("    " + br);
        GtkWidget* item = gtk_menu_item_new_with_label(label.c_str());
        struct BranchSwitchData {
            SersifGitSidebarPage* self;
            std::string branch;
        };
        auto* bd = new BranchSwitchData{this, br};
        g_signal_connect_data(
                item, "activate",
                G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
                    auto* p = static_cast<BranchSwitchData*>(d);
                    p->self->setBusy(true);
                    p->self->gitService->checkoutBranchAsync(p->self->lastSnapshot.repoRoot, p->branch, false,
                                                             [self = p->self](auto res) {
                                                                 self->setBusy(false);
                                                                 self->showStatusBanner(
                                                                         res.ok ? res.summary : res.output, !res.ok);
                                                                 self->requestBackgroundRefresh();
                                                             });
                }),
                bd, +[](gpointer d, GClosure*) { delete static_cast<BranchSwitchData*>(d); }, GConnectFlags(0));
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    }

    if (!this->lastSnapshot.branches.empty()) {
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    }
    GtkWidget* createItem = gtk_menu_item_new_with_label("+ Nouvelle branche...");
    g_signal_connect_swapped(createItem, "activate",
                             G_CALLBACK(+[](SersifGitSidebarPage* self) { self->onNewBranchPrompt(); }), this);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), createItem);

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), this->branchBtn, GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, nullptr);
}

void SersifGitSidebarPage::onNewBranchPrompt() {
    if (this->lastSnapshot.repoRoot.empty()) {
        return;
    }
    GtkWindow* parent = this->control ? this->control->getGtkWindow() : nullptr;
    GtkWidget* dlg = gtk_dialog_new_with_buttons("Nouvelle branche Git", parent, GTK_DIALOG_MODAL, _("Cancel"),
                                                 GTK_RESPONSE_CANCEL, "Créer", GTK_RESPONSE_ACCEPT, nullptr);
    GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    GtkWidget* lbl = gtk_label_new("Nom de la nouvelle branche :");
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    GtkWidget* entry = gtk_entry_new();
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_box_append(GTK_BOX(box), lbl);
    gtk_box_append(GTK_BOX(box), entry);
    gtk_box_append(GTK_BOX(content), box);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        std::string name = gtk_entry_get_text(GTK_ENTRY(entry));
        if (!name.empty()) {
            setBusy(true);
            this->gitService->checkoutBranchAsync(this->lastSnapshot.repoRoot, name, true, [this](auto res) {
                this->setBusy(false);
                this->showStatusBanner(res.ok ? res.summary : res.output, !res.ok);
                this->requestBackgroundRefresh();
            });
        }
    }
    gtk_widget_destroy(dlg);
}

void SersifGitSidebarPage::onCommitClicked() {
    if (!this->lastSnapshot.isRepo || this->lastSnapshot.repoRoot.empty()) {
        return;
    }
    std::string msg = gtk_entry_get_text(GTK_ENTRY(this->commitEntry));
    if (msg.find_first_not_of(" \t\r\n") == std::string::npos) {
        showStatusBanner("Veuillez saisir un message de commit.", true);
        gtk_widget_grab_focus(this->commitEntry);
        return;
    }

    const bool hasStaged = !this->lastSnapshot.stagedChanges.empty();
    const bool hasUnstaged = !this->lastSnapshot.unstagedChanges.empty();
    if (!hasStaged && !hasUnstaged) {
        showStatusBanner("Aucune modification à enregistrer.", true);
        return;
    }

    setBusy(true);
    auto runCommit = [this, msg]() {
        this->gitService->commitAsync(this->lastSnapshot.repoRoot, msg, [this](auto res) {
            this->setBusy(false);
            if (res.ok) {
                gtk_entry_set_text(GTK_ENTRY(this->commitEntry), "");
            }
            this->showStatusBanner(res.ok ? res.summary : (res.summary + ": " + res.output), !res.ok);
            this->requestBackgroundRefresh();
        });
    };

    // Convenient VS Code behavior: if nothing is staged explicitly, stage all before committing
    if (!hasStaged) {
        this->gitService->stageAllAsync(this->lastSnapshot.repoRoot, [this, runCommit](auto stRes) {
            if (!stRes.ok) {
                this->setBusy(false);
                this->showStatusBanner(stRes.output, true);
                return;
            }
            runCommit();
        });
    } else {
        runCommit();
    }
}

void SersifGitSidebarPage::onInitRepoClicked() {
    std::string dir = resolveWorkspaceDirectory();
    if (dir.empty()) {
        return;
    }
    setBusy(true);
    this->gitService->initRepoAsync(dir, [this](auto res) {
        this->setBusy(false);
        this->showStatusBanner(res.ok ? res.summary : res.output, !res.ok);
        this->requestBackgroundRefresh();
    });
}

void SersifGitSidebarPage::onStageAllClicked() {
    if (this->lastSnapshot.repoRoot.empty()) return;
    setBusy(true);
    this->gitService->stageAllAsync(this->lastSnapshot.repoRoot, [this](auto res) {
        this->setBusy(false);
        if (!res.ok) this->showStatusBanner(res.output, true);
        this->requestBackgroundRefresh();
    });
}

void SersifGitSidebarPage::onUnstageAllClicked() {
    if (this->lastSnapshot.repoRoot.empty()) return;
    setBusy(true);
    this->gitService->unstageAllAsync(this->lastSnapshot.repoRoot, [this](auto res) {
        this->setBusy(false);
        if (!res.ok) this->showStatusBanner(res.output, true);
        this->requestBackgroundRefresh();
    });
}

void SersifGitSidebarPage::onDiscardAllClicked() {
    if (this->lastSnapshot.repoRoot.empty() || this->lastSnapshot.unstagedChanges.empty()) {
        return;
    }
    GtkWindow* win = this->control ? this->control->getGtkWindow() : nullptr;
    std::string repoRootCopy = this->lastSnapshot.repoRoot;
    std::vector<std::pair<std::string, bool>> targets;
    targets.reserve(this->lastSnapshot.unstagedChanges.size());
    for (const auto& ch: this->lastSnapshot.unstagedChanges) {
        targets.emplace_back(ch.path, ch.isUntracked());
    }

    std::vector<XojMsgBox::Button> btns;
    btns.emplace_back(_("Cancel"), GTK_RESPONSE_CANCEL);
    btns.emplace_back("Tout annuler", GTK_RESPONSE_YES);
    XojMsgBox::askQuestion(
            win, "Annuler TOUTES les modifications non indexées ?",
            "Les fichiers modifiés seront restaurés et les nouveaux fichiers non suivis seront supprimés.", btns,
            [this, repoRootCopy = std::move(repoRootCopy), targets = std::move(targets)](int resp) mutable {
                if (resp != GTK_RESPONSE_YES) {
                    return;
                }
                this->setBusy(true);
                this->gitService->discardFilesAsync(repoRootCopy, std::move(targets), [this](auto res) {
                    this->setBusy(false);
                    if (!res.ok) this->showStatusBanner(res.output, true);
                    this->requestBackgroundRefresh();
                });
            });
}

void SersifGitSidebarPage::openDiffPreview(const std::string& relPath, bool staged, bool untracked) {
    if (this->lastSnapshot.repoRoot.empty()) {
        return;
    }
    setBusy(true);
    this->gitService->getFileDiffAsync(this->lastSnapshot.repoRoot, relPath, staged, untracked, [this](auto res) {
        this->setBusy(false);
        GtkWindow* parent = this->control ? this->control->getGtkWindow() : nullptr;
        std::string title = "Git Diff — " + res.summary;
        GtkWidget* dlg = gtk_dialog_new_with_buttons(title.c_str(), parent, GTK_DIALOG_MODAL, _("Close"),
                                                     GTK_RESPONSE_CLOSE, nullptr);
        gtk_window_set_default_size(GTK_WINDOW(dlg), 700, 480);

        GtkWidget* scroll = gtk_scrolled_window_new();
        gtk_widget_set_vexpand(scroll, TRUE);
        gtk_widget_set_hexpand(scroll, TRUE);
        GtkWidget* tv = gtk_text_view_new();
        gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
        gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), res.output.c_str(), -1);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), tv);

        GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
        gtk_box_append(GTK_BOX(content), scroll);
        gtk_widget_show_all(dlg);
        gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
    });
}

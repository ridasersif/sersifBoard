#include "CommandPaletteDialog.h"

#include <algorithm>
#include <cctype>
#include <memory>

#include <gdk/gdkkeysyms.h>

#include "SersifExtensionService.h"
#include "control/Control.h"
#include "control/actions/ActionDatabase.h"
#include "control/settings/Settings.h"
#include "enums/Action.enum.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace srb::ext {

namespace {

std::string foldCaseUtf8(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    gchar* folded = g_utf8_casefold(s.data(), static_cast<gssize>(s.size()));
    if (!folded) {
        return std::string(s);
    }
    std::string out(folded);
    g_free(folded);
    return out;
}

bool matchesQuery(const PaletteCommandEntry& e, std::string_view foldedQuery) {
    if (foldedQuery.empty()) {
        return true;
    }
    const std::string hay = foldCaseUtf8(e.category + " " + e.title + " " + e.id);
    return hay.find(foldedQuery) != std::string::npos;
}

}  // namespace

std::vector<PaletteCommandEntry> CommandPaletteDialog::collectCommands(Control* control) {
    std::vector<PaletteCommandEntry> out;
    if (!control) {
        return out;
    }

    auto addCoreAction = [&](const char* id, const char* category, const char* title, const char* shortcut, Action act) {
        out.push_back({
                id,
                category,
                title,
                shortcut,
                [control, act]() {
                    if (auto* db = control->getActionDatabase()) {
                        if (auto gAct = db->getAction(act)) {
                            g_action_activate(G_ACTION(gAct.get()), nullptr);
                        }
                    }
                },
        });
    };

    addCoreAction("core.home", _("Workspace"), _("Welcome / Home"), "", Action::SHOW_HOME);
    addCoreAction("core.openFolder", _("Workspace"), _("Open Folder..."), "", Action::OPEN_WORKSPACE_FOLDER);
    addCoreAction("core.closeWorkspace", _("Workspace"), _("Close Workspace"), "", Action::CLOSE_WORKSPACE);
    addCoreAction("core.new", _("Board"), _("New Board / Templates Hub"), "Ctrl+N", Action::NEW_FILE);
    addCoreAction("core.save", _("Board"), _("Save Active Board"), "Ctrl+S", Action::SAVE);
    addCoreAction("core.exportPdf", _("Board"), _("Export as PDF"), "Ctrl+E", Action::EXPORT_AS_PDF);
    addCoreAction("core.newPageAfter", _("Page"), _("Insert New Page After"), "Ctrl+D", Action::NEW_PAGE_AFTER);
    addCoreAction("core.spotlight", _("Presentation"), _("Toggle Spotlight Mode"), "F8", Action::SPOTLIGHT_MODE);
    addCoreAction("core.fullscreen", _("View"), _("Toggle Fullscreen"), "F11", Action::FULLSCREEN);
    out.push_back({
            "core.settings",
            _("Settings"),
            _("Open Sersif Board Settings"),
            "Ctrl+,",
            [control]() { control->showSettings(); },
    });

    if (auto* extSvc = control->getExtensionService()) {
        std::string locale = "en";
        if (control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
            locale = control->getSettings()->getPreferredLocale();
        }

        // Registered commandPalette entries from extensions
        for (const auto& cmd: extSvc->getCommandContributions()) {
            const std::string canonical = cmd.canonicalCommandId;
            out.push_back({
                    canonical,
                    cmd.spec.category.empty() ? std::string(_("Extensions")) : cmd.spec.category,
                    cmd.spec.title.resolve(locale),
                    cmd.spec.keybinding,
                    [extSvc, canonical]() { (void)extSvc->executeCanonicalCommand(canonical); },
            });
        }

        // Zero-code & interactive shapes directly searchable from Ctrl+Shift+K!
        for (const auto& sh: extSvc->getShapesContributions()) {
            const std::string extId = sh.extensionId;
            const ShapeContribution specCopy = sh.spec;
            out.push_back({
                    "shape." + extId + "." + specCopy.id,
                    _("Shapes") + std::string(" — ") + specCopy.group,
                    specCopy.label.resolve(locale),
                    "",
                    [extSvc, extId, specCopy]() {
                        if (!specCopy.webviewEntry.empty()) {
                            (void)extSvc->openShapeWebview(extId, specCopy);
                        } else if (!specCopy.asset.empty()) {
                            (void)extSvc->insertShapeAsset(extId, specCopy);
                        } else if (!specCopy.command.empty()) {
                            (void)extSvc->executeCommand(extId, specCopy.command);
                        }
                    },
            });
        }
    }

    return out;
}

void CommandPaletteDialog::show(GtkWindow* parent, Control* control) {
    struct PaletteState {
        GtkWidget* dialog = nullptr;
        GtkWidget* entry = nullptr;
        GtkWidget* listBox = nullptr;
        std::vector<PaletteCommandEntry> allCommands;
        std::vector<size_t> filteredIndices;
    };

    auto* st = new PaletteState();
    st->allCommands = collectCommands(control);

    GtkWidget* dlg = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    st->dialog = dlg;
    gtk_window_set_title(GTK_WINDOW(dlg), _("Command Palette"));
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(dlg), parent);
        gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
        gtk_window_set_position(GTK_WINDOW(dlg), GTK_WIN_POS_CENTER_ON_PARENT);
    }
    gtk_window_set_decorated(GTK_WINDOW(dlg), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 560, 400);
    gtk_widget_set_name(dlg, "sersifCommandPalette");

    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(outer, 12);
    gtk_widget_set_margin_bottom(outer, 12);
    gtk_widget_set_margin_start(outer, 12);
    gtk_widget_set_margin_end(outer, 12);
    gtk_container_add(GTK_CONTAINER(dlg), outer);

    GtkWidget* searchEntry = gtk_search_entry_new();
    st->entry = searchEntry;
    gtk_entry_set_placeholder_text(GTK_ENTRY(searchEntry), _("Type a command, tool, or 3D shape..."));
    gtk_box_append(GTK_BOX(outer), searchEntry);

    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer), scroll);

    GtkWidget* listBox = gtk_list_box_new();
    st->listBox = listBox;
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(listBox), GTK_SELECTION_SINGLE);
    gtk_container_add(GTK_CONTAINER(scroll), listBox);

    auto rebuildList = [](PaletteState* state, std::string_view query) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(state->listBox));
        for (GList* l = children; l != nullptr; l = l->next) {
            gtk_widget_destroy(GTK_WIDGET(l->data));
        }
        g_list_free(children);
        state->filteredIndices.clear();

        const std::string folded = foldCaseUtf8(query);
        for (size_t i = 0; i < state->allCommands.size(); ++i) {
            if (!matchesQuery(state->allCommands[i], folded)) {
                continue;
            }
            const auto& cmd = state->allCommands[i];
            state->filteredIndices.push_back(i);

            GtkWidget* row = gtk_list_box_row_new();
            GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            gtk_widget_set_margin_top(hbox, 6);
            gtk_widget_set_margin_bottom(hbox, 6);
            gtk_widget_set_margin_start(hbox, 10);
            gtk_widget_set_margin_end(hbox, 10);

            GtkWidget* catLbl = gtk_label_new(cmd.category.c_str());
            gtk_widget_add_css_class(catLbl, "dim-label");
            gtk_box_append(GTK_BOX(hbox), catLbl);

            GtkWidget* titleLbl = gtk_label_new(cmd.title.c_str());
            gtk_label_set_xalign(GTK_LABEL(titleLbl), 0.0f);
            gtk_widget_set_hexpand(titleLbl, TRUE);
            gtk_box_append(GTK_BOX(hbox), titleLbl);

            if (!cmd.shortcut.empty()) {
                GtkWidget* scLbl = gtk_label_new(cmd.shortcut.c_str());
                gtk_widget_add_css_class(scLbl, "sersif-ext-badge");
                gtk_box_append(GTK_BOX(hbox), scLbl);
            }
            gtk_container_add(GTK_CONTAINER(row), hbox);
            gtk_container_add(GTK_CONTAINER(state->listBox), row);
        }
        gtk_widget_show_all(state->listBox);
        if (GtkListBoxRow* first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(state->listBox), 0)) {
            gtk_list_box_select_row(GTK_LIST_BOX(state->listBox), first);
        }
    };

    rebuildList(st, "");

    auto runSelected = [](PaletteState* state) {
        GtkListBoxRow* row = gtk_list_box_get_selected_row(GTK_LIST_BOX(state->listBox));
        if (!row) {
            row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(state->listBox), 0);
        }
        if (!row) {
            return;
        }
        const int idx = gtk_list_box_row_get_index(row);
        if (idx >= 0 && static_cast<size_t>(idx) < state->filteredIndices.size()) {
            auto fn = state->allCommands[state->filteredIndices[static_cast<size_t>(idx)]].execute;
            gtk_widget_destroy(state->dialog);
            if (fn) {
                fn();
            }
        }
    };

    g_signal_connect(
            searchEntry, "search-changed",
            G_CALLBACK(+[](GtkSearchEntry* e, gpointer data) {
                auto* state = static_cast<PaletteState*>(data);
                const char* txt = gtk_entry_get_text(GTK_ENTRY(e));
                // Rebuild filtered rows
                GList* children = gtk_container_get_children(GTK_CONTAINER(state->listBox));
                for (GList* l = children; l != nullptr; l = l->next) {
                    gtk_widget_destroy(GTK_WIDGET(l->data));
                }
                g_list_free(children);
                state->filteredIndices.clear();
                const std::string folded = foldCaseUtf8(txt ? txt : "");
                for (size_t i = 0; i < state->allCommands.size(); ++i) {
                    if (!matchesQuery(state->allCommands[i], folded)) {
                        continue;
                    }
                    const auto& cmd = state->allCommands[i];
                    state->filteredIndices.push_back(i);
                    GtkWidget* row = gtk_list_box_row_new();
                    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
                    gtk_widget_set_margin_top(hbox, 6);
                    gtk_widget_set_margin_bottom(hbox, 6);
                    gtk_widget_set_margin_start(hbox, 10);
                    gtk_widget_set_margin_end(hbox, 10);
                    GtkWidget* catLbl = gtk_label_new(cmd.category.c_str());
                    gtk_widget_add_css_class(catLbl, "dim-label");
                    gtk_box_append(GTK_BOX(hbox), catLbl);
                    GtkWidget* titleLbl = gtk_label_new(cmd.title.c_str());
                    gtk_label_set_xalign(GTK_LABEL(titleLbl), 0.0f);
                    gtk_widget_set_hexpand(titleLbl, TRUE);
                    gtk_box_append(GTK_BOX(hbox), titleLbl);
                    if (!cmd.shortcut.empty()) {
                        GtkWidget* scLbl = gtk_label_new(cmd.shortcut.c_str());
                        gtk_widget_add_css_class(scLbl, "sersif-ext-badge");
                        gtk_box_append(GTK_BOX(hbox), scLbl);
                    }
                    gtk_container_add(GTK_CONTAINER(row), hbox);
                    gtk_container_add(GTK_CONTAINER(state->listBox), row);
                }
                gtk_widget_show_all(state->listBox);
                if (GtkListBoxRow* first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(state->listBox), 0)) {
                    gtk_list_box_select_row(GTK_LIST_BOX(state->listBox), first);
                }
            }),
            st);

    g_signal_connect(
            searchEntry, "activate",
            G_CALLBACK(+[](GtkEntry*, gpointer data) {
                auto* state = static_cast<PaletteState*>(data);
                GtkListBoxRow* row = gtk_list_box_get_selected_row(GTK_LIST_BOX(state->listBox));
                if (!row) {
                    row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(state->listBox), 0);
                }
                if (!row) {
                    return;
                }
                const int idx = gtk_list_box_row_get_index(row);
                if (idx >= 0 && static_cast<size_t>(idx) < state->filteredIndices.size()) {
                    auto fn = state->allCommands[state->filteredIndices[static_cast<size_t>(idx)]].execute;
                    gtk_widget_destroy(state->dialog);
                    if (fn) {
                        fn();
                    }
                }
            }),
            st);

    g_signal_connect(
            listBox, "row-activated",
            G_CALLBACK(+[](GtkListBox*, GtkListBoxRow* row, gpointer data) {
                auto* state = static_cast<PaletteState*>(data);
                const int idx = gtk_list_box_row_get_index(row);
                if (idx >= 0 && static_cast<size_t>(idx) < state->filteredIndices.size()) {
                    auto fn = state->allCommands[state->filteredIndices[static_cast<size_t>(idx)]].execute;
                    gtk_widget_destroy(state->dialog);
                    if (fn) {
                        fn();
                    }
                }
            }),
            st);

    g_signal_connect(
            dlg, "key-press-event",
            G_CALLBACK(+[](GtkWidget* w, GdkEventKey* ev, gpointer) -> gboolean {
                if (ev->keyval == GDK_KEY_Escape) {
                    gtk_widget_destroy(w);
                    return TRUE;
                }
                return FALSE;
            }),
            nullptr);

    g_signal_connect(
            dlg, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer data) { delete static_cast<PaletteState*>(data); }),
            st);

    (void)runSelected;
    gtk_widget_show_all(dlg);
    gtk_widget_grab_focus(searchEntry);
}

}  // namespace srb::ext

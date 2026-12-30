#include "WelcomeScreen.h"

#include <algorithm>
#include <utility>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>

#include "control/Control.h"
#include "control/WorkspaceManager.h"
#include "control/settings/Settings.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "util/PlaceholderString.h"
#include "util/StringUtils.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/utf8_view.h"

#include "filesystem.h"

namespace {
constexpr size_t INITIAL_VISIBLE_WORKSPACES = 5;

void loadWelcomeLogo(GladeSearchpath* sp, GtkWidget* imageWidget) {
    if (!sp || !imageWidget) {
        return;
    }
    const fs::path logoPath = sp->findFile("pixmaps", "ma.sersifacademie.sersifboard.svg");
    if (logoPath.empty()) {
        return;
    }
    GError* err = nullptr;
    const auto u8 = logoPath.u8string();
    if (GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(char_cast(u8.c_str()), 68, 68, TRUE, &err)) {
        gtk_image_set_from_pixbuf(GTK_IMAGE(imageWidget), pb);
        g_object_unref(pb);
    }
    if (err) {
        g_error_free(err);
    }
}

GtkWidget* makeWelcomeActionButton(const char* iconName, const char* labelText, const char* cssClass) {
    GtkWidget* btn = gtk_button_new();
    gtk_widget_set_hexpand(btn, TRUE);
    gtk_widget_add_css_class(btn, cssClass);

    GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(inner, GTK_ALIGN_CENTER);

    GtkWidget* ico = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(ico), 18);
    gtk_box_append(GTK_BOX(inner), ico);

    GtkWidget* lbl = gtk_label_new(labelText);
    gtk_box_append(GTK_BOX(inner), lbl);

    gtk_button_set_child(GTK_BUTTON(btn), inner);
    return btn;
}
}  // namespace

WelcomeScreen::WelcomeScreen(MainWindow* mainWindow, GtkOverlay* overlay, Control* control):
        mainWindow(mainWindow), overlay(overlay), control(control) {
    if (!this->overlay || !this->control) {
        return;
    }

    buildUi();

    gtk_widget_set_no_show_all(this->rootBox, TRUE);
    gtk_widget_hide(this->rootBox);
    gtk_overlay_add_overlay(this->overlay, this->rootBox);
}

WelcomeScreen::~WelcomeScreen() {
    if (this->rootBox) {
        GtkWidget* widget = this->rootBox;
        g_object_remove_weak_pointer(G_OBJECT(widget), reinterpret_cast<gpointer*>(&this->rootBox));
        this->rootBox = nullptr;
        this->backBtn = nullptr;
        this->primaryBtn = nullptr;
        this->noticeBox = nullptr;
        this->noticeLbl = nullptr;
        this->workspacesListBox = nullptr;
        this->showMoreBtn = nullptr;
        this->autoOpenCheck = nullptr;
        gtk_widget_destroy(widget);
    }
}

void WelcomeScreen::buildUi() {
    this->rootBox = gtk_event_box_new();
    gtk_widget_set_name(this->rootBox, "sersifWelcomeScreen");
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(this->rootBox), TRUE);
    gtk_widget_set_halign(this->rootBox, GTK_ALIGN_FILL);
    gtk_widget_set_valign(this->rootBox, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(this->rootBox, TRUE);
    gtk_widget_set_vexpand(this->rootBox, TRUE);
    g_object_add_weak_pointer(G_OBJECT(this->rootBox), reinterpret_cast<gpointer*>(&this->rootBox));

    GtkWidget* outerBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Top bar holding conditional Back-to-Board dismiss button
    GtkWidget* topRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(topRow, "sersif-welcome-topbar");

    const std::string backLabel = FS(_F("{1}  ✕") % _("Back to Board"));
    this->backBtn = gtk_button_new_with_label(backLabel.c_str());
    gtk_widget_set_tooltip_text(this->backBtn, _("Return to active board (Esc)"));
    gtk_widget_add_css_class(this->backBtn, "sersif-welcome-back-btn");
    gtk_widget_set_halign(this->backBtn, GTK_ALIGN_END);
    gtk_widget_set_no_show_all(this->backBtn, TRUE);
    gtk_widget_hide(this->backBtn);
    g_signal_connect_swapped(this->backBtn, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self) {
                                     self->hide();
                                 }
                             }),
                             this);
    gtk_box_pack_end(GTK_BOX(topRow), this->backBtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outerBox), topRow, FALSE, FALSE, 0);

    // Scrollable centering wrapper
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);

    GtkWidget* centerWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_halign(centerWrap, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(centerWrap, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(centerWrap, TRUE);
    gtk_widget_set_vexpand(centerWrap, TRUE);

    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_add_css_class(column, "sersif-welcome-column");
    gtk_widget_set_size_request(column, 450, -1);
    gtk_widget_set_halign(column, GTK_ALIGN_CENTER);

    // Header: Logo + Title + Subtitle
    GtkWidget* hdrBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_halign(hdrBox, GTK_ALIGN_CENTER);

    GtkWidget* logoImg = gtk_image_new();
    gtk_widget_add_css_class(logoImg, "sersif-welcome-logo");
    gtk_widget_set_halign(logoImg, GTK_ALIGN_CENTER);
    loadWelcomeLogo(this->control ? this->control->getGladeSearchPath() : nullptr, logoImg);
    gtk_box_append(GTK_BOX(hdrBox), logoImg);

    GtkWidget* titleLbl = gtk_label_new("Sersif Board");
    gtk_widget_set_halign(titleLbl, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(titleLbl, "sersif-welcome-title");
    gtk_box_append(GTK_BOX(hdrBox), titleLbl);

    GtkWidget* subLbl = gtk_label_new(_("Interactive Whiteboard & Teaching Studio"));
    gtk_widget_set_halign(subLbl, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(subLbl, "sersif-welcome-subtitle");
    gtk_box_append(GTK_BOX(hdrBox), subLbl);

    gtk_box_append(GTK_BOX(column), hdrBox);

    // Primary & Secondary Action Buttons
    GtkWidget* actionsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(actionsBox, "sersif-welcome-actions");

    this->primaryBtn =
            makeWelcomeActionButton("sersif-explorer-open", _("Open Folder"), "sersif-welcome-btn-primary");
    g_signal_connect_swapped(this->primaryBtn, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self && self->control) {
                                     self->control->askToOpenWorkspaceFolder();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(actionsBox), this->primaryBtn);

    GtkWidget* quickBtn =
            makeWelcomeActionButton("sersif-explorer-new", _("Quick Board"), "sersif-welcome-btn-secondary");
    g_signal_connect_swapped(quickBtn, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self && self->control) {
                                     self->control->startQuickBoard();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(actionsBox), quickBtn);

    GtkWidget* openFileBtn =
            makeWelcomeActionButton("sersif-tab-doc", _("Open File (.srb / .pdf)"), "sersif-welcome-btn-secondary");
    g_signal_connect_swapped(openFileBtn, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self && self->control) {
                                     self->control->askToOpenFileFromWelcome();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(actionsBox), openFileBtn);

    gtk_box_append(GTK_BOX(column), actionsBox);

    // Inline status notice (hidden when empty)
    this->noticeBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(this->noticeBox, "sersif-welcome-notice");
    gtk_widget_set_no_show_all(this->noticeBox, TRUE);
    gtk_widget_hide(this->noticeBox);

    this->noticeLbl = gtk_label_new("");
    gtk_widget_set_hexpand(this->noticeLbl, TRUE);
    gtk_widget_set_halign(this->noticeLbl, GTK_ALIGN_START);
    gtk_label_set_xalign(GTK_LABEL(this->noticeLbl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(this->noticeLbl), TRUE);
    gtk_widget_show(this->noticeLbl);
    gtk_box_append(GTK_BOX(this->noticeBox), this->noticeLbl);

    GtkWidget* noticeClose = gtk_button_new_with_label("✕");
    gtk_button_set_relief(GTK_BUTTON(noticeClose), GTK_RELIEF_NONE);
    gtk_widget_add_css_class(noticeClose, "sersif-welcome-notice-close");
    gtk_widget_set_valign(noticeClose, GTK_ALIGN_CENTER);
    g_signal_connect_swapped(noticeClose, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self) {
                                     self->showStatusNotice("");
                                 }
                             }),
                             this);
    gtk_widget_show(noticeClose);
    gtk_box_append(GTK_BOX(this->noticeBox), noticeClose);
    gtk_box_append(GTK_BOX(column), this->noticeBox);

    // Workspaces Section
    GtkWidget* wsSection = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget* wsHdr = gtk_label_new(_("Workspaces"));
    gtk_widget_set_halign(wsHdr, GTK_ALIGN_START);
    gtk_widget_add_css_class(wsHdr, "sersif-welcome-section-lbl");
    gtk_box_append(GTK_BOX(wsSection), wsHdr);

    this->workspacesListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(this->workspacesListBox, "sersif-welcome-ws-list");
    gtk_box_append(GTK_BOX(wsSection), this->workspacesListBox);

    this->showMoreBtn = gtk_button_new_with_label(_("Show More..."));
    gtk_button_set_relief(GTK_BUTTON(this->showMoreBtn), GTK_RELIEF_NONE);
    gtk_widget_set_halign(this->showMoreBtn, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(this->showMoreBtn, "sersif-welcome-more-btn");
    gtk_widget_set_no_show_all(this->showMoreBtn, TRUE);
    gtk_widget_hide(this->showMoreBtn);
    g_signal_connect_swapped(this->showMoreBtn, "clicked", G_CALLBACK(+[](WelcomeScreen* self) {
                                 if (self) {
                                     self->showAllWorkspaces = !self->showAllWorkspaces;
                                     self->refreshWorkspaceCards();
                                 }
                             }),
                             this);
    gtk_box_append(GTK_BOX(wsSection), this->showMoreBtn);

    gtk_box_append(GTK_BOX(column), wsSection);

    // Startup auto-open checkbox
    this->autoOpenCheck = gtk_check_button_new_with_label(_("Open last workspace automatically on startup"));
    gtk_widget_add_css_class(this->autoOpenCheck, "sersif-welcome-check");
    gtk_widget_set_halign(this->autoOpenCheck, GTK_ALIGN_START);
    g_signal_connect(this->autoOpenCheck, "toggled", G_CALLBACK(+[](GtkToggleButton* btn, gpointer data) {
                         auto* self = static_cast<WelcomeScreen*>(data);
                         if (!self || self->updatingUi) {
                             return;
                         }
                         if (self->control && self->control->getSettings()) {
                             self->control->getSettings()->setAutoOpenLastWorkspace(gtk_toggle_button_get_active(btn) !=
                                                                                   FALSE);
                         }
                     }),
                     this);
    gtk_box_append(GTK_BOX(column), this->autoOpenCheck);

    gtk_box_append(GTK_BOX(centerWrap), column);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), centerWrap);
    gtk_box_pack_start(GTK_BOX(outerBox), scroll, TRUE, TRUE, 0);

    gtk_widget_show_all(outerBox);
    gtk_container_add(GTK_CONTAINER(this->rootBox), outerBox);
}

void WelcomeScreen::refreshWorkspaceCards() {
    if (!this->workspacesListBox || !GTK_IS_CONTAINER(this->workspacesListBox)) {
        return;
    }

    GList* children = gtk_container_get_children(GTK_CONTAINER(this->workspacesListBox));
    for (GList* it = children; it != nullptr; it = it->next) {
        gtk_widget_destroy(GTK_WIDGET(it->data));
    }
    g_list_free(children);

    std::vector<std::string> workspaces;
    if (this->control && this->control->getSettings()) {
        workspaces = this->control->getSettings()->getRecentWorkspaces();
    }

    if (workspaces.empty()) {
        this->showAllWorkspaces = false;
        if (this->showMoreBtn) {
            gtk_widget_hide(this->showMoreBtn);
        }
        GtkWidget* emptyLbl = gtk_label_new(_("No recent workspaces yet. Open a folder to organize your boards."));
        gtk_widget_set_halign(emptyLbl, GTK_ALIGN_START);
        gtk_label_set_xalign(GTK_LABEL(emptyLbl), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(emptyLbl), TRUE);
        gtk_widget_add_css_class(emptyLbl, "sersif-welcome-empty");
        gtk_box_append(GTK_BOX(this->workspacesListBox), emptyLbl);
        gtk_widget_show_all(this->workspacesListBox);
        return;
    }

    const size_t total = workspaces.size();
    const size_t visibleCount = this->showAllWorkspaces ? total : std::min(total, INITIAL_VISIBLE_WORKSPACES);

    for (size_t i = 0; i < visibleCount; ++i) {
        const std::string& pathStr = workspaces[i];
        const fs::path wsPath(srb::util::utf8(pathStr));
        const auto u8Name = wsPath.filename().u8string();
        std::string folderName(reinterpret_cast<const char*>(u8Name.data()), u8Name.size());
        if (folderName.empty()) {
            folderName = pathStr;
        }

        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_add_css_class(card, "sersif-welcome-ws-card");

        GtkWidget* openBtn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(openBtn), GTK_RELIEF_NONE);
        gtk_widget_set_hexpand(openBtn, TRUE);
        gtk_widget_add_css_class(openBtn, "sersif-welcome-ws-open");
        gtk_widget_set_tooltip_text(openBtn, pathStr.c_str());

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* ico = gtk_image_new_from_icon_name("sersif-explorer-folder", GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 18);
        gtk_widget_set_valign(ico, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(row), ico);

        GtkWidget* textCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_hexpand(textCol, TRUE);

        GtkWidget* nameLbl = gtk_label_new(folderName.c_str());
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        gtk_label_set_xalign(GTK_LABEL(nameLbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(nameLbl, "sersif-welcome-ws-name");
        gtk_box_append(GTK_BOX(textCol), nameLbl);

        GtkWidget* pathLbl = gtk_label_new(pathStr.c_str());
        gtk_widget_set_halign(pathLbl, GTK_ALIGN_START);
        gtk_label_set_xalign(GTK_LABEL(pathLbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(pathLbl), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_selectable(GTK_LABEL(pathLbl), FALSE);
        gtk_widget_add_css_class(pathLbl, "sersif-welcome-ws-path");
        gtk_box_append(GTK_BOX(textCol), pathLbl);

        gtk_box_append(GTK_BOX(row), textCol);
        gtk_button_set_child(GTK_BUTTON(openBtn), row);
        gtk_box_append(GTK_BOX(card), openBtn);

        using WorkspaceCardCtx = std::pair<WelcomeScreen*, std::string>;
        g_signal_connect_data(
                openBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    auto* ctx = static_cast<WorkspaceCardCtx*>(data);
                    if (!ctx || !ctx->first) {
                        return;
                    }
                    WelcomeScreen* self = ctx->first;
                    const std::string targetStr = ctx->second;
                    const fs::path targetPath(srb::util::utf8(targetStr));
                    if (WorkspaceManager::isValidWorkspaceFolder(targetPath)) {
                        self->showStatusNotice("");
                        if (self->control) {
                            self->control->openWorkspaceFolder(targetPath);
                        }
                    } else {
                        if (self->control && self->control->getSettings()) {
                            self->control->getSettings()->removeRecentWorkspace(targetStr);
                        }
                        self->refreshWorkspaceCards();
                        self->showStatusNotice(
                                FS(_F("Workspace folder not found and removed from list: {1}") % targetStr));
                    }
                }),
                new WorkspaceCardCtx(this, pathStr),
                +[](gpointer d, GClosure*) { delete static_cast<WorkspaceCardCtx*>(d); }, GConnectFlags(0));

        GtkWidget* removeBtn = gtk_button_new_with_label("×");
        gtk_button_set_relief(GTK_BUTTON(removeBtn), GTK_RELIEF_NONE);
        gtk_widget_set_valign(removeBtn, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(removeBtn, "sersif-welcome-ws-remove");
        gtk_widget_set_tooltip_text(removeBtn, _("Remove from Recent Workspaces"));
        g_signal_connect_data(
                removeBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    auto* ctx = static_cast<WorkspaceCardCtx*>(data);
                    if (!ctx || !ctx->first) {
                        return;
                    }
                    WelcomeScreen* self = ctx->first;
                    if (self->control && self->control->getSettings()) {
                        self->control->getSettings()->removeRecentWorkspace(ctx->second);
                    }
                    self->refreshWorkspaceCards();
                }),
                new WorkspaceCardCtx(this, pathStr),
                +[](gpointer d, GClosure*) { delete static_cast<WorkspaceCardCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(card), removeBtn);

        gtk_box_append(GTK_BOX(this->workspacesListBox), card);
    }

    if (this->showMoreBtn) {
        if (total > INITIAL_VISIBLE_WORKSPACES) {
            gtk_button_set_label(GTK_BUTTON(this->showMoreBtn),
                                 this->showAllWorkspaces ? _("Show Less") : _("Show More..."));
            gtk_widget_show(this->showMoreBtn);
        } else {
            this->showAllWorkspaces = false;
            gtk_widget_hide(this->showMoreBtn);
        }
    }

    gtk_widget_show_all(this->workspacesListBox);
}

void WelcomeScreen::refresh() {
    if (this->backBtn) {
        gtk_widget_set_visible(this->backBtn, isDismissible() ? TRUE : FALSE);
    }

    if (this->noticeBox && this->noticeLbl) {
        if (this->statusNoticeText.empty()) {
            gtk_widget_hide(this->noticeBox);
        } else {
            gtk_label_set_text(GTK_LABEL(this->noticeLbl), this->statusNoticeText.c_str());
            gtk_widget_show(this->noticeLbl);
            gtk_widget_show(this->noticeBox);
        }
    }

    refreshWorkspaceCards();

    if (this->autoOpenCheck && this->control && this->control->getSettings()) {
        this->updatingUi = true;
        gtk_toggle_button_set_active(
                GTK_TOGGLE_BUTTON(this->autoOpenCheck),
                this->control->getSettings()->isAutoOpenLastWorkspace() ? TRUE : FALSE);
        this->updatingUi = false;
    }
}

void WelcomeScreen::show() {
    if (!this->rootBox) {
        return;
    }
    refresh();
    gtk_widget_show(this->rootBox);
    if (this->primaryBtn && gtk_widget_get_can_focus(this->primaryBtn)) {
        gtk_widget_grab_focus(this->primaryBtn);
    }
}

void WelcomeScreen::hide() {
    if (this->rootBox) {
        gtk_widget_hide(this->rootBox);
    }
    this->statusNoticeText.clear();
    if (this->noticeBox) {
        gtk_widget_hide(this->noticeBox);
    }
}

bool WelcomeScreen::isVisible() const { return this->rootBox && gtk_widget_get_visible(this->rootBox); }

bool WelcomeScreen::isDismissible() const {
    if (!this->control) {
        return false;
    }
    const bool hasWorkspace = this->control->getSettings() && this->control->getSettings()->hasSelectedWorkspace();
    return hasWorkspace || this->control->hasActiveDismissibleBoard();
}

void WelcomeScreen::showStatusNotice(const std::string& message) {
    this->statusNoticeText = message;
    if (!this->noticeBox || !this->noticeLbl) {
        return;
    }
    if (message.empty()) {
        gtk_label_set_text(GTK_LABEL(this->noticeLbl), "");
        gtk_widget_hide(this->noticeBox);
    } else {
        gtk_label_set_text(GTK_LABEL(this->noticeLbl), message.c_str());
        gtk_widget_show(this->noticeLbl);
        gtk_widget_show(this->noticeBox);
    }
}

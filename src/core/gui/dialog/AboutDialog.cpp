/*
 * Sersif Board
 *
 * The about dialog
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include "AboutDialog.h"

#include <gtk/gtk.h>

#include "gui/Builder.h"
#include "gui/GladeSearchpath.h"
#include "util/PlaceholderString.h"  // for PlaceholderString
#include "util/StringUtils.h"        // for char_cast
#include "util/gtk4_helper.h"        // for gtk_box_append, gtk_widget_add_css_class
#include "util/i18n.h"               // for _

#include "config-git.h"  // for GIT_COMMIT_ID
#include "config.h"      // for PROJECT_VERSION

constexpr auto UI_FILE = "about.glade";
constexpr auto UI_DIALOG_NAME = "aboutDialog";
constexpr auto WEBSITE = "https://ridasersif.github.io/sersifBoard/";

static void loadScaledPixmap(GladeSearchpath* gladeSearchPath, GtkWidget* imageWidget, const char* filename, int size) {
    if (!gladeSearchPath || !imageWidget) {
        return;
    }
    auto path = gladeSearchPath->findFile("pixmaps", filename);
    if (path.empty()) {
        return;
    }
    GError* err = nullptr;
    if (GdkPixbuf* pix =
                gdk_pixbuf_new_from_file_at_scale(char_cast(path.u8string().c_str()), size, size, TRUE, &err)) {
        gtk_image_set_from_pixbuf(GTK_IMAGE(imageWidget), pix);
        g_object_unref(pix);
    }
    if (err) {
        g_error_free(err);
    }
}

static GtkWindow* constructWindow(GladeSearchpath* gladeSearchPath) {
    Builder builder(gladeSearchPath, UI_FILE);
    GtkWindow* window = GTK_WINDOW(builder.get(UI_DIALOG_NAME));

    gtk_label_set_text(GTK_LABEL(builder.get("lbVersionBadge")), ("v" + std::string{PROJECT_VERSION}).c_str());
    auto licenseMarkup = FS(FORMAT_STR("<small>Sersif Académie · {1} · {2}</small>") % _("Closed Source") %
                            _("All Rights Reserved"));
    gtk_label_set_markup(GTK_LABEL(builder.get("lbPrivateUse")), licenseMarkup.c_str());

    auto insertPropertyKey = [](GtkGrid* grid, std::string&& str, gint top) {
        auto widget = gtk_label_new(nullptr);
        gtk_label_set_markup(GTK_LABEL(widget), str.insert(0, "<b>").append("</b>").c_str());
        gtk_widget_set_halign(widget, GtkAlign::GTK_ALIGN_START);
        gtk_widget_add_css_class(widget, "sersif-about-meta-key");
        gtk_widget_add_css_class(widget, "sersif-about-muted");
        gtk_grid_attach(grid, widget, 0, top, 1, 1);
    };

    auto insertPropertyValue = [](GtkGrid* grid, std::string const& str, gint top) {
        auto widget = gtk_label_new(str.c_str());
        gtk_widget_set_halign(widget, GtkAlign::GTK_ALIGN_START);
        gtk_widget_add_css_class(widget, "sersif-about-meta-val");
        gtk_grid_attach(grid, widget, 1, top, 1, 1);
    };

    auto infoGrid = GTK_GRID(builder.get("versionInfoGrid"));

    insertPropertyKey(infoGrid, _("Version"), 0);
    insertPropertyValue(infoGrid, PROJECT_VERSION, 0);

    insertPropertyKey(infoGrid, _("Built on"), 1);
    insertPropertyValue(infoGrid, __DATE__ ", " __TIME__, 1);

    insertPropertyKey(infoGrid, _("GTK Version"), 2);
    auto gtkVersion =
            FS(FORMAT_STR("{1}.{2}.{3}") % gtk_get_major_version() % gtk_get_minor_version() % gtk_get_micro_version());
    insertPropertyValue(infoGrid, gtkVersion, 2);

    auto const gitCommitId = std::string{GIT_COMMIT_ID};
    if (!gitCommitId.empty()) {
        insertPropertyKey(infoGrid, _("Git commit"), 3);
        insertPropertyValue(infoGrid, gitCommitId.c_str(), 3);
    }

    auto* websiteBox = GTK_BOX(builder.get("vboxWebsite"));
    GtkWidget* websiteBtn = gtk_link_button_new_with_label(WEBSITE, _("Visit Official Website"));
    gtk_widget_add_css_class(websiteBtn, "sersif-about-link-btn");
    gtk_widget_set_halign(websiteBtn, GtkAlign::GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(websiteBtn, TRUE);
    gtk_widget_set_tooltip_text(websiteBtn, WEBSITE);
    gtk_box_append(websiteBox, websiteBtn);

    GtkWidget* websiteUrl = gtk_label_new(WEBSITE);
    gtk_widget_add_css_class(websiteUrl, "sersif-about-url");
    gtk_widget_add_css_class(websiteUrl, "sersif-about-muted");
    gtk_widget_set_halign(websiteUrl, GtkAlign::GTK_ALIGN_START);
    gtk_box_append(websiteBox, websiteUrl);

    loadScaledPixmap(gladeSearchPath, builder.get("SersifIcon"), "ma.sersifacademie.sersifboard.svg", 76);
    loadScaledPixmap(gladeSearchPath, builder.get("imgCreatorAvatar"), "rida-sersif-avatar.png", 96);

    g_signal_connect_swapped(GTK_BUTTON(builder.get("closebutton")), "clicked", G_CALLBACK(gtk_window_close), window);

#if GTK_MAJOR_VERSION == 3
    // Widgets are visible by default in gtk4
    gtk_widget_show_all(builder.get("dialog-main-box"));
#endif
    return window;
}

srb::popup::AboutDialog::AboutDialog(GladeSearchpath* gladeSearchPath): window(constructWindow(gladeSearchPath)) {}

srb::popup::AboutDialog::~AboutDialog() = default;

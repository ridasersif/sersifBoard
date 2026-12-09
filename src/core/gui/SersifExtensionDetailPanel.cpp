#include "SersifExtensionDetailPanel.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <pango/pango.h>

#include "control/Control.h"
#include "plugin/Plugin.h"
#include "util/gtk4_helper.h"

namespace {

GtkWidget* makeDetailIcon(const std::string& localIconPath) {
    if (!localIconPath.empty()) {
        GError* err = nullptr;
        GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_size(localIconPath.c_str(), 64, 64, &err);
        if (pb) {
            GtkWidget* img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            return img;
        }
        if (err) {
            g_error_free(err);
        }
    }
    GtkWidget* fallback = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(fallback), 56);
    return fallback;
}

template <typename Fn>
void connectClick(GtkWidget* btn, Fn&& fn) {
    using FnType = std::decay_t<Fn>;
    auto* heapFn = new FnType(std::forward<Fn>(fn));
    g_signal_connect_data(
            btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
}

template <typename Fn>
void connectMenuActivate(GtkWidget* item, Fn&& fn) {
    using FnType = std::decay_t<Fn>;
    auto* heapFn = new FnType(std::forward<Fn>(fn));
    g_signal_connect_data(
            item, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
}

std::string formatInlineMarkdownToPango(const std::string& raw) {
    gchar* escapedRaw = g_markup_escape_text(raw.c_str(), -1);
    std::string s = escapedRaw ? escapedRaw : "";
    g_free(escapedRaw);

    std::string out;
    out.reserve(s.size() + 32);
    size_t i = 0;
    while (i < s.size()) {
        if (i + 1 < s.size() && s[i] == '*' && s[i + 1] == '*') {
            size_t end = s.find("**", i + 2);
            if (end != std::string::npos) {
                out += "<b>";
                out.append(s, i + 2, end - (i + 2));
                out += "</b>";
                i = end + 2;
                continue;
            }
        }
        if (s[i] == '`') {
            size_t end = s.find('`', i + 1);
            if (end != std::string::npos) {
                out += "<span foreground=\"#38bdf8\" font_family=\"monospace\">";
                out.append(s, i + 1, end - (i + 1));
                out += "</span>";
                i = end + 1;
                continue;
            }
        }
        out.push_back(s[i]);
        ++i;
    }
    return out;
}

void renderReadmeMarkdown(GtkWidget* box, const std::string& md) {
    std::istringstream iss(md);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (line.rfind("# ", 0) == 0) {
            GtkWidget* lbl = gtk_label_new(nullptr);
            std::string pango = formatInlineMarkdownToPango(line.substr(2));
            gtk_label_set_markup(GTK_LABEL(lbl), pango.c_str());
            gtk_widget_add_css_class(lbl, "sersif-ext-readme-h1");
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(box), lbl);
        } else if (line.rfind("## ", 0) == 0) {
            GtkWidget* lbl = gtk_label_new(nullptr);
            std::string pango = formatInlineMarkdownToPango(line.substr(3));
            gtk_label_set_markup(GTK_LABEL(lbl), pango.c_str());
            gtk_widget_add_css_class(lbl, "sersif-ext-readme-h2");
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(box), lbl);
        } else if (line.rfind("> ", 0) == 0) {
            std::string body = line.substr(2);
            const char* calloutCls = "sersif-ext-callout-info";
            if (body.rfind("[TIP] ", 0) == 0) {
                calloutCls = "sersif-ext-callout-tip";
                body = body.substr(6);
            } else if (body.rfind("[SUCCESS] ", 0) == 0) {
                calloutCls = "sersif-ext-callout-success";
                body = body.substr(10);
            } else if (body.rfind("[INFO] ", 0) == 0) {
                calloutCls = "sersif-ext-callout-info";
                body = body.substr(7);
            }
            GtkWidget* callout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
            gtk_widget_add_css_class(callout, "sersif-ext-readme-callout");
            gtk_widget_add_css_class(callout, calloutCls);
            GtkWidget* lbl = gtk_label_new(nullptr);
            std::string pango = formatInlineMarkdownToPango(body);
            gtk_label_set_markup(GTK_LABEL(lbl), pango.c_str());
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(callout), lbl);
            gtk_box_append(GTK_BOX(box), callout);
        } else if (line.rfind("- ", 0) == 0) {
            GtkWidget* lbl = gtk_label_new(nullptr);
            std::string pango = "<span foreground=\"#38bdf8\">•</span>  " + formatInlineMarkdownToPango(line.substr(2));
            gtk_label_set_markup(GTK_LABEL(lbl), pango.c_str());
            gtk_widget_add_css_class(lbl, "sersif-ext-detail-desc");
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(box), lbl);
        } else {
            GtkWidget* lbl = gtk_label_new(nullptr);
            std::string pango = formatInlineMarkdownToPango(line);
            gtk_label_set_markup(GTK_LABEL(lbl), pango.c_str());
            gtk_widget_add_css_class(lbl, "sersif-ext-detail-desc");
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(box), lbl);
        }
    }
}

}  // namespace

SersifExtensionDetailPanel::SersifExtensionDetailPanel(Control* control, Callbacks callbacks):
        control(control), callbacks(std::move(callbacks)) {
    this->rootScroll = gtk_scrolled_window_new();
    gtk_widget_set_name(this->rootScroll, "sersifExtDetailPanel");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->rootScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(this->rootScroll, TRUE);
    gtk_widget_set_vexpand(this->rootScroll, TRUE);

    this->contentWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(this->contentWrap, "sersif-ext-detail-inner");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(this->rootScroll), this->contentWrap);
    gtk_widget_show_all(this->rootScroll);
    gtk_widget_hide(this->rootScroll);
}

GtkWidget* SersifExtensionDetailPanel::getWidget() const { return this->rootScroll; }

const std::string& SersifExtensionDetailPanel::getCurrentTitle() const { return this->currentTitle; }

const std::string& SersifExtensionDetailPanel::getCurrentId() const { return this->currentId; }

void SersifExtensionDetailPanel::showExtension(const sersif::service::MarketplaceExtension* marketExt,
                                               Plugin* installedPlugin, bool isInstalling, bool userRemovable) {
    rebuildContent(marketExt, installedPlugin, isInstalling, userRemovable);
    gtk_widget_show_all(this->rootScroll);
}

void SersifExtensionDetailPanel::rebuildContent(const sersif::service::MarketplaceExtension* marketExt,
                                                Plugin* installedPlugin, bool isInstalling, bool userRemovable) {
    GList* children = gtk_container_get_children(GTK_CONTAINER(this->contentWrap));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_container_remove(GTK_CONTAINER(this->contentWrap), GTK_WIDGET(l->data));
    }
    g_list_free(children);

    std::string id = marketExt ? marketExt->id : (installedPlugin ? installedPlugin->getName() : "");
    std::string title = marketExt ? marketExt->name : (installedPlugin ? installedPlugin->getName() : "Extension");
    std::string version =
            marketExt ? marketExt->version : (installedPlugin ? installedPlugin->getVersion() : "1.0.0");
    std::string author =
            marketExt ? marketExt->author : (installedPlugin ? installedPlugin->getAuthor() : "Sersif Académie");
    std::string desc =
            marketExt ? marketExt->description : (installedPlugin ? installedPlugin->getDescription() : "");
    std::string category = marketExt ? marketExt->category : "Plugin Lua";
    std::string iconPath = marketExt ? marketExt->localIconPath : "";

    this->currentId = id;
    this->currentTitle = title;

    // 1. Top return bar
    GtkWidget* topBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(topBar, "sersif-ext-detail-topbar");

    GtkWidget* backBtn = gtk_button_new_with_label("←  Retour au tableau");
    gtk_widget_set_can_focus(backBtn, FALSE);
    gtk_widget_add_css_class(backBtn, "sersif-ext-back-btn");
    connectClick(backBtn, [this]() {
        if (this->callbacks.onCloseRequested) {
            this->callbacks.onCloseRequested();
        }
    });
    gtk_box_append(GTK_BOX(topBar), backBtn);

    GtkWidget* pathHint = gtk_label_new(("Extension • " + id).c_str());
    gtk_widget_add_css_class(pathHint, "sersif-ext-detail-sub");
    gtk_widget_set_halign(pathHint, GTK_ALIGN_START);
    gtk_widget_set_hexpand(pathHint, TRUE);
    gtk_box_append(GTK_BOX(topBar), pathHint);
    gtk_box_append(GTK_BOX(this->contentWrap), topBar);

    // 2. Hero card (Icon + Title + Stats + Install/Uninstall/Toggle buttons)
    GtkWidget* hero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    gtk_widget_add_css_class(hero, "sersif-ext-detail-hero");
    gtk_box_append(GTK_BOX(hero), makeDetailIcon(iconPath));

    GtkWidget* heroCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_hexpand(heroCol, TRUE);

    GtkWidget* titleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* titleLbl = gtk_label_new(title.c_str());
    gtk_widget_add_css_class(titleLbl, "sersif-ext-detail-title");
    gtk_widget_set_halign(titleLbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(titleRow), titleLbl);

    if (!category.empty()) {
        GtkWidget* catLbl = gtk_label_new(category.c_str());
        gtk_widget_add_css_class(catLbl, "sersif-git-ref-pill");
        gtk_widget_set_valign(catLbl, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(titleRow), catLbl);
    }
    gtk_box_append(GTK_BOX(heroCol), titleRow);

    std::ostringstream sub;
    sub << author << "   •   v" << version;
    if (marketExt) {
        if (marketExt->rating > 0.0) {
            sub << "   •   ★ " << std::fixed << std::setprecision(1) << marketExt->rating;
        }
        if (marketExt->downloads > 0) {
            sub << "   •   ☁ " << marketExt->downloads << " téléchargements";
        }
        if (marketExt->sizeBytes > 0) {
            sub << "   •   " << std::fixed << std::setprecision(1)
                << (static_cast<double>(marketExt->sizeBytes) / 1024.0) << " KB";
        }
    }
    GtkWidget* subLbl = gtk_label_new(sub.str().c_str());
    gtk_widget_add_css_class(subLbl, "sersif-ext-detail-sub");
    gtk_widget_set_halign(subLbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(heroCol), subLbl);

    GtkWidget* btnRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(btnRow, 6);

    const bool isInstalled = (installedPlugin != nullptr);
    const bool hasUpdate =
            isInstalled && marketExt && !installedPlugin->getVersion().empty() &&
            installedPlugin->getVersion() != marketExt->version;

    if ((!isInstalled || hasUpdate) && marketExt) {
        sersif::service::MarketplaceExtension extCopy = *marketExt;
        const char* label = isInstalling ? "Installation en cours..." : (hasUpdate ? "Mettre à jour" : "Install");
        GtkWidget* instBtn = gtk_button_new_with_label(label);
        gtk_widget_set_can_focus(instBtn, FALSE);
        gtk_widget_set_sensitive(instBtn, !isInstalling);
        gtk_widget_add_css_class(instBtn, "sersif-ext-install-btn");
        connectClick(instBtn, [this, extCopy]() {
            if (this->callbacks.onInstall) {
                this->callbacks.onInstall(extCopy);
            }
        });
        gtk_box_append(GTK_BOX(btnRow), instBtn);
    }

    if (isInstalled) {
        const bool enabled = installedPlugin->isEnabled();
        auto& entries = installedPlugin->getMenuEntries();
        if (enabled && !entries.empty()) {
            std::string runLbl = (entries.size() == 1) ? ("▶ " + entries[0].label) : "▶ Utiliser ▾";
            GtkWidget* runBtn = gtk_button_new_with_label(runLbl.c_str());
            gtk_widget_set_can_focus(runBtn, FALSE);
            gtk_widget_add_css_class(runBtn, "sersif-ext-install-btn");
            connectClick(runBtn, [this, installedPlugin, runBtn]() {
                auto& ents = installedPlugin->getMenuEntries();
                if (ents.size() == 1) {
                    if (this->callbacks.onExecuteAction) {
                        this->callbacks.onExecuteAction(installedPlugin, &ents[0]);
                    }
                    return;
                }
                GtkWidget* menu = gtk_menu_new();
                for (auto& me: ents) {
                    GtkWidget* item = gtk_menu_item_new_with_label(me.label.c_str());
                    MenuEntry* mePtr = &me;
                    connectMenuActivate(item, [this, installedPlugin, mePtr]() {
                        if (this->callbacks.onExecuteAction) {
                            this->callbacks.onExecuteAction(installedPlugin, mePtr);
                        }
                    });
                    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
                }
                gtk_widget_show_all(menu);
                gtk_menu_popup_at_widget(GTK_MENU(menu), runBtn, GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, nullptr);
            });
            gtk_box_append(GTK_BOX(btnRow), runBtn);
        }

        GtkWidget* instBadge = gtk_label_new("✓ Installée");
        gtk_widget_add_css_class(instBadge, "sersif-ext-installed-pill");
        gtk_box_append(GTK_BOX(btnRow), instBadge);

        std::string pName = installedPlugin->getName();
        GtkWidget* toggleBtn = gtk_button_new_with_label(enabled ? "Désactiver" : "Activer");
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_add_css_class(toggleBtn, "sersif-ext-back-btn");
        connectClick(toggleBtn, [this, pName, enabled]() {
            if (this->callbacks.onToggleEnabled) {
                this->callbacks.onToggleEnabled(pName, !enabled);
            }
        });
        gtk_box_append(GTK_BOX(btnRow), toggleBtn);

        if (userRemovable) {
            GtkWidget* delBtn = gtk_button_new_with_label("🗑 Désinstaller");
            gtk_widget_set_can_focus(delBtn, FALSE);
            gtk_widget_add_css_class(delBtn, "sersif-ext-back-btn");
            connectClick(delBtn, [this, pName, title]() {
                if (this->callbacks.onUninstall) {
                    this->callbacks.onUninstall(pName, title);
                }
            });
            gtk_box_append(GTK_BOX(btnRow), delBtn);
        }
    }

    gtk_box_append(GTK_BOX(heroCol), btnRow);
    gtk_box_append(GTK_BOX(hero), heroCol);
    gtk_box_append(GTK_BOX(this->contentWrap), hero);

    // 2.5 Visual Preview Banner (SVG/PNG showcase image)
    if (marketExt && !marketExt->localPreviewPath.empty()) {
        GError* pErr = nullptr;
        GdkPixbuf* prevPb = gdk_pixbuf_new_from_file_at_size(marketExt->localPreviewPath.c_str(), 760, 210, &pErr);
        if (prevPb) {
            GtkWidget* prevWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
            gtk_widget_add_css_class(prevWrap, "sersif-ext-preview-wrap");
            GtkWidget* prevImg = gtk_image_new_from_pixbuf(prevPb);
            gtk_widget_set_halign(prevImg, GTK_ALIGN_START);
            g_object_unref(prevPb);
            gtk_box_append(GTK_BOX(prevWrap), prevImg);
            gtk_box_append(GTK_BOX(this->contentWrap), prevWrap);
        }
        if (pErr) {
            g_error_free(pErr);
        }
    }

    // 3. Actions section grouped cleanly by parentPath (when tools exist)
    if (isInstalled && installedPlugin->isEnabled() && !installedPlugin->getMenuEntries().empty()) {
        GtkWidget* actCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        gtk_widget_add_css_class(actCard, "sersif-ext-detail-card");

        GtkWidget* hdr = gtk_label_new("Outils disponibles (cliquer pour insérer directement sur le tableau)");
        gtk_widget_add_css_class(hdr, "sersif-ext-detail-sec-hdr");
        gtk_widget_set_halign(hdr, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(actCard), hdr);

        std::vector<std::string> groupOrder;
        std::vector<std::pair<std::string, std::vector<MenuEntry*>>> grouped;
        for (auto& entry: installedPlugin->getMenuEntries()) {
            std::string grp = entry.parentPath.empty() ? "Général" : entry.parentPath;
            auto it = std::find(groupOrder.begin(), groupOrder.end(), grp);
            if (it == groupOrder.end()) {
                groupOrder.push_back(grp);
                grouped.emplace_back(grp, std::vector<MenuEntry*>{&entry});
            } else {
                size_t idx = static_cast<size_t>(it - groupOrder.begin());
                grouped[idx].second.push_back(&entry);
            }
        }

        for (auto& [grpName, entries]: grouped) {
            if (grouped.size() > 1 || grpName != "Général") {
                GtkWidget* grpLbl = gtk_label_new(grpName.c_str());
                gtk_widget_add_css_class(grpLbl, "sersif-ext-detail-sub");
                gtk_widget_set_halign(grpLbl, GTK_ALIGN_START);
                gtk_widget_set_margin_top(grpLbl, 4);
                gtk_box_append(GTK_BOX(actCard), grpLbl);
            }

            GtkWidget* flow = gtk_flow_box_new();
            gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
            gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 8);
            gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 8);

            for (MenuEntry* mePtr: entries) {
                GtkWidget* actBtn = gtk_button_new_with_label(("▶  " + mePtr->label).c_str());
                gtk_widget_set_can_focus(actBtn, FALSE);
                gtk_widget_add_css_class(actBtn, "sersif-ext-action-card-btn");
                Plugin* pRaw = installedPlugin;
                connectClick(actBtn, [this, pRaw, mePtr]() {
                    if (this->callbacks.onExecuteAction) {
                        this->callbacks.onExecuteAction(pRaw, mePtr);
                    }
                });
                gtk_flow_box_insert(GTK_FLOW_BOX(flow), actBtn, -1);
            }
            gtk_box_append(GTK_BOX(actCard), flow);
        }

        gtk_box_append(GTK_BOX(this->contentWrap), actCard);
    }

    // 4. Colorful README.md / Overview & Technical Details card
    GtkWidget* infoCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(infoCard, "sersif-ext-detail-card");

    if (marketExt && !marketExt->readmeMarkdown.empty()) {
        renderReadmeMarkdown(infoCard, marketExt->readmeMarkdown);
    } else {
        GtkWidget* descHdr = gtk_label_new("Présentation & Description");
        gtk_widget_add_css_class(descHdr, "sersif-ext-detail-sec-hdr");
        gtk_widget_set_halign(descHdr, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(infoCard), descHdr);

        std::string mainBody = desc.empty() ? "Aucune description supplémentaire." : desc;
        GtkWidget* descLbl = gtk_label_new(mainBody.c_str());
        gtk_widget_add_css_class(descLbl, "sersif-ext-detail-desc");
        gtk_label_set_line_wrap(GTK_LABEL(descLbl), TRUE);
        gtk_widget_set_halign(descLbl, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(infoCard), descLbl);
    }

    if (marketExt && !marketExt->tags.empty()) {
        GtkWidget* tagsRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        for (const auto& t: marketExt->tags) {
            GtkWidget* tagPill = gtk_label_new(("#" + t).c_str());
            gtk_widget_add_css_class(tagPill, "sersif-ext-tag-pill");
            gtk_box_append(GTK_BOX(tagsRow), tagPill);
        }
        gtk_box_append(GTK_BOX(infoCard), tagsRow);
    }

    std::string metaDetails = "Identifiant : " + id + "   •   Format : Plugin Lua Sersif Board";
    if (marketExt && !marketExt->packageUrl.empty()) {
        metaDetails += "\nPaquet : " + marketExt->packageUrl;
    }
    if (marketExt && !marketExt->sha256.empty()) {
        metaDetails += "\nSHA-256 : " + marketExt->sha256.substr(0, 16) + "…";
    }
    GtkWidget* techLbl = gtk_label_new(metaDetails.c_str());
    gtk_widget_add_css_class(techLbl, "sersif-ext-detail-sub");
    gtk_label_set_line_wrap(GTK_LABEL(techLbl), TRUE);
    gtk_widget_set_halign(techLbl, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(infoCard), techLbl);

    gtk_box_append(GTK_BOX(this->contentWrap), infoCard);
}

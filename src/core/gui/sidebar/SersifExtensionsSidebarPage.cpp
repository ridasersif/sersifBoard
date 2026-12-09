#include "SersifExtensionsSidebarPage.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <utility>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <pango/pango.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "gui/MainWindow.h"
#include "gui/SersifExtensionDetailPanel.h"
#include "plugin/Plugin.h"
#include "plugin/PluginController.h"
#include "util/PathUtil.h"
#include "util/XojMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace {

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool containsInsensitive(const std::string& haystack, const std::string& needleLower) {
    if (needleLower.empty()) {
        return true;
    }
    return toLowerAscii(haystack).find(needleLower) != std::string::npos;
}

std::string formatDownloads(int d) {
    if (d >= 1000) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(d) / 1000.0) << "K";
        return oss.str();
    }
    return std::to_string(d);
}

GtkWidget* makeExtIconBtn(const char* labelText, const char* tooltip, auto&& fn) {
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

GtkWidget* makeExtensionThumbnail(const std::string& localIconPath) {
    if (!localIconPath.empty()) {
        GError* err = nullptr;
        GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_size(localIconPath.c_str(), 34, 34, &err);
        if (pb) {
            GtkWidget* img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            gtk_widget_set_valign(img, GTK_ALIGN_START);
            return img;
        }
        if (err) {
            g_error_free(err);
        }
    }
    GtkWidget* fallback = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_DND);
    gtk_image_set_pixel_size(GTK_IMAGE(fallback), 30);
    gtk_widget_set_valign(fallback, GTK_ALIGN_START);
    return fallback;
}

bool isUnderDirectory(const fs::path& candidate, const fs::path& parent) {
    std::error_code ec;
    fs::path c = fs::weakly_canonical(candidate, ec);
    fs::path p = fs::weakly_canonical(parent, ec);
    if (c.empty() || p.empty()) {
        return false;
    }
    return c.parent_path() == p;
}

struct ExecItem {
    Plugin* pl = nullptr;
    MenuEntry* me = nullptr;
};

void onExecPluginItem(GtkMenuItem*, gpointer ed) {
    auto* x = static_cast<ExecItem*>(ed);
    if (x && x->pl && x->me) {
        x->pl->executeMenuEntry(x->me);
    }
}

template <typename Fn>
void connectBtnClick(GtkWidget* btn, Fn&& fn) {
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

}  // namespace

SersifExtensionsSidebarPage::SersifExtensionsSidebarPage(Control* control):
        AbstractSidebarPage(control), marketplaceService(std::make_unique<sersif::service::MarketplaceService>()) {
    buildUi();
}

SersifExtensionsSidebarPage::~SersifExtensionsSidebarPage() { this->marketplaceService.reset(); }

void SersifExtensionsSidebarPage::buildUi() {
    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(this->rootBox, "sersifExtSidebarRoot");
    gtk_widget_add_css_class(this->rootBox, "sersif-vs-sidebar");
    gtk_widget_set_size_request(this->rootBox, 190, -1);

    // Title row ("Extensions" + Refresh + URL settings)
    GtkWidget* topTitleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(topTitleRow, "sersif-vs-view-titlebar");

    GtkWidget* topLbl = gtk_label_new("Extensions");
    gtk_widget_set_halign(topLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(topLbl, TRUE);
    gtk_widget_add_css_class(topLbl, "sersif-vs-view-title");
    gtk_box_append(GTK_BOX(topTitleRow), topLbl);

    this->spinnerWidget = gtk_spinner_new();
    gtk_widget_set_no_show_all(this->spinnerWidget, TRUE);
    gtk_widget_hide(this->spinnerWidget);
    gtk_box_append(GTK_BOX(topTitleRow), this->spinnerWidget);

    gtk_box_append(GTK_BOX(topTitleRow),
                   makeExtIconBtn("↻", "Actualiser le Marketplace", [this]() { this->refreshMarketplace(); }));
    gtk_box_append(GTK_BOX(topTitleRow),
                   makeExtIconBtn("⚙", "Configurer l'URL du Marketplace", [this]() { this->toggleUrlConfigBar(); }));
    gtk_box_append(GTK_BOX(this->rootBox), topTitleRow);

    // Collapsible Marketplace URL Config Bar (hidden by default)
    this->urlBarBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(this->urlBarBox, "sersif-ext-url-bar");
    gtk_widget_set_no_show_all(this->urlBarBox, TRUE);

    GtkWidget* urlHint = gtk_label_new("URL du catalogue (HTTP/HTTPS ou dossier local) :");
    gtk_widget_set_halign(urlHint, GTK_ALIGN_START);
    gtk_widget_add_css_class(urlHint, "sersif-ext-url-hint");
    gtk_box_append(GTK_BOX(this->urlBarBox), urlHint);

    GtkWidget* urlRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    this->urlEntry = gtk_entry_new();
    gtk_widget_set_hexpand(this->urlEntry, TRUE);
    gtk_widget_add_css_class(this->urlEntry, "sersif-git-commit-entry");
    if (this->control && this->control->getSettings()) {
        gtk_entry_set_text(GTK_ENTRY(this->urlEntry),
                           this->control->getSettings()->getSersifMarketplaceUrl().c_str());
    }
    g_signal_connect_swapped(this->urlEntry, "activate",
                             G_CALLBACK(+[](SersifExtensionsSidebarPage* self) { self->onApplyMarketplaceUrl(); }),
                             this);
    gtk_box_append(GTK_BOX(urlRow), this->urlEntry);
    gtk_box_append(GTK_BOX(urlRow),
                   makeExtIconBtn("📁", "Choisir un dossier Marketplace local...",
                                  [this]() { this->onBrowseLocalCatalog(); }));
    gtk_box_append(GTK_BOX(urlRow),
                   makeExtIconBtn("✓", "Appliquer et recharger", [this]() { this->onApplyMarketplaceUrl(); }));
    gtk_box_append(GTK_BOX(this->urlBarBox), urlRow);
    gtk_box_append(GTK_BOX(this->rootBox), this->urlBarBox);

    // Search input (clean VS Code style)
    GtkWidget* searchWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(searchWrap, "sersif-ext-search-wrap");

    this->searchEntry = gtk_entry_new();
    gtk_widget_add_css_class(this->searchEntry, "sersif-ext-search-entry");
    gtk_entry_set_placeholder_text(GTK_ENTRY(this->searchEntry), "Search Extensions in Market...");
    g_signal_connect_swapped(this->searchEntry, "changed",
                             G_CALLBACK(+[](SersifExtensionsSidebarPage* self) { self->rebuildLists(); }), this);
    gtk_box_append(GTK_BOX(searchWrap), this->searchEntry);
    gtk_box_append(GTK_BOX(this->rootBox), searchWrap);

    // Inline feedback banner
    this->statusBanner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(this->statusBanner, "sersif-git-banner");
    gtk_widget_set_no_show_all(this->statusBanner, TRUE);
    this->statusBannerLbl = gtk_label_new("");
    gtk_widget_set_halign(this->statusBannerLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(this->statusBannerLbl, TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(this->statusBannerLbl), TRUE);
    gtk_box_append(GTK_BOX(this->statusBanner), this->statusBannerLbl);
    gtk_box_append(GTK_BOX(this->statusBanner),
                   makeExtIconBtn("✕", "Fermer", [this]() { gtk_widget_hide(this->statusBanner); }));
    gtk_box_append(GTK_BOX(this->rootBox), this->statusBanner);

    // Scrolled content container (Installed + Marketplace)
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);

    GtkWidget* listWrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(listWrap, "sersif-ext-lists-wrap");

    // 1. Installed section
    {
        GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(hdr, "sersif-git-sec-hdr");
        GtkWidget* toggleBtn = gtk_button_new();
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_hexpand(toggleBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

        GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        this->installedChevronLbl = gtk_label_new("▾");
        gtk_widget_add_css_class(this->installedChevronLbl, "sersif-vs-chevron");
        GtkWidget* title = gtk_label_new("Installed");
        gtk_widget_add_css_class(title, "sersif-git-sec-title");
        gtk_box_append(GTK_BOX(inner), this->installedChevronLbl);
        gtk_box_append(GTK_BOX(inner), title);
        gtk_button_set_child(GTK_BUTTON(toggleBtn), inner);
        g_signal_connect_swapped(toggleBtn, "clicked", G_CALLBACK(+[](SersifExtensionsSidebarPage* self) {
                                     self->installedExpanded = !self->installedExpanded;
                                     gtk_label_set_text(GTK_LABEL(self->installedChevronLbl),
                                                        self->installedExpanded ? "▾" : "▸");
                                     if (GtkWidget* sc = gtk_widget_get_ancestor(self->installedListBox,
                                                                                 GTK_TYPE_SCROLLED_WINDOW)) {
                                         gtk_widget_set_visible(sc, self->installedExpanded);
                                     }
                                     gtk_widget_set_visible(self->installedListBox, self->installedExpanded);
                                 }),
                                 this);

        this->installedCountLbl = gtk_label_new("0");
        gtk_widget_add_css_class(this->installedCountLbl, "sersif-git-count-pill");
        gtk_box_append(GTK_BOX(hdr), toggleBtn);
        gtk_box_append(GTK_BOX(hdr), this->installedCountLbl);
        gtk_box_append(GTK_BOX(listWrap), hdr);

        this->installedListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget* installedScroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(installedScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(installedScroll), TRUE);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(installedScroll), 195);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(installedScroll), this->installedListBox);
        gtk_box_append(GTK_BOX(listWrap), installedScroll);
    }

    // 2. Marketplace section
    {
        GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_add_css_class(hdr, "sersif-git-sec-hdr");
        GtkWidget* toggleBtn = gtk_button_new();
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_hexpand(toggleBtn, TRUE);
        gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

        GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        this->marketChevronLbl = gtk_label_new("▾");
        gtk_widget_add_css_class(this->marketChevronLbl, "sersif-vs-chevron");
        GtkWidget* title = gtk_label_new("Marketplace");
        gtk_widget_add_css_class(title, "sersif-git-sec-title");
        gtk_box_append(GTK_BOX(inner), this->marketChevronLbl);
        gtk_box_append(GTK_BOX(inner), title);
        gtk_button_set_child(GTK_BUTTON(toggleBtn), inner);
        g_signal_connect_swapped(toggleBtn, "clicked", G_CALLBACK(+[](SersifExtensionsSidebarPage* self) {
                                     self->marketExpanded = !self->marketExpanded;
                                     gtk_label_set_text(GTK_LABEL(self->marketChevronLbl),
                                                        self->marketExpanded ? "▾" : "▸");
                                     gtk_widget_set_visible(self->marketListBox, self->marketExpanded);
                                 }),
                                 this);

        this->marketCountLbl = gtk_label_new("0");
        gtk_widget_add_css_class(this->marketCountLbl, "sersif-git-count-pill");
        gtk_box_append(GTK_BOX(hdr), toggleBtn);
        gtk_box_append(GTK_BOX(hdr), this->marketCountLbl);
        gtk_box_append(GTK_BOX(listWrap), hdr);

        this->marketErrorBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_add_css_class(this->marketErrorBox, "sersif-ext-err-box");
        gtk_widget_set_no_show_all(this->marketErrorBox, TRUE);
        this->marketErrorLbl = gtk_label_new("");
        gtk_label_set_line_wrap(GTK_LABEL(this->marketErrorLbl), TRUE);
        gtk_widget_set_halign(this->marketErrorLbl, GTK_ALIGN_START);
        gtk_widget_add_css_class(this->marketErrorLbl, "sersif-git-empty-desc");
        gtk_box_append(GTK_BOX(this->marketErrorBox), this->marketErrorLbl);

        GtkWidget* errBtns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget* retryBtn = gtk_button_new_with_label("Réessayer");
        gtk_widget_set_can_focus(retryBtn, FALSE);
        gtk_widget_add_css_class(retryBtn, "sersif-git-primary-btn");
        g_signal_connect_swapped(retryBtn, "clicked",
                                 G_CALLBACK(+[](SersifExtensionsSidebarPage* self) { self->refreshMarketplace(); }),
                                 this);
        GtkWidget* localBtn = gtk_button_new_with_label("Dossier local...");
        gtk_widget_set_can_focus(localBtn, FALSE);
        gtk_widget_add_css_class(localBtn, "sersif-git-branch-btn");
        g_signal_connect_swapped(localBtn, "clicked",
                                 G_CALLBACK(+[](SersifExtensionsSidebarPage* self) { self->onBrowseLocalCatalog(); }),
                                 this);
        gtk_box_append(GTK_BOX(errBtns), retryBtn);
        gtk_box_append(GTK_BOX(errBtns), localBtn);
        gtk_box_append(GTK_BOX(this->marketErrorBox), errBtns);
        gtk_widget_show_all(errBtns);
        gtk_box_append(GTK_BOX(listWrap), this->marketErrorBox);

        this->marketListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_box_append(GTK_BOX(listWrap), this->marketListBox);
    }

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), listWrap);
    gtk_box_append(GTK_BOX(this->rootBox), scroll);

    gtk_widget_show_all(this->rootBox);
    gtk_widget_hide(this->spinnerWidget);
    gtk_widget_hide(this->urlBarBox);
    gtk_widget_hide(this->statusBanner);
    gtk_widget_hide(this->marketErrorBox);
}

void SersifExtensionsSidebarPage::enableSidebar() {
    rebuildLists();
    if (!this->hasLoadedOnce) {
        this->hasLoadedOnce = true;
        refreshMarketplace();
    }
}

void SersifExtensionsSidebarPage::disableSidebar() {}

void SersifExtensionsSidebarPage::layout() {}

std::string SersifExtensionsSidebarPage::getName() { return "Extensions"; }

std::string SersifExtensionsSidebarPage::getIconName() { return "sersif-act-extensions"; }

bool SersifExtensionsSidebarPage::hasData() { return true; }

GtkWidget* SersifExtensionsSidebarPage::getWidget() { return this->rootBox; }

void SersifExtensionsSidebarPage::documentChanged(DocumentChangeType) {}

void SersifExtensionsSidebarPage::setBusy(bool isBusy) {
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

void SersifExtensionsSidebarPage::showBanner(const std::string& text, bool isError) {
    if (!this->statusBanner || !this->statusBannerLbl) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(this->statusBannerLbl), text.c_str());
    gtk_widget_remove_css_class(this->statusBanner, "sersif-git-banner-err");
    gtk_widget_remove_css_class(this->statusBanner, "sersif-git-banner-ok");
    gtk_widget_add_css_class(this->statusBanner, isError ? "sersif-git-banner-err" : "sersif-git-banner-ok");
    gtk_widget_show_all(this->statusBanner);
}

void SersifExtensionsSidebarPage::clearContainer(GtkWidget* box) {
    if (!box) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_container_remove(GTK_CONTAINER(box), GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

void SersifExtensionsSidebarPage::toggleUrlConfigBar() {
    if (!this->urlBarBox) {
        return;
    }
    const gboolean next = !gtk_widget_get_visible(this->urlBarBox);
    if (next) {
        gtk_widget_show_all(this->urlBarBox);
        gtk_widget_grab_focus(this->urlEntry);
    } else {
        gtk_widget_hide(this->urlBarBox);
    }
}

void SersifExtensionsSidebarPage::onApplyMarketplaceUrl() {
    if (!this->urlEntry || !this->control || !this->control->getSettings()) {
        return;
    }
    std::string url = gtk_entry_get_text(GTK_ENTRY(this->urlEntry));
    if (!url.empty()) {
        this->control->getSettings()->setSersifMarketplaceUrl(url);
        gtk_widget_hide(this->urlBarBox);
        refreshMarketplace();
    }
}

void SersifExtensionsSidebarPage::onBrowseLocalCatalog() {
    GtkWindow* parent = this->control ? this->control->getGtkWindow() : nullptr;
    GtkWidget* dlg = gtk_file_chooser_dialog_new("Choisir le dossier du Marketplace", parent,
                                                 GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, _("Cancel"),
                                                 GTK_RESPONSE_CANCEL, _("Open"), GTK_RESPONSE_ACCEPT, nullptr);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar* folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (folder) {
            if (this->urlEntry) {
                gtk_entry_set_text(GTK_ENTRY(this->urlEntry), folder);
            }
            if (this->control && this->control->getSettings()) {
                this->control->getSettings()->setSersifMarketplaceUrl(folder);
            }
            g_free(folder);
            gtk_widget_hide(this->urlBarBox);
            refreshMarketplace();
        }
    }
    gtk_widget_destroy(dlg);
}

void SersifExtensionsSidebarPage::refreshMarketplace() {
    if (!this->marketplaceService || !this->control || !this->control->getSettings()) {
        return;
    }
    std::string url = this->control->getSettings()->getSersifMarketplaceUrl();
    fs::path cacheDir = Util::getConfigSubfolder("marketplace-cache/icons");

    setBusy(true);
    gtk_widget_hide(this->marketErrorBox);
    this->marketplaceService->fetchCatalogAsync(
            std::move(url), std::move(cacheDir), [this](sersif::service::MarketplaceCatalogResult res) {
                this->setBusy(false);
                this->lastCatalog = std::move(res);
                this->rebuildLists();
            });
}

void SersifExtensionsSidebarPage::installExtension(const sersif::service::MarketplaceExtension& ext) {
    if (!this->marketplaceService || !this->control) {
        return;
    }
    fs::path userPluginsDir = Util::getConfigSubfolder("plugins");
    fs::path targetDir = userPluginsDir / ext.id;

    this->installingId = ext.id;
    setBusy(true);
    rebuildLists();
    syncDetailViewIfOpen(ext.id);

    this->marketplaceService->installExtensionAsync(
            ext, targetDir, [this, ext](sersif::service::MarketplaceInstallResult res) {
                this->installingId.clear();
                this->setBusy(false);
                if (!res.ok) {
                    this->showBanner(res.errorMessage, true);
                    this->rebuildLists();
                    this->syncDetailViewIfOpen(ext.id);
                    return;
                }

                PluginController* pc = this->control->getPluginController();
                GtkApplicationWindow* win = GTK_APPLICATION_WINDOW(this->control->getGtkWindow());
                if (pc && pc->installOrReloadUserPlugin(res.installedDir, win)) {
                    this->showBanner("Extension « " + ext.name + " » installée et activée.", false);
                } else {
                    this->showBanner("Téléchargée, mais erreur de chargement du script Lua.", true);
                }
                this->rebuildLists();
                this->syncDetailViewIfOpen(ext.id);
            });
}

void SersifExtensionsSidebarPage::openExtensionDetailById(
        const std::string& extId, const sersif::service::MarketplaceExtension* marketExtOverride) {
    if (!this->control || !this->control->getWindow()) {
        return;
    }
    MainWindow* mw = this->control->getWindow();
    PluginController* pc = this->control->getPluginController();

    const sersif::service::MarketplaceExtension* marketExt = marketExtOverride;
    if (!marketExt) {
        for (const auto& candidate: this->lastCatalog.extensions) {
            if (candidate.id == extId) {
                marketExt = &candidate;
                break;
            }
        }
    }

    Plugin* installed = nullptr;
    if (pc) {
        for (const auto& p: pc->getPlugins()) {
            if (p && p->getName() == extId) {
                installed = p.get();
                break;
            }
        }
    }

    fs::path userPluginsDir = Util::getConfigSubfolder("plugins");
    const bool userRemovable = installed ? isUnderDirectory(installed->getPath(), userPluginsDir) : false;
    const bool isInstalling = (this->installingId == extId);

    SersifExtensionDetailPanel::Callbacks cbs;
    cbs.onInstall = [this](const sersif::service::MarketplaceExtension& e) { this->installExtension(e); };
    cbs.onToggleEnabled = [this](const std::string& pName, bool nextEnabled) {
        if (PluginController* ctrl = this->control->getPluginController()) {
            ctrl->setPluginEnabledAndPersist(pName, nextEnabled);
            this->rebuildLists();
            this->syncDetailViewIfOpen(pName);
        }
    };
    cbs.onUninstall = [this, userPluginsDir](const std::string& pName, const std::string& dispName) {
        if (PluginController* ctrl = this->control->getPluginController()) {
            fs::path pDir = userPluginsDir / pName;
            if (ctrl->uninstallUserPlugin(pName, pDir)) {
                this->showBanner("Extension « " + dispName + " » désinstallée.", false);
            } else {
                this->showBanner("Impossible de supprimer certains fichiers.", true);
            }
            this->rebuildLists();
            this->syncDetailViewIfOpen(pName);
        }
    };
    cbs.onExecuteAction = [mw](Plugin* pl, MenuEntry* me) {
        if (mw) {
            mw->closeExtensionDetailView();
        }
        if (pl && me) {
            pl->executeMenuEntry(me);
        }
    };
    cbs.onCloseRequested = [mw]() {
        if (mw) {
            mw->closeExtensionDetailView();
        }
    };

    mw->openExtensionDetailView(marketExt, installed, isInstalling, userRemovable, std::move(cbs));
}

void SersifExtensionsSidebarPage::syncDetailViewIfOpen(const std::string& extId) {
    if (!this->control || !this->control->getWindow()) {
        return;
    }
    MainWindow* mw = this->control->getWindow();
    if (!mw->isExtensionDetailOpen()) {
        return;
    }
    const sersif::service::MarketplaceExtension* marketExt = nullptr;
    for (const auto& candidate: this->lastCatalog.extensions) {
        if (candidate.id == extId) {
            marketExt = &candidate;
            break;
        }
    }
    Plugin* installed = nullptr;
    if (PluginController* pc = this->control->getPluginController()) {
        for (const auto& p: pc->getPlugins()) {
            if (p && p->getName() == extId) {
                installed = p.get();
                break;
            }
        }
    }
    fs::path userPluginsDir = Util::getConfigSubfolder("plugins");
    const bool userRemovable = installed ? isUnderDirectory(installed->getPath(), userPluginsDir) : false;
    mw->refreshExtensionDetailViewIfOpen(extId, marketExt, installed, this->installingId == extId, userRemovable);
}

void SersifExtensionsSidebarPage::rebuildLists() {
    std::string queryLower;
    if (this->searchEntry) {
        queryLower = toLowerAscii(gtk_entry_get_text(GTK_ENTRY(this->searchEntry)));
    }
    rebuildInstalledList(queryLower);
    rebuildMarketplaceList(queryLower);
}

void SersifExtensionsSidebarPage::rebuildInstalledList(const std::string& queryLower) {
    clearContainer(this->installedListBox);
    PluginController* pc = this->control ? this->control->getPluginController() : nullptr;
    if (!pc) {
        gtk_label_set_text(GTK_LABEL(this->installedCountLbl), "0");
        return;
    }

    fs::path userPluginsDir = Util::getConfigSubfolder("plugins");
    int count = 0;

    // Sort enabled / user-installed plugins first so newly installed science tools are at the very top
    std::vector<Plugin*> orderedPlugins;
    orderedPlugins.reserve(pc->getPlugins().size());
    for (const auto& pluginPtr: pc->getPlugins()) {
        if (pluginPtr && pluginPtr->isValid()) {
            orderedPlugins.push_back(pluginPtr.get());
        }
    }
    std::stable_sort(orderedPlugins.begin(), orderedPlugins.end(), [&userPluginsDir](Plugin* a, Plugin* b) {
        const bool aUser = isUnderDirectory(a->getPath(), userPluginsDir);
        const bool bUser = isUnderDirectory(b->getPath(), userPluginsDir);
        if (aUser != bUser) return aUser > bUser;
        if (a->isEnabled() != b->isEnabled()) return a->isEnabled() > b->isEnabled();
        return false;
    });

    for (Plugin* p: orderedPlugins) {
        std::string displayName = p->getName();
        std::string desc = p->getDescription();
        std::string catHint;
        std::string iconPath;

        for (const auto& me: this->lastCatalog.extensions) {
            if (me.id == p->getName()) {
                displayName = me.name;
                desc = me.description;
                catHint = me.category;
                iconPath = me.localIconPath;
                break;
            }
        }

        if (!containsInsensitive(displayName + " " + desc + " " + p->getName() + " " + catHint, queryLower)) {
            continue;
        }

        ++count;

        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_add_css_class(card, "sersif-ext-card");
        gtk_box_append(GTK_BOX(card), makeExtensionThumbnail(iconPath));

        GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_hexpand(body, TRUE);

        GtkWidget* openBtn = gtk_button_new();
        gtk_widget_set_can_focus(openBtn, FALSE);
        gtk_button_set_relief(GTK_BUTTON(openBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(openBtn, "sersif-ext-card-open-btn");
        gtk_widget_set_tooltip_text(openBtn, "Cliquer pour afficher les détails de l'extension");
        GtkWidget* openCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);

        GtkWidget* topRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        GtkWidget* nameLbl = gtk_label_new(displayName.c_str());
        gtk_widget_add_css_class(nameLbl, "sersif-ext-title");
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(topRow), nameLbl);

        if (!p->getVersion().empty()) {
            GtkWidget* verLbl = gtk_label_new(("v" + p->getVersion()).c_str());
            gtk_widget_add_css_class(verLbl, "sersif-ext-ver");
            gtk_box_append(GTK_BOX(topRow), verLbl);
        }
        gtk_box_append(GTK_BOX(openCol), topRow);

        if (!desc.empty()) {
            GtkWidget* descLbl = gtk_label_new(desc.c_str());
            gtk_widget_add_css_class(descLbl, "sersif-ext-desc");
            gtk_widget_set_halign(descLbl, GTK_ALIGN_START);
            gtk_label_set_ellipsize(GTK_LABEL(descLbl), PANGO_ELLIPSIZE_END);
            gtk_label_set_lines(GTK_LABEL(descLbl), 1);
            gtk_box_append(GTK_BOX(openCol), descLbl);
        }

        gtk_button_set_child(GTK_BUTTON(openBtn), openCol);
        struct OpenInstalledData {
            SersifExtensionsSidebarPage* self;
            std::string id;
        };
        auto* oid = new OpenInstalledData{this, p->getName()};
        g_signal_connect_data(
                openBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* x = static_cast<OpenInstalledData*>(d);
                    x->self->openExtensionDetailById(x->id);
                }),
                oid, +[](gpointer d, GClosure*) { delete static_cast<OpenInstalledData*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(body), openBtn);

        GtkWidget* actionsRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        std::string statusMeta = p->getAuthor().empty() ? "Sersif" : p->getAuthor();
        if (!p->isEnabled()) {
            statusMeta += " • Désactivée";
        }
        GtkWidget* authorLbl = gtk_label_new(statusMeta.c_str());
        gtk_widget_add_css_class(authorLbl, "sersif-ext-author");
        gtk_widget_set_halign(authorLbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(authorLbl, TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(authorLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(actionsRow), authorLbl);

        // Clean VS Code-style single Gear button (⚙) opening contextual actions menu
        std::string pluginKey = p->getName();
        bool nowEnabled = p->isEnabled();
        bool userRemovable = isUnderDirectory(p->getPath(), userPluginsDir);
        fs::path pluginDir = p->getPath();

        if (nowEnabled && !p->getMenuEntries().empty()) {
            GtkWidget* runBtn = gtk_button_new_with_label("▶");
            gtk_widget_set_can_focus(runBtn, FALSE);
            gtk_button_set_relief(GTK_BUTTON(runBtn), GTK_RELIEF_NONE);
            gtk_widget_add_css_class(runBtn, "sersif-git-ico-btn");
            std::string tip = (p->getMenuEntries().size() == 1) ? ("Lancer : " + p->getMenuEntries()[0].label) :
                                                                   "Lancer un outil";
            gtk_widget_set_tooltip_text(runBtn, tip.c_str());
            connectBtnClick(runBtn, [p, runBtn]() {
                if (!p || p->getMenuEntries().empty()) {
                    return;
                }
                if (p->getMenuEntries().size() == 1) {
                    p->executeMenuEntry(&p->getMenuEntries()[0]);
                    return;
                }
                GtkWidget* menu = gtk_menu_new();
                for (auto& entry: p->getMenuEntries()) {
                    GtkWidget* sub = gtk_menu_item_new_with_label(entry.label.c_str());
                    auto* ei = new ExecItem{p, &entry};
                    g_signal_connect_data(
                            sub, "activate", G_CALLBACK(onExecPluginItem), ei,
                            +[](gpointer ed, GClosure*) { delete static_cast<ExecItem*>(ed); }, GConnectFlags(0));
                    gtk_menu_shell_append(GTK_MENU_SHELL(menu), sub);
                }
                gtk_widget_show_all(menu);
                gtk_menu_popup_at_widget(GTK_MENU(menu), runBtn, GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, nullptr);
            });
            gtk_box_append(GTK_BOX(actionsRow), runBtn);
        }

        GtkWidget* gearBtn = gtk_button_new_with_label("⚙");
        gtk_widget_set_can_focus(gearBtn, FALSE);
        gtk_button_set_relief(GTK_BUTTON(gearBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(gearBtn, "sersif-git-ico-btn");
        gtk_widget_set_tooltip_text(gearBtn, "Gérer l'extension");
        connectBtnClick(gearBtn, [this, p, pluginKey, displayName, pluginDir, nowEnabled, userRemovable, gearBtn]() {
            GtkWidget* menu = gtk_menu_new();

            GtkWidget* detItem = gtk_menu_item_new_with_label("Afficher les détails");
            connectMenuActivate(detItem, [this, pluginKey]() { this->openExtensionDetailById(pluginKey); });
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), detItem);

            if (nowEnabled && p && !p->getMenuEntries().empty()) {
                GtkWidget* toolsItem = gtk_menu_item_new_with_label("Outils rapides");
                GtkWidget* toolsSub = gtk_menu_new();
                for (auto& entry: p->getMenuEntries()) {
                    GtkWidget* sub = gtk_menu_item_new_with_label(entry.label.c_str());
                    auto* ei = new ExecItem{p, &entry};
                    g_signal_connect_data(
                            sub, "activate", G_CALLBACK(onExecPluginItem), ei,
                            +[](gpointer ed, GClosure*) { delete static_cast<ExecItem*>(ed); }, GConnectFlags(0));
                    gtk_menu_shell_append(GTK_MENU_SHELL(toolsSub), sub);
                }
                gtk_menu_item_set_submenu(GTK_MENU_ITEM(toolsItem), toolsSub);
                gtk_menu_shell_append(GTK_MENU_SHELL(menu), toolsItem);
            }

            gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

            GtkWidget* togItem = gtk_menu_item_new_with_label(nowEnabled ? "Désactiver" : "Activer");
            connectMenuActivate(togItem, [this, pluginKey, nextEn = !nowEnabled]() {
                if (PluginController* ctrl = this->control->getPluginController()) {
                    ctrl->setPluginEnabledAndPersist(pluginKey, nextEn);
                    this->rebuildLists();
                    this->syncDetailViewIfOpen(pluginKey);
                }
            });
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), togItem);

            if (userRemovable) {
                GtkWidget* delItem = gtk_menu_item_new_with_label("Désinstaller");
                connectMenuActivate(delItem, [this, pluginKey, displayName, pluginDir]() {
                    if (PluginController* ctrl = this->control->getPluginController()) {
                        if (ctrl->uninstallUserPlugin(pluginKey, pluginDir)) {
                            this->showBanner("Extension « " + displayName + " » désinstallée.", false);
                        }
                        this->rebuildLists();
                        this->syncDetailViewIfOpen(pluginKey);
                    }
                });
                gtk_menu_shell_append(GTK_MENU_SHELL(menu), delItem);
            }

            gtk_widget_show_all(menu);
            gtk_menu_popup_at_widget(GTK_MENU(menu), gearBtn, GDK_GRAVITY_SOUTH_EAST, GDK_GRAVITY_NORTH_EAST, nullptr);
        });
        gtk_box_append(GTK_BOX(actionsRow), gearBtn);

        gtk_box_append(GTK_BOX(body), actionsRow);
        gtk_box_append(GTK_BOX(card), body);
        gtk_widget_show_all(card);
        gtk_box_append(GTK_BOX(this->installedListBox), card);
    }

    gtk_label_set_text(GTK_LABEL(this->installedCountLbl), std::to_string(count).c_str());
    if (GtkWidget* sc = gtk_widget_get_ancestor(this->installedListBox, GTK_TYPE_SCROLLED_WINDOW)) {
        gtk_widget_set_visible(sc, (count > 0 && this->installedExpanded) ? TRUE : FALSE);
    }
    gtk_widget_set_visible(this->installedListBox, this->installedExpanded ? TRUE : FALSE);
}

void SersifExtensionsSidebarPage::rebuildMarketplaceList(const std::string& queryLower) {
    clearContainer(this->marketListBox);

    if (!this->hasLoadedOnce) {
        gtk_label_set_text(GTK_LABEL(this->marketCountLbl), "0");
        return;
    }

    if (!this->lastCatalog.ok) {
        gtk_label_set_text(GTK_LABEL(this->marketCountLbl), "0");
        if (!this->busy) {
            gtk_label_set_text(GTK_LABEL(this->marketErrorLbl), this->lastCatalog.errorMessage.c_str());
            gtk_widget_show_all(this->marketErrorBox);
        }
        return;
    }

    gtk_widget_hide(this->marketErrorBox);

    PluginController* pc = this->control ? this->control->getPluginController() : nullptr;
    int count = 0;

    for (const auto& ext: this->lastCatalog.extensions) {
        std::string searchable = ext.name + " " + ext.description + " " + ext.category + " " + ext.author;
        for (const auto& t: ext.tags) {
            searchable += " " + t;
        }
        if (!containsInsensitive(searchable, queryLower)) {
            continue;
        }

        ++count;

        bool alreadyInstalled = false;
        std::string installedVersion;
        if (pc) {
            for (const auto& p: pc->getPlugins()) {
                if (p && p->getName() == ext.id) {
                    alreadyInstalled = true;
                    installedVersion = p->getVersion();
                    break;
                }
            }
        }
        const bool isInstallingThis = (this->installingId == ext.id);
        const bool hasUpdate = alreadyInstalled && !installedVersion.empty() && installedVersion != ext.version;

        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_add_css_class(card, "sersif-ext-card");
        gtk_box_append(GTK_BOX(card), makeExtensionThumbnail(ext.localIconPath));

        GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        gtk_widget_set_hexpand(body, TRUE);

        GtkWidget* openBtn = gtk_button_new();
        gtk_widget_set_can_focus(openBtn, FALSE);
        gtk_button_set_relief(GTK_BUTTON(openBtn), GTK_RELIEF_NONE);
        gtk_widget_add_css_class(openBtn, "sersif-ext-card-open-btn");
        gtk_widget_set_tooltip_text(openBtn, "Cliquer pour ouvrir la fiche de l'extension");
        GtkWidget* openCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);

        GtkWidget* topRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        GtkWidget* nameLbl = gtk_label_new(ext.name.c_str());
        gtk_widget_add_css_class(nameLbl, "sersif-ext-title");
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(nameLbl, TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(topRow), nameLbl);

        if (!ext.category.empty()) {
            GtkWidget* catLbl = gtk_label_new(ext.category.c_str());
            gtk_widget_add_css_class(catLbl, "sersif-git-ref-pill");
            gtk_box_append(GTK_BOX(topRow), catLbl);
        }
        gtk_box_append(GTK_BOX(openCol), topRow);

        if (!ext.description.empty()) {
            GtkWidget* descLbl = gtk_label_new(ext.description.c_str());
            gtk_widget_add_css_class(descLbl, "sersif-ext-desc");
            gtk_widget_set_halign(descLbl, GTK_ALIGN_START);
            gtk_label_set_ellipsize(GTK_LABEL(descLbl), PANGO_ELLIPSIZE_END);
            gtk_label_set_lines(GTK_LABEL(descLbl), 2);
            gtk_label_set_line_wrap(GTK_LABEL(descLbl), TRUE);
            gtk_box_append(GTK_BOX(openCol), descLbl);
        }

        gtk_button_set_child(GTK_BUTTON(openBtn), openCol);
        struct OpenMarketData {
            SersifExtensionsSidebarPage* self;
            sersif::service::MarketplaceExtension ext;
        };
        auto* omd = new OpenMarketData{this, ext};
        g_signal_connect_data(
                openBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* x = static_cast<OpenMarketData*>(d);
                    x->self->openExtensionDetailById(x->ext.id, &x->ext);
                }),
                omd, +[](gpointer d, GClosure*) { delete static_cast<OpenMarketData*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(body), openBtn);

        GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        std::ostringstream meta;
        meta << ext.author << "  •  v" << ext.version;
        if (ext.downloads > 0) {
            meta << "  •  ☁ " << formatDownloads(ext.downloads);
        }
        if (ext.rating > 0.0) {
            meta << "  ★ " << std::fixed << std::setprecision(1) << ext.rating;
        }
        GtkWidget* metaLbl = gtk_label_new(meta.str().c_str());
        gtk_widget_add_css_class(metaLbl, "sersif-ext-author");
        gtk_widget_set_halign(metaLbl, GTK_ALIGN_START);
        gtk_widget_set_hexpand(metaLbl, TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(metaLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(footer), metaLbl);

        if (alreadyInstalled && !hasUpdate) {
            GtkWidget* doneLbl = gtk_label_new("✓ Installed");
            gtk_widget_add_css_class(doneLbl, "sersif-ext-installed-pill");
            gtk_box_append(GTK_BOX(footer), doneLbl);
        } else {
            const char* btnText = isInstallingThis ? "Installing..." : (hasUpdate ? "Update" : "Install");
            GtkWidget* instBtn = gtk_button_new_with_label(btnText);
            gtk_widget_set_can_focus(instBtn, FALSE);
            gtk_widget_set_sensitive(instBtn, !isInstallingThis);
            gtk_widget_add_css_class(instBtn, "sersif-ext-install-btn");
            struct InstallData {
                SersifExtensionsSidebarPage* self;
                sersif::service::MarketplaceExtension ext;
            };
            auto* idata = new InstallData{this, ext};
            g_signal_connect_data(
                    instBtn, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer d) {
                        auto* x = static_cast<InstallData*>(d);
                        x->self->installExtension(x->ext);
                    }),
                    idata, +[](gpointer d, GClosure*) { delete static_cast<InstallData*>(d); }, GConnectFlags(0));
            gtk_box_append(GTK_BOX(footer), instBtn);
        }

        gtk_box_append(GTK_BOX(body), footer);
        gtk_box_append(GTK_BOX(card), body);
        gtk_widget_show_all(card);
        gtk_box_append(GTK_BOX(this->marketListBox), card);
    }

    gtk_label_set_text(GTK_LABEL(this->marketCountLbl), std::to_string(count).c_str());
    gtk_widget_set_visible(this->marketListBox, this->marketExpanded ? TRUE : FALSE);
}

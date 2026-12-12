#include "ExtensionsSidebarPage.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <system_error>
#include <thread>

#include <gdk-pixbuf/gdk-pixbuf.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "extensions/ExtensionInstaller.h"
#include "extensions/ExtensionManifest.h"
#include "extensions/SersifExtensionService.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/MainWindow.h"
#include "gui/sidebar/ExtensionDetailsDialog.h"
#include "util/HttpClient.h"
#include "util/SrbMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace {

std::string trLoc(std::string_view locale, const char* en, const char* ar, const char* fr) {
    if (locale.rfind("ar", 0) == 0) {
        return ar;
    }
    if (locale.rfind("fr", 0) == 0) {
        return fr;
    }
    return en;
}

void setLabelStartAlign(GtkWidget* lbl, bool rtl) {
    if (!lbl || !GTK_IS_LABEL(lbl)) {
        return;
    }
    gtk_widget_set_halign(lbl, GTK_ALIGN_FILL);
    gtk_label_set_xalign(GTK_LABEL(lbl), rtl ? 1.0f : 0.0f);
}

std::string foldUtf8(std::string_view sv) {
    if (sv.empty()) {
        return {};
    }
    gchar* folded = g_utf8_casefold(sv.data(), static_cast<gssize>(sv.size()));
    if (!folded) {
        return std::string(sv);
    }
    std::string out(folded);
    g_free(folded);
    return out;
}

bool matchesFilter(std::string_view query, std::string_view a, std::string_view b, std::string_view c) {
    if (query.empty()) {
        return true;
    }
    const std::string fq = foldUtf8(query);
    const std::string hay = foldUtf8(std::string(a) + " " + std::string(b) + " " + std::string(c));
    return hay.find(fq) != std::string::npos;
}

std::vector<ExtensionsSidebarPage*>& activeExtensionPages() {
    static std::vector<ExtensionsSidebarPage*> pages;
    return pages;
}

GdkPixbuf* decodePixbufFromBytes(const std::string& bytes, int sizePx) {
    if (bytes.empty()) {
        return nullptr;
    }
    GInputStream* stream = g_memory_input_stream_new_from_data(bytes.data(), static_cast<gssize>(bytes.size()), nullptr);
    if (!stream) {
        return nullptr;
    }
    GError* err = nullptr;
    GdkPixbuf* pb = gdk_pixbuf_new_from_stream_at_scale(stream, sizePx, sizePx, TRUE, nullptr, &err);
    if (err) {
        g_error_free(err);
    }
    g_object_unref(stream);
    return pb;
}

GtkWidget* makeStarMetricLabel(double rating) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", rating);
    const std::string txt = std::string("★ ") + buf;
    GtkWidget* lbl = gtk_label_new(txt.c_str());
    gtk_widget_add_css_class(lbl, "sersif-ext-row-star");
    return lbl;
}

constexpr int kRowIconSize = 42;

}  // namespace

ExtensionsSidebarPage::ExtensionsSidebarPage(Control* control):
        AbstractSidebarPage(control), aliveFlag(std::make_shared<std::atomic<bool>>(true)) {
    activeExtensionPages().push_back(this);
    buildUi();
    if (this->control) {
        if (auto* extSvc = this->control->getExtensionService()) {
            auto alive = this->aliveFlag;
            extSvc->addChangeListener([this, alive]() {
                g_idle_add(
                        +[](gpointer data) -> gboolean {
                            auto* pair =
                                    static_cast<std::pair<ExtensionsSidebarPage*, std::shared_ptr<std::atomic<bool>>>*>(
                                            data);
                            if (pair->second && pair->second->load()) {
                                pair->first->refreshList();
                            }
                            delete pair;
                            return G_SOURCE_REMOVE;
                        },
                        new std::pair<ExtensionsSidebarPage*, std::shared_ptr<std::atomic<bool>>>(this, alive));
            });
        }
        if (auto* mkt = this->control->getMarketplaceClient()) {
            if (auto cached = mkt->loadCachedCatalog()) {
                this->remoteCatalog = std::move(*cached);
            }
        }
    }
    refreshList();
}

ExtensionsSidebarPage::~ExtensionsSidebarPage() {
    auto& pages = activeExtensionPages();
    pages.erase(std::remove(pages.begin(), pages.end(), this), pages.end());
    if (this->aliveFlag) {
        this->aliveFlag->store(false);
    }
    this->renderedRows.clear();
    this->pendingIconTargets.clear();
    this->detailsDialog.reset();
}

std::string ExtensionsSidebarPage::currentLocale() const {
    if (control && control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
        return control->getSettings()->getPreferredLocale();
    }
    return "en";
}

std::string ExtensionsSidebarPage::currentMarketplaceUrl() const {
    if (control && control->getSettings()) {
        const auto& custom = control->getSettings()->getMarketplaceCatalogUrl();
        if (!custom.empty()) {
            return custom;
        }
    }
    return std::string(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
}

std::optional<srb::ext::MarketplaceExtensionEntry> ExtensionsSidebarPage::findCatalogEntry(std::string_view extId) const {
    for (const auto& entry: this->remoteCatalog.extensions) {
        if (entry.id == extId) {
            return entry;
        }
    }
    return std::nullopt;
}

void ExtensionsSidebarPage::notifyMarketplaceUrlChanged() {
    for (ExtensionsSidebarPage* page: activeExtensionPages()) {
        if (!page || !page->rootBox) {
            continue;
        }
        if (gtk_widget_get_mapped(page->rootBox) && page->currentMarketplaceUrl() != page->lastFetchedCatalogUrl) {
            page->refreshMarketplaceAsync();
        }
    }
}

void ExtensionsSidebarPage::buildUi() {
    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(this->rootBox, "sersifExtensionsSidebar");
    gtk_widget_set_margin_top(this->rootBox, 8);
    gtk_widget_set_margin_bottom(this->rootBox, 6);
    gtk_widget_set_margin_start(this->rootBox, 6);
    gtk_widget_set_margin_end(this->rootBox, 6);

    // Header row: Title + Install .srbext + Refresh
    GtkWidget* hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* titleLbl = gtk_label_new(_("Extensions"));
    gtk_label_set_xalign(GTK_LABEL(titleLbl), 0.0f);
    gtk_widget_set_hexpand(titleLbl, TRUE);
    gtk_widget_add_css_class(titleLbl, "sersif-ext-sidebar-title");
    gtk_box_append(GTK_BOX(hdr), titleLbl);

    GtkWidget* installLocalBtn = gtk_button_new_with_label(_(".srbext"));
    gtk_widget_set_can_focus(installLocalBtn, FALSE);
    gtk_widget_set_tooltip_text(installLocalBtn, _("Install extension from local .srbext package..."));
    gtk_widget_add_css_class(installLocalBtn, "sersif-ext-hdr-btn");
    g_signal_connect(
            installLocalBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) {
                static_cast<ExtensionsSidebarPage*>(data)->onInstallLocalSrbextClicked();
            }),
            this);
    gtk_box_append(GTK_BOX(hdr), installLocalBtn);

    GtkWidget* refreshBtn = gtk_button_new_from_icon_name("view-refresh-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_can_focus(refreshBtn, FALSE);
    gtk_widget_set_tooltip_text(refreshBtn, _("Refresh Marketplace Catalog"));
    gtk_widget_add_css_class(refreshBtn, "sersif-ext-hdr-btn");
    g_signal_connect(
            refreshBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) {
                static_cast<ExtensionsSidebarPage*>(data)->refreshMarketplaceAsync();
            }),
            this);
    gtk_box_append(GTK_BOX(hdr), refreshBtn);
    gtk_box_append(GTK_BOX(this->rootBox), hdr);

    // Search input
    this->searchEntry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(this->searchEntry), _("Search extensions..."));
    g_signal_connect(
            this->searchEntry, "search-changed",
            G_CALLBACK(+[](GtkSearchEntry* e, gpointer data) {
                auto* self = static_cast<ExtensionsSidebarPage*>(data);
                const char* txt = gtk_entry_get_text(GTK_ENTRY(e));
                self->searchQuery = txt ? txt : "";
                self->refreshList();
            }),
            this);
    gtk_box_append(GTK_BOX(this->rootBox), this->searchEntry);

    // Filter pills
    struct FilterClickCtx {
        ExtensionsSidebarPage* self;
        FilterMode mode;
    };
    GtkWidget* filterRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    auto makeFilterBtn = [&](const char* lbl, FilterMode mode) {
        GtkWidget* b = gtk_toggle_button_new_with_label(lbl);
        gtk_widget_set_can_focus(b, FALSE);
        gtk_widget_set_hexpand(b, TRUE);
        gtk_widget_add_css_class(b, "sersif-ext-filter-pill");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), mode == FilterMode::All ? TRUE : FALSE);
        auto onFilterClick = +[](GtkToggleButton* btn, gpointer data) {
            auto* ctx = static_cast<FilterClickCtx*>(data);
            if (!gtk_toggle_button_get_active(btn)) {
                return;
            }
            auto* self = ctx->self;
            self->filterMode = ctx->mode;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->btnFilterAll),
                                         self->filterMode == FilterMode::All ? TRUE : FALSE);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->btnFilterInstalled),
                                         self->filterMode == FilterMode::Installed ? TRUE : FALSE);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->btnFilterMarket),
                                         self->filterMode == FilterMode::Marketplace ? TRUE : FALSE);
            self->refreshList();
        };
        g_signal_connect_data(
                b, "clicked", G_CALLBACK(onFilterClick), new FilterClickCtx{this, mode},
                +[](gpointer d, GClosure*) { delete static_cast<FilterClickCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(filterRow), b);
        return b;
    };
    this->btnFilterAll = makeFilterBtn(_("All"), FilterMode::All);
    this->btnFilterInstalled = makeFilterBtn(_("Installed"), FilterMode::Installed);
    this->btnFilterMarket = makeFilterBtn(_("Store"), FilterMode::Marketplace);
    gtk_box_append(GTK_BOX(this->rootBox), filterRow);

    // Status + Progress bar
    this->statusLabel = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(this->statusLabel), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(this->statusLabel), TRUE);
    gtk_widget_add_css_class(this->statusLabel, "dim-label");
    gtk_box_append(GTK_BOX(this->rootBox), this->statusLabel);

    this->progressBar = gtk_progress_bar_new();
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(this->progressBar), TRUE);
    gtk_widget_set_no_show_all(this->progressBar, TRUE);
    gtk_widget_hide(this->progressBar);
    gtk_box_append(GTK_BOX(this->rootBox), this->progressBar);

    // Scrollable compact list
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(this->rootBox), scroll);

    this->listBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_add(GTK_CONTAINER(scroll), this->listBox);

    gtk_widget_show_all(this->rootBox);
}

GtkWidget* ExtensionsSidebarPage::createExtensionIconWidget(const std::optional<fs::path>& localIconPath,
                                                            const std::string& remoteIconUrl, int sizePx) {
    if (localIconPath) {
        std::error_code ec;
        if (fs::exists(*localIconPath, ec)) {
            const auto u8 = localIconPath->u8string();
            const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
            GError* err = nullptr;
            GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), sizePx, sizePx, TRUE, &err);
            if (err) {
                g_error_free(err);
            }
            if (pb) {
                GtkWidget* img = gtk_image_new_from_pixbuf(pb);
                g_object_unref(pb);
                gtk_widget_set_size_request(img, sizePx, sizePx);
                return img;
            }
        }
    }

    if (!remoteIconUrl.empty()) {
        if (auto it = this->iconBytesCache.find(remoteIconUrl); it != this->iconBytesCache.end()) {
            if (GdkPixbuf* pb = decodePixbufFromBytes(it->second, sizePx)) {
                GtkWidget* img = gtk_image_new_from_pixbuf(pb);
                g_object_unref(pb);
                gtk_widget_set_size_request(img, sizePx, sizePx);
                return img;
            }
        }
    }

    GtkWidget* img = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_DND);
    gtk_image_set_pixel_size(GTK_IMAGE(img), sizePx);
    gtk_widget_set_size_request(img, sizePx, sizePx);

    if (!remoteIconUrl.empty()) {
        const uint64_t reqId = this->nextIconReqId++;
        this->pendingIconTargets.emplace(reqId, std::make_unique<PendingIconTarget>(img, remoteIconUrl, sizePx));

        if (this->pendingIconFetches.find(remoteIconUrl) == this->pendingIconFetches.end()) {
            this->pendingIconFetches.insert(remoteIconUrl);
            auto alive = this->aliveFlag;
            const std::string url = remoteIconUrl;

            std::thread([this, alive, reqId, url]() {
                srb::net::HttpRequestOptions opts;
                opts.maxBytes = 2U * 1024U * 1024U;
                opts.allowFileUrl = srb::net::isLocalPathOrFileUrl(url);
                opts.computeSha256 = false;
                auto res = srb::net::HttpClient::getString(url, opts);

                struct IconDone {
                    ExtensionsSidebarPage* self;
                    std::shared_ptr<std::atomic<bool>> alive;
                    uint64_t reqId;
                    std::string url;
                    std::string bytes;
                    bool ok;
                };
                g_idle_add(
                        +[](gpointer data) -> gboolean {
                            auto* msg = static_cast<IconDone*>(data);
                            if (msg->alive && msg->alive->load()) {
                                msg->self->pendingIconFetches.erase(msg->url);
                                if (msg->ok && !msg->bytes.empty()) {
                                    msg->self->iconBytesCache[msg->url] = msg->bytes;
                                    for (auto it = msg->self->pendingIconTargets.begin();
                                         it != msg->self->pendingIconTargets.end();) {
                                        auto& target = it->second;
                                        if (target && target->url == msg->url) {
                                            if (target->img) {
                                                if (GdkPixbuf* pb = decodePixbufFromBytes(msg->bytes, target->sizePx)) {
                                                    gtk_image_set_from_pixbuf(GTK_IMAGE(target->img), pb);
                                                    g_object_unref(pb);
                                                }
                                            }
                                            it = msg->self->pendingIconTargets.erase(it);
                                        } else {
                                            ++it;
                                        }
                                    }
                                } else {
                                    msg->self->pendingIconTargets.erase(msg->reqId);
                                }
                            }
                            delete msg;
                            return G_SOURCE_REMOVE;
                        },
                        new IconDone{this, alive, reqId, url, std::move(res.body), res.ok});
            }).detach();
        }
    }

    return img;
}

void ExtensionsSidebarPage::updateActiveRowHighlight() {
    for (const auto& [extId, rowWidget]: this->renderedRows) {
        if (!rowWidget || !GTK_IS_WIDGET(rowWidget)) {
            continue;
        }
        if (!this->activeExtensionId.empty() && extId == this->activeExtensionId) {
            gtk_widget_add_css_class(rowWidget, "sersif-ext-row-active");
        } else {
            gtk_widget_remove_css_class(rowWidget, "sersif-ext-row-active");
        }
    }
}

void ExtensionsSidebarPage::notifyMainWindowDetailsSync(std::string_view extId) {
    if (!this->control || !this->control->getWindow()) {
        return;
    }
    auto* extSvc = this->control->getExtensionService();
    auto rec = extSvc ? extSvc->findExtension(extId) : std::nullopt;
    auto cat = findCatalogEntry(extId);
    this->control->getWindow()->syncExtensionDetailsIfOpen(extId, std::move(rec), std::move(cat));
}

void ExtensionsSidebarPage::openExtensionDetails(std::optional<srb::ext::InstalledExtensionRecord> installed,
                                                 std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry) {
    if (installed) {
        this->activeExtensionId = installed->manifest.id;
    } else if (catalogEntry) {
        this->activeExtensionId = catalogEntry->id;
    }
    updateActiveRowHighlight();

    ExtensionDetailsContext ctx;
    ctx.installed = std::move(installed);
    ctx.catalogEntry = std::move(catalogEntry);
    auto alive = this->aliveFlag;
    ctx.onStateChanged = [this, alive]() {
        if (alive && alive->load()) {
            this->refreshList();
        }
    };
    ctx.onClosed = [this, alive]() {
        if (alive && alive->load()) {
            this->activeExtensionId.clear();
            this->updateActiveRowHighlight();
        }
    };

    if (this->control && this->control->getWindow()) {
        this->control->getWindow()->openExtensionDetails(std::move(ctx));
        return;
    }

    GtkWindow* parent = this->control ? this->control->getGtkWindow() : nullptr;
    this->detailsDialog = std::make_unique<ExtensionDetailsDialog>(parent, this->control, std::move(ctx));
    this->detailsDialog->present();
}

GtkWidget* ExtensionsSidebarPage::addCollapsibleSection(const std::string& title, size_t count, bool& expandedState) {
    GtkWidget* secBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);

    GtkWidget* hdrBtn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(hdrBtn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(hdrBtn, FALSE);
    gtk_widget_add_css_class(hdrBtn, "sersif-ext-group-hdr");

    GtkWidget* hdrRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* chevLbl = gtk_label_new(expandedState ? "▾" : "▸");
    GtkWidget* txtLbl = gtk_label_new((title + " (" + std::to_string(count) + ")").c_str());
    gtk_widget_set_hexpand(txtLbl, TRUE);
    const std::string loc = currentLocale();
    const bool rtl = (loc.rfind("ar", 0) == 0 || loc.rfind("he", 0) == 0);
    setLabelStartAlign(txtLbl, rtl);

    gtk_box_append(GTK_BOX(hdrRow), chevLbl);
    gtk_box_append(GTK_BOX(hdrRow), txtLbl);
    gtk_container_add(GTK_CONTAINER(hdrBtn), hdrRow);

    GtkWidget* revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 130);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), expandedState ? TRUE : FALSE);

    GtkWidget* itemsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_add(GTK_CONTAINER(revealer), itemsBox);

    struct CollapseCtx {
        bool* statePtr;
        GtkWidget* revealer;
        GtkWidget* chevLbl;
    };
    g_signal_connect_data(
            hdrBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) {
                auto* ctx = static_cast<CollapseCtx*>(data);
                const bool next = !(*ctx->statePtr);
                *ctx->statePtr = next;
                gtk_revealer_set_reveal_child(GTK_REVEALER(ctx->revealer), next ? TRUE : FALSE);
                gtk_label_set_text(GTK_LABEL(ctx->chevLbl), next ? "▾" : "▸");
            }),
            new CollapseCtx{&expandedState, revealer, chevLbl},
            +[](gpointer d, GClosure*) { delete static_cast<CollapseCtx*>(d); }, GConnectFlags(0));

    gtk_box_append(GTK_BOX(secBox), hdrBtn);
    gtk_box_append(GTK_BOX(secBox), revealer);
    gtk_box_append(GTK_BOX(this->listBox), secBox);
    return itemsBox;
}

GtkWidget* ExtensionsSidebarPage::buildCompactExtensionRow(
        const std::string& extId,
        const std::optional<srb::ext::InstalledExtensionRecord>& installedOpt,
        const std::optional<srb::ext::MarketplaceExtensionEntry>& catalogOpt,
        bool showInstalledPillInStore) {
    const std::string loc = currentLocale();
    const bool rtl = (loc.rfind("ar", 0) == 0 || loc.rfind("he", 0) == 0);
    const bool isInstalled = installedOpt.has_value();

    const std::string title = isInstalled ? installedOpt->manifest.displayName.resolve(loc)
                                          : catalogOpt->displayName.resolve(loc);
    std::string summary = isInstalled ? installedOpt->manifest.summary.resolve(loc)
                                      : catalogOpt->summary.resolve(loc);
    if (summary.empty() && catalogOpt) {
        summary = catalogOpt->summary.resolve(loc);
    }
    if (summary.empty()) {
        summary = extId;
    }
    const std::string publisher = (isInstalled && !installedOpt->manifest.publisher.empty())
                                          ? installedOpt->manifest.publisher
                                          : (catalogOpt ? catalogOpt->publisher : "");
    const bool isVerified =
            (isInstalled && (installedOpt->manifest.verifiedSignature || installedOpt->manifest.verifiedPublisher)) ||
            (catalogOpt && (catalogOpt->verified || catalogOpt->verifiedPublisher));

    std::optional<fs::path> localIcon;
    if (isInstalled && !installedOpt->manifest.icon.empty()) {
        localIcon = srb::ext::resolveSafeExtensionAssetPath(installedOpt->manifest.installDir,
                                                            installedOpt->manifest.icon);
    }
    const std::string remoteIcon = catalogOpt ? catalogOpt->iconUrl : std::string{};

    GtkWidget* rowEvent = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(rowEvent), TRUE);
    gtk_widget_add_css_class(rowEvent, "sersif-ext-row");
    if (!this->activeExtensionId.empty() && this->activeExtensionId == extId) {
        gtk_widget_add_css_class(rowEvent, "sersif-ext-row-active");
    }
    gtk_widget_add_events(rowEvent,
                          GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);

    g_signal_connect(rowEvent, "enter-notify-event",
                     G_CALLBACK(+[](GtkWidget* w, GdkEventCrossing*, gpointer) -> gboolean {
                         gtk_widget_set_state_flags(w, GTK_STATE_FLAG_PRELIGHT, FALSE);
                         return FALSE;
                     }),
                     nullptr);
    g_signal_connect(rowEvent, "leave-notify-event",
                     G_CALLBACK(+[](GtkWidget* w, GdkEventCrossing*, gpointer) -> gboolean {
                         gtk_widget_unset_state_flags(w, GTK_STATE_FLAG_PRELIGHT);
                         return FALSE;
                     }),
                     nullptr);
    g_signal_connect(rowEvent, "button-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton* ev, gpointer) -> gboolean {
                         return (ev && ev->button == 1) ? TRUE : FALSE;
                     }),
                     nullptr);

    struct RowClickCtx {
        ExtensionsSidebarPage* self;
        std::string extId;
        std::optional<srb::ext::InstalledExtensionRecord> installed;
        std::optional<srb::ext::MarketplaceExtensionEntry> catalog;
    };
    g_signal_connect_data(
            rowEvent, "button-release-event",
            G_CALLBACK(+[](GtkWidget* w, GdkEventButton* ev, gpointer data) -> gboolean {
                if (!ev || ev->button != 1) {
                    return FALSE;
                }
                GtkAllocation alloc{};
                gtk_widget_get_allocation(w, &alloc);
                if (ev->x < 0 || ev->y < 0 || ev->x > alloc.width || ev->y > alloc.height) {
                    return FALSE;
                }
                auto* ctx = static_cast<RowClickCtx*>(data);
                if (ctx && ctx->self) {
                    ctx->self->activeExtensionId = ctx->extId;
                    ctx->self->updateActiveRowHighlight();
                    ctx->self->openExtensionDetails(ctx->installed, ctx->catalog);
                }
                return TRUE;
            }),
            new RowClickCtx{this, extId, installedOpt, catalogOpt},
            +[](gpointer d, GClosure*) { delete static_cast<RowClickCtx*>(d); }, GConnectFlags(0));

    GtkWidget* rowH = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_add(GTK_CONTAINER(rowEvent), rowH);

    // Start: 42x42 Icon
    GtkWidget* iconW = createExtensionIconWidget(localIcon, remoteIcon, kRowIconSize);
    gtk_widget_set_valign(iconW, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(rowH), iconW);

    // Main column: 3 tight single-line rows
    GtkWidget* col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(col, TRUE);
    gtk_box_append(GTK_BOX(rowH), col);

    // Row 1: Bold single-line Title + far-end compact ⬇ <downloads> + ★ <rating>
    GtkWidget* line1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* nameLbl = gtk_label_new(title.c_str());
    setLabelStartAlign(nameLbl, rtl);
    gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_line_wrap(GTK_LABEL(nameLbl), FALSE);
    gtk_label_set_lines(GTK_LABEL(nameLbl), 1);
    gtk_widget_set_hexpand(nameLbl, TRUE);
    gtk_widget_add_css_class(nameLbl, "sersif-ext-row-title");
    gtk_box_append(GTK_BOX(line1), nameLbl);

    if (catalogOpt && (catalogOpt->downloads > 0 || catalogOpt->rating > 0.0)) {
        GtkWidget* metrics = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        gtk_widget_set_valign(metrics, GTK_ALIGN_CENTER);
        if (catalogOpt->downloads > 0) {
            const std::string dlTxt = "⬇ " + ExtensionDetailsDialog::formatDownloadsCount(catalogOpt->downloads);
            GtkWidget* dlLbl = gtk_label_new(dlTxt.c_str());
            gtk_widget_add_css_class(dlLbl, "sersif-ext-row-metric");
            gtk_box_append(GTK_BOX(metrics), dlLbl);
        }
        if (catalogOpt->rating > 0.0) {
            gtk_box_append(GTK_BOX(metrics), makeStarMetricLabel(catalogOpt->rating));
        }
        gtk_box_append(GTK_BOX(line1), metrics);
    }
    gtk_box_append(GTK_BOX(col), line1);

    // Row 2: Single-line ellipsized short summary
    GtkWidget* sumLbl = gtk_label_new(summary.c_str());
    setLabelStartAlign(sumLbl, rtl);
    gtk_label_set_ellipsize(GTK_LABEL(sumLbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_line_wrap(GTK_LABEL(sumLbl), FALSE);
    gtk_label_set_lines(GTK_LABEL(sumLbl), 1);
    gtk_widget_add_css_class(sumLbl, "sersif-ext-row-summary");
    gtk_box_append(GTK_BOX(col), sumLbl);

    // Row 3: Verified (✓) + Publisher + subtle status pill + far-end compact action buttons
    GtkWidget* line3 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

    GtkWidget* pubBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    gtk_widget_set_hexpand(pubBox, TRUE);
    gtk_widget_set_valign(pubBox, GTK_ALIGN_CENTER);
    if (isVerified) {
        GtkWidget* vLbl = gtk_label_new("✓");
        gtk_widget_add_css_class(vLbl, "sersif-ext-row-verified");
        gtk_box_append(GTK_BOX(pubBox), vLbl);
    }
    if (!publisher.empty()) {
        GtkWidget* pubLbl = gtk_label_new(publisher.c_str());
        setLabelStartAlign(pubLbl, rtl);
        gtk_label_set_ellipsize(GTK_LABEL(pubLbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_line_wrap(GTK_LABEL(pubLbl), FALSE);
        gtk_widget_add_css_class(pubLbl, "sersif-ext-row-pub");
        gtk_box_append(GTK_BOX(pubBox), pubLbl);
    }
    if (isInstalled && !installedOpt->enabled) {
        GtkWidget* disLbl = gtk_label_new(trLoc(loc, "Disabled", "معطّلة", "Désactivée").c_str());
        gtk_widget_add_css_class(disLbl, "sersif-ext-row-status-off");
        gtk_box_append(GTK_BOX(pubBox), disLbl);
    } else if (isInstalled && showInstalledPillInStore) {
        GtkWidget* instLbl = gtk_label_new(_("Installed"));
        gtk_widget_add_css_class(instLbl, "sersif-ext-row-status");
        gtk_box_append(GTK_BOX(pubBox), instLbl);
    }
    gtk_box_append(GTK_BOX(line3), pubBox);

    GtkWidget* actBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    gtk_widget_set_valign(actBox, GTK_ALIGN_CENTER);

    const bool compatible = catalogOpt ? catalogOpt->resolvePlatformPackage().has_value() : false;
    if (isInstalled) {
        if (catalogOpt && compatible && catalogOpt->version != installedOpt->manifest.version) {
            GtkWidget* updBtn = gtk_button_new_with_label(_("Update"));
            gtk_widget_set_can_focus(updBtn, FALSE);
            gtk_widget_add_css_class(updBtn, "sersif-ext-row-btn-primary");
            struct UpdateCtx {
                ExtensionsSidebarPage* self;
                srb::ext::MarketplaceExtensionEntry entry;
            };
            g_signal_connect_data(
                    updBtn, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer data) {
                        auto* ctx = static_cast<UpdateCtx*>(data);
                        ctx->self->startMarketplaceInstall(ctx->entry);
                    }),
                    new UpdateCtx{this, *catalogOpt},
                    +[](gpointer d, GClosure*) { delete static_cast<UpdateCtx*>(d); }, GConnectFlags(0));
            gtk_box_append(GTK_BOX(actBox), updBtn);
        }

        const bool currentlyEnabled = installedOpt->enabled;
        GtkWidget* toggleBtn = gtk_button_new_with_label(currentlyEnabled ? _("Disable") : _("Enable"));
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_set_tooltip_text(toggleBtn, _("Enable / Disable extension"));
        gtk_widget_add_css_class(toggleBtn, "sersif-ext-row-btn");
        struct ToggleCtx {
            ExtensionsSidebarPage* self;
            std::string extId;
            bool targetEnabled;
        };
        g_signal_connect_data(
                toggleBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    auto* ctx = static_cast<ToggleCtx*>(data);
                    if (ctx->self->control && ctx->self->control->getExtensionService()) {
                        ctx->self->control->getExtensionService()->setExtensionEnabled(ctx->extId, ctx->targetEnabled);
                        ctx->self->notifyMainWindowDetailsSync(ctx->extId);
                    }
                }),
                new ToggleCtx{this, extId, !currentlyEnabled},
                +[](gpointer d, GClosure*) { delete static_cast<ToggleCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(actBox), toggleBtn);

        GtkWidget* removeBtn = gtk_button_new();
        GtkWidget* delImg = gtk_image_new_from_icon_name("edit-delete", GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(delImg), 13);
        gtk_button_set_image(GTK_BUTTON(removeBtn), delImg);
        gtk_widget_set_can_focus(removeBtn, FALSE);
        gtk_widget_set_tooltip_text(removeBtn, _("Uninstall"));
        gtk_widget_add_css_class(removeBtn, "sersif-ext-row-btn-danger");
        struct RemoveCtx {
            ExtensionsSidebarPage* self;
            std::string extId;
        };
        g_signal_connect_data(
                removeBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    auto* ctx = static_cast<RemoveCtx*>(data);
                    if (ctx->self->control && ctx->self->control->getExtensionInstaller()) {
                        std::string err;
                        if (!ctx->self->control->getExtensionInstaller()->uninstall(ctx->extId, false, &err)) {
                            gtk_label_set_text(GTK_LABEL(ctx->self->statusLabel), err.c_str());
                        } else {
                            gtk_label_set_text(GTK_LABEL(ctx->self->statusLabel), _("Extension uninstalled."));
                            ctx->self->notifyMainWindowDetailsSync(ctx->extId);
                        }
                    }
                }),
                new RemoveCtx{this, extId}, +[](gpointer d, GClosure*) { delete static_cast<RemoveCtx*>(d); },
                GConnectFlags(0));
        gtk_box_append(GTK_BOX(actBox), removeBtn);
    } else if (catalogOpt) {
        GtkWidget* installBtn = gtk_button_new_with_label(compatible ? _("Install") : _("Incompatible"));
        gtk_widget_set_can_focus(installBtn, FALSE);
        gtk_widget_set_sensitive(installBtn, compatible ? TRUE : FALSE);
        gtk_widget_add_css_class(installBtn, compatible ? "sersif-ext-row-btn-primary" : "sersif-ext-row-btn");
        struct InstallCtx {
            ExtensionsSidebarPage* self;
            srb::ext::MarketplaceExtensionEntry entry;
        };
        g_signal_connect_data(
                installBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    auto* ctx = static_cast<InstallCtx*>(data);
                    ctx->self->startMarketplaceInstall(ctx->entry);
                }),
                new InstallCtx{this, *catalogOpt},
                +[](gpointer d, GClosure*) { delete static_cast<InstallCtx*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(actBox), installBtn);
    }

    gtk_box_append(GTK_BOX(line3), actBox);
    gtk_box_append(GTK_BOX(col), line3);

    this->renderedRows.emplace_back(extId, rowEvent);
    return rowEvent;
}

void ExtensionsSidebarPage::refreshList() {
    if (!this->listBox) {
        return;
    }
    this->renderedRows.clear();
    this->pendingIconTargets.clear();
    GList* children = gtk_container_get_children(GTK_CONTAINER(this->listBox));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    const std::string locale = currentLocale();
    const bool rtl = (locale.rfind("ar", 0) == 0 || locale.rfind("he", 0) == 0);
    if (this->rootBox) {
        gtk_widget_set_direction(this->rootBox, rtl ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
    }

    auto* extSvc = this->control ? this->control->getExtensionService() : nullptr;

    std::vector<srb::ext::InstalledExtensionRecord> installed;
    std::map<std::string, srb::ext::InstalledExtensionRecord, std::less<>> installedById;
    if (extSvc) {
        installed = extSvc->getInstalledExtensions();
        for (const auto& rec: installed) {
            installedById.emplace(rec.manifest.id, rec);
        }
    }

    std::vector<const srb::ext::InstalledExtensionRecord*> visibleInstalled;
    if (this->filterMode == FilterMode::All || this->filterMode == FilterMode::Installed) {
        for (const auto& rec: installed) {
            const std::string title = rec.manifest.displayName.resolve(locale);
            const std::string summary = rec.manifest.summary.resolve(locale);
            if (matchesFilter(this->searchQuery, title, summary, rec.manifest.id)) {
                visibleInstalled.push_back(&rec);
            }
        }
    }

    std::vector<const srb::ext::MarketplaceExtensionEntry*> visibleMarket;
    if (this->filterMode == FilterMode::All || this->filterMode == FilterMode::Marketplace) {
        for (const auto& entry: this->remoteCatalog.extensions) {
            const bool isInstalled = (installedById.find(entry.id) != installedById.end());
            if (this->filterMode == FilterMode::All && isInstalled) {
                continue;
            }
            const std::string title = entry.displayName.resolve(locale);
            const std::string summary = entry.summary.resolve(locale);
            if (matchesFilter(this->searchQuery, title, summary, entry.id)) {
                visibleMarket.push_back(&entry);
            }
        }
    }

    size_t shownCount = 0;

    // 1. Installed group
    if (!visibleInstalled.empty()) {
        GtkWidget* container = addCollapsibleSection(
                trLoc(locale, "INSTALLED", "المثبّتة", "INSTALLÉES"), visibleInstalled.size(),
                this->installedSectionExpanded);
        for (const auto* rec: visibleInstalled) {
            ++shownCount;
            const auto matchedCatalog = findCatalogEntry(rec->manifest.id);
            GtkWidget* row = buildCompactExtensionRow(rec->manifest.id, *rec, matchedCatalog, false);
            gtk_box_append(GTK_BOX(container), row);
        }
    }

    // 2. Marketplace group
    if (!visibleMarket.empty()) {
        GtkWidget* container = addCollapsibleSection(
                trLoc(locale, "MARKETPLACE", "المتجر", "MARKETPLACE"), visibleMarket.size(),
                this->marketplaceSectionExpanded);
        const bool showInstalledPill = (this->filterMode == FilterMode::Marketplace);
        for (const auto* entry: visibleMarket) {
            ++shownCount;
            std::optional<srb::ext::InstalledExtensionRecord> instOpt;
            if (auto it = installedById.find(entry->id); it != installedById.end()) {
                instOpt = it->second;
            }
            GtkWidget* row = buildCompactExtensionRow(entry->id, instOpt, *entry, showInstalledPill);
            gtk_box_append(GTK_BOX(container), row);
        }
    }

    if (shownCount == 0) {
        GtkWidget* emptyCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_add_css_class(emptyCard, "sersif-ext-card");
        GtkWidget* lbl = gtk_label_new(_("No extensions installed yet. Click '.srbext' to install a local package or "
                                         "refresh to load from Sersif Marketplace."));
        setLabelStartAlign(lbl, rtl);
        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
        gtk_widget_add_css_class(lbl, "dim-label");
        gtk_box_append(GTK_BOX(emptyCard), lbl);
        gtk_box_append(GTK_BOX(this->listBox), emptyCard);
    }

    gtk_widget_show_all(this->listBox);
}

void ExtensionsSidebarPage::onInstallLocalSrbextClicked() {
    if (!this->control || !this->control->getExtensionInstaller()) {
        return;
    }
    GtkWindow* parentWin = this->control->getGtkWindow();
    GtkFileChooserNative* native = gtk_file_chooser_native_new(
            _("Install Sersif Extension (.srbext)"), parentWin, GTK_FILE_CHOOSER_ACTION_OPEN,
            _("_Install"), _("_Cancel"));

    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, _("Sersif Extension Packages (*.srbext)"));
    gtk_file_filter_add_pattern(filter, "*.srbext");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(native), filter);

    Floating3DOverlayController::setExternalObscured(true);
    const gint response = gtk_native_dialog_run(GTK_NATIVE_DIALOG(native));
    Floating3DOverlayController::setExternalObscured(false);

    if (response == GTK_RESPONSE_ACCEPT) {
        char* filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(native));
        if (filename) {
            const fs::path pkgPath =
                    fs::path(std::u8string(reinterpret_cast<const char8_t*>(filename), std::strlen(filename)));
            g_free(filename);

            srb::ext::InstallOptions opts;
            opts.allowUnsignedLocal = true;
            const auto res = this->control->getExtensionInstaller()->installFromLocalSrbext(pkgPath, opts);
            if (res.ok) {
                const std::string msg = std::string(_("Installed: ")) + res.extensionId + " v" + res.version;
                gtk_label_set_text(GTK_LABEL(this->statusLabel), msg.c_str());
                notifyMainWindowDetailsSync(res.extensionId);
            } else {
                gtk_label_set_text(GTK_LABEL(this->statusLabel), res.errorMessage.c_str());
                SrbMsgBox::showErrorToUser(parentWin, res.errorMessage);
            }
        }
    }
    g_object_unref(native);
}

void ExtensionsSidebarPage::refreshMarketplaceAsync() {
    if (!this->control || !this->control->getMarketplaceClient() || this->fetchingCatalog.exchange(true)) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(this->statusLabel), _("Checking Sersif Marketplace..."));

    auto* client = this->control->getMarketplaceClient();
    auto alive = this->aliveFlag;
    const std::string url = currentMarketplaceUrl();
    this->lastFetchedCatalogUrl = url;
    this->hasFetchedCatalog = true;
    const bool allowFile = srb::net::isLocalPathOrFileUrl(url);

    std::thread([this, client, alive, url, allowFile]() {
        auto result = client->fetchCatalog(url, allowFile, false);
        struct UiUpdate {
            ExtensionsSidebarPage* self;
            std::shared_ptr<std::atomic<bool>> alive;
            srb::ext::CatalogFetchResult res;
        };
        g_idle_add(
                +[](gpointer data) -> gboolean {
                    auto* u = static_cast<UiUpdate*>(data);
                    if (u->alive && u->alive->load()) {
                        u->self->fetchingCatalog.store(false);
                        if (u->res.ok) {
                            u->self->remoteCatalog = std::move(u->res.catalog);
                            gtk_label_set_text(
                                    GTK_LABEL(u->self->statusLabel),
                                    u->self->remoteCatalog.fromOfflineCache ? _("Offline cache loaded.") : "");
                            u->self->refreshList();
                            if (!u->self->activeExtensionId.empty()) {
                                u->self->notifyMainWindowDetailsSync(u->self->activeExtensionId);
                            }
                        } else {
                            gtk_label_set_text(GTK_LABEL(u->self->statusLabel), u->res.errorMessage.c_str());
                        }
                    }
                    delete u;
                    return G_SOURCE_REMOVE;
                },
                new UiUpdate{this, alive, std::move(result)});
    }).detach();
}

void ExtensionsSidebarPage::startMarketplaceInstall(const srb::ext::MarketplaceExtensionEntry& entry) {
    if (!this->control || !this->control->getExtensionInstaller() || this->installing.exchange(true)) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(this->statusLabel), _("Downloading and verifying package..."));
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(this->progressBar), 0.0);
    gtk_widget_show(this->progressBar);

    auto* installer = this->control->getExtensionInstaller();
    auto alive = this->aliveFlag;
    const auto pkgOpt = entry.resolvePlatformPackage();
    const bool allowFile = pkgOpt && srb::net::isLocalPathOrFileUrl(pkgOpt->downloadUrl);

    std::thread([this, installer, alive, entry, allowFile]() {
        srb::ext::InstallOptions opts;
        opts.allowFileUrl = allowFile;
        opts.onProgress = [this, alive](uint64_t dl, uint64_t total) {
            const double frac = (total > 0) ? std::clamp(static_cast<double>(dl) / static_cast<double>(total), 0.0, 1.0)
                                            : 0.5;
            struct ProgMsg {
                ExtensionsSidebarPage* self;
                std::shared_ptr<std::atomic<bool>> alive;
                double frac;
            };
            g_idle_add(
                    +[](gpointer data) -> gboolean {
                        auto* m = static_cast<ProgMsg*>(data);
                        if (m->alive && m->alive->load()) {
                            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(m->self->progressBar), m->frac);
                        }
                        delete m;
                        return G_SOURCE_REMOVE;
                    },
                    new ProgMsg{this, alive, frac});
        };

        auto res = installer->installFromMarketplace(entry, opts);
        struct DoneMsg {
            ExtensionsSidebarPage* self;
            std::shared_ptr<std::atomic<bool>> alive;
            srb::ext::InstallResult res;
        };
        g_idle_add(
                +[](gpointer data) -> gboolean {
                    auto* m = static_cast<DoneMsg*>(data);
                    if (m->alive && m->alive->load()) {
                        m->self->installing.store(false);
                        gtk_widget_hide(m->self->progressBar);
                        if (m->res.ok) {
                            const std::string msg =
                                    std::string(_("Installed: ")) + m->res.extensionId + " v" + m->res.version;
                            gtk_label_set_text(GTK_LABEL(m->self->statusLabel), msg.c_str());
                            m->self->refreshList();
                            m->self->notifyMainWindowDetailsSync(m->res.extensionId);
                        } else {
                            gtk_label_set_text(GTK_LABEL(m->self->statusLabel), m->res.errorMessage.c_str());
                        }
                    }
                    delete m;
                    return G_SOURCE_REMOVE;
                },
                new DoneMsg{this, alive, std::move(res)});
    }).detach();
}

void ExtensionsSidebarPage::enableSidebar() {
    refreshList();
    if (!this->hasFetchedCatalog || currentMarketplaceUrl() != this->lastFetchedCatalogUrl) {
        refreshMarketplaceAsync();
    }
}
void ExtensionsSidebarPage::disableSidebar() {}
void ExtensionsSidebarPage::layout() {}
std::string ExtensionsSidebarPage::getName() { return _("Extensions"); }
std::string ExtensionsSidebarPage::getIconName() { return "sersif-act-extensions"; }
bool ExtensionsSidebarPage::hasData() { return true; }
GtkWidget* ExtensionsSidebarPage::getWidget() { return this->rootBox; }

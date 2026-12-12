/*
 * Sersif Board
 *
 * VS Code-style Extensions & Marketplace Sidebar Page:
 * compact ~66px 3-line horizontal extension rows with 42x42 icons,
 * collapsible Installed & Marketplace groups, filter pills, async icon fetching,
 * `.srbext` local installer, and cross-sync with the in-app Extension Details page.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <gtk/gtk.h>

#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"
#include "gui/sidebar/AbstractSidebarPage.h"

class Control;
class ExtensionDetailsDialog;

class ExtensionsSidebarPage: public AbstractSidebarPage {
public:
    explicit ExtensionsSidebarPage(Control* control);
    ~ExtensionsSidebarPage() override;

    void enableSidebar() override;
    void disableSidebar() override;
    void layout() override;
    std::string getName() override;
    std::string getIconName() override;
    bool hasData() override;
    GtkWidget* getWidget() override;

    void refreshList();
    void refreshMarketplaceAsync();
    static void notifyMarketplaceUrlChanged();

private:
    enum class FilterMode : int {
        All = 0,
        Installed,
        Marketplace,
    };

    void buildUi();
    void onInstallLocalSrbextClicked();
    void startMarketplaceInstall(const srb::ext::MarketplaceExtensionEntry& entry);
    void openExtensionDetails(std::optional<srb::ext::InstalledExtensionRecord> installed,
                              std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry);
    void updateActiveRowHighlight();
    void notifyMainWindowDetailsSync(std::string_view extId);
    GtkWidget* buildCompactExtensionRow(const std::string& extId,
                                        const std::optional<srb::ext::InstalledExtensionRecord>& installedOpt,
                                        const std::optional<srb::ext::MarketplaceExtensionEntry>& catalogOpt,
                                        bool showInstalledPillInStore);
    GtkWidget* addCollapsibleSection(const std::string& title, size_t count, bool& expandedState);
    GtkWidget* createExtensionIconWidget(const std::optional<fs::path>& localIconPath,
                                         const std::string& remoteIconUrl, int sizePx = 42);
    [[nodiscard]] std::optional<srb::ext::MarketplaceExtensionEntry> findCatalogEntry(std::string_view extId) const;
    std::string currentLocale() const;
    std::string currentMarketplaceUrl() const;

    GtkWidget* rootBox = nullptr;
    GtkWidget* searchEntry = nullptr;
    GtkWidget* statusLabel = nullptr;
    GtkWidget* progressBar = nullptr;
    GtkWidget* listBox = nullptr;
    GtkWidget* btnFilterAll = nullptr;
    GtkWidget* btnFilterInstalled = nullptr;
    GtkWidget* btnFilterMarket = nullptr;

    FilterMode filterMode = FilterMode::All;
    std::string searchQuery;
    std::string activeExtensionId;
    bool installedSectionExpanded = true;
    bool marketplaceSectionExpanded = true;
    std::string lastFetchedCatalogUrl;
    bool hasFetchedCatalog = false;
    struct PendingIconTarget {
        GtkWidget* img = nullptr;
        std::string url;
        int sizePx = 42;

        PendingIconTarget(GtkWidget* widget, std::string iconUrl, int sz):
                img(widget), url(std::move(iconUrl)), sizePx(sz) {
            if (img) {
                g_object_add_weak_pointer(G_OBJECT(img), reinterpret_cast<gpointer*>(&img));
            }
        }
        ~PendingIconTarget() {
            if (img) {
                g_object_remove_weak_pointer(G_OBJECT(img), reinterpret_cast<gpointer*>(&img));
                img = nullptr;
            }
        }
        PendingIconTarget(const PendingIconTarget&) = delete;
        PendingIconTarget& operator=(const PendingIconTarget&) = delete;
    };

    std::vector<std::pair<std::string, GtkWidget*>> renderedRows;
    srb::ext::MarketplaceCatalog remoteCatalog;
    std::map<std::string, std::string, std::less<>> iconBytesCache;
    std::set<std::string, std::less<>> pendingIconFetches;
    uint64_t nextIconReqId = 1;
    std::unordered_map<uint64_t, std::unique_ptr<PendingIconTarget>> pendingIconTargets;
    std::unique_ptr<ExtensionDetailsDialog> detailsDialog;
    std::shared_ptr<std::atomic<bool>> aliveFlag;
    std::atomic<bool> fetchingCatalog{false};
    std::atomic<bool> installing{false};
};

/*
 * Sersif Board
 *
 * VS Code-style Extensions & Marketplace Sidebar Page
 * Powered asynchronously by sersif::service::MarketplaceService
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include "gui/sidebar/AbstractSidebarPage.h"
#include "service/MarketplaceService.h"

class Control;

class SersifExtensionsSidebarPage: public AbstractSidebarPage {
public:
    explicit SersifExtensionsSidebarPage(Control* control);
    ~SersifExtensionsSidebarPage() override;

public:
    void enableSidebar() override;
    void disableSidebar() override;
    void layout() override;

    std::string getName() override;
    std::string getIconName() override;
    bool hasData() override;
    GtkWidget* getWidget() override;

    void documentChanged(DocumentChangeType type) override;

    void refreshMarketplace();

private:
    void buildUi();
    void rebuildLists();
    void rebuildInstalledList(const std::string& queryLower);
    void rebuildMarketplaceList(const std::string& queryLower);
    void setBusy(bool busy);
    void showBanner(const std::string& text, bool isError);
    void clearContainer(GtkWidget* box);
    void toggleUrlConfigBar();
    void onApplyMarketplaceUrl();
    void onBrowseLocalCatalog();
    void installExtension(const sersif::service::MarketplaceExtension& ext);
    void openExtensionDetailById(const std::string& extId,
                                 const sersif::service::MarketplaceExtension* marketExtOverride = nullptr);
    void syncDetailViewIfOpen(const std::string& extId);

private:
    std::unique_ptr<sersif::service::MarketplaceService> marketplaceService;
    sersif::service::MarketplaceCatalogResult lastCatalog;
    bool hasLoadedOnce = false;
    bool busy = false;
    bool installedExpanded = true;
    bool marketExpanded = true;
    std::string installingId;

    GtkWidget* rootBox = nullptr;
    GtkWidget* spinnerWidget = nullptr;
    GtkWidget* urlBarBox = nullptr;
    GtkWidget* urlEntry = nullptr;
    GtkWidget* searchEntry = nullptr;
    GtkWidget* statusBanner = nullptr;
    GtkWidget* statusBannerLbl = nullptr;

    GtkWidget* installedChevronLbl = nullptr;
    GtkWidget* installedCountLbl = nullptr;
    GtkWidget* installedListBox = nullptr;

    GtkWidget* marketChevronLbl = nullptr;
    GtkWidget* marketCountLbl = nullptr;
    GtkWidget* marketListBox = nullptr;
    GtkWidget* marketErrorBox = nullptr;
    GtkWidget* marketErrorLbl = nullptr;
};

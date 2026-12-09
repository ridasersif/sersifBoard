/*
 * Sersif Board
 *
 * VS Code-style Source Control (Git + Commit Graph) Sidebar Page
 * Powered asynchronously by sersif::service::GitService
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include "gui/sidebar/AbstractSidebarPage.h"
#include "model/DocumentChangeType.h"
#include "service/GitService.h"

class Control;

class SersifGitSidebarPage: public AbstractSidebarPage {
public:
    explicit SersifGitSidebarPage(Control* control);
    ~SersifGitSidebarPage() override;

public:
    void enableSidebar() override;
    void disableSidebar() override;
    void layout() override;

    std::string getName() override;
    std::string getIconName() override;
    bool hasData() override;
    GtkWidget* getWidget() override;

    void documentChanged(DocumentChangeType type) override;

    /// Request an immediate asynchronous refresh in the background without blocking UI.
    void requestBackgroundRefresh();

    /// Coalesce rapid triggers (e.g., auto-saves during drawing) before refreshing in background.
    void scheduleDebouncedRefresh(guint delayMs = 450);

    /// Register a callback invoked with total pending change count (for Activity Bar badge).
    void setChangeCountCallback(std::function<void(size_t)> cb);

private:
    void buildUi();
    void applySnapshot(sersif::service::GitRepoSnapshot snap);
    void rebuildChangesLists();
    void rebuildGraphList();
    void updateBranchMenu();
    void setBusy(bool busy, const std::string& statusHint = {});
    void showStatusBanner(const std::string& text, bool isError);
    void clearContainer(GtkWidget* box);

    void onCommitClicked();
    void onInitRepoClicked();
    void onStageAllClicked();
    void onUnstageAllClicked();
    void onDiscardAllClicked();
    void onNewBranchPrompt();
    void openDiffPreview(const std::string& relPath, bool staged, bool untracked);

    std::string resolveWorkspaceDirectory() const;

private:
    std::unique_ptr<sersif::service::GitService> gitService;
    sersif::service::GitRepoSnapshot lastSnapshot;
    std::function<void(size_t)> changeCountCallback;

    guint startupTimerId = 0;
    guint debounceTimerId = 0;
    bool active = false;
    bool busy = false;
    bool stagedExpanded = true;
    bool changesExpanded = true;
    bool graphExpanded = true;

    GtkWidget* rootBox = nullptr;
    GtkWidget* spinnerWidget = nullptr;
    GtkWidget* statusBanner = nullptr;
    GtkWidget* statusBannerLbl = nullptr;

    // Header & branch controls
    GtkWidget* branchBtn = nullptr;
    GtkWidget* branchLabel = nullptr;
    GtkWidget* syncBadgeLabel = nullptr;

    // Stacked states: not-a-repo vs active-repo
    GtkWidget* contentStack = nullptr;
    GtkWidget* emptyBox = nullptr;
    GtkWidget* emptyDescLbl = nullptr;
    GtkWidget* initRepoBtn = nullptr;
    GtkWidget* repoBox = nullptr;

    // Commit box
    GtkWidget* commitEntry = nullptr;
    GtkWidget* commitBtn = nullptr;

    // Changes lists
    GtkWidget* stagedSectionBox = nullptr;
    GtkWidget* stagedChevronLbl = nullptr;
    GtkWidget* stagedCountLbl = nullptr;
    GtkWidget* stagedListBox = nullptr;

    GtkWidget* changesSectionBox = nullptr;
    GtkWidget* changesChevronLbl = nullptr;
    GtkWidget* changesCountLbl = nullptr;
    GtkWidget* changesListBox = nullptr;
    GtkWidget* cleanTreeLbl = nullptr;

    // Commit graph section
    GtkWidget* graphChevronLbl = nullptr;
    GtkWidget* graphListBox = nullptr;
};

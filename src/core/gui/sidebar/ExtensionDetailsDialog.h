/*
 * Sersif Board
 *
 * VS Code-style Extension Detail View (both standalone GtkWindow modal and
 * embedded `#sersifExtensionDetailsPage` workspace view inside `#sersifCanvasOverlay`):
 * displays 88x88 SVG icon, publisher verification, downloads, golden star
 * rating, live Install/Update/Enable/Disable/Uninstall actions, safe Markdown
 * README & CHANGELOG tabs, grouped Features & Capabilities, and metadata panel.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <gtk/gtk.h>

#include "extensions/ExtensionManifest.h"
#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"

class Control;

struct ExtensionDetailsContext {
    std::optional<srb::ext::InstalledExtensionRecord> installed;
    std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry;
    std::function<void()> onStateChanged;
    std::function<void()> onClosed;
};

class ExtensionDetailsDialog {
public:
    // Standalone modal GtkWindow constructor (preserved for unit tests & fallback callers)
    ExtensionDetailsDialog(GtkWindow* parent, Control* control, ExtensionDetailsContext ctx);

    // Embedded in-app workspace page mounted inside #sersifCanvasOverlay
    ExtensionDetailsDialog(GtkOverlay* hostOverlay, Control* control);

    ~ExtensionDetailsDialog();

    ExtensionDetailsDialog(const ExtensionDetailsDialog&) = delete;
    ExtensionDetailsDialog& operator=(const ExtensionDetailsDialog&) = delete;

    void present();
    void open(ExtensionDetailsContext ctx);
    void close();
    void updateTheme();

    [[nodiscard]] bool isEmbeddedMode() const noexcept { return embeddedMode; }
    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] std::string getActiveExtensionId() const;
    [[nodiscard]] bool hasCatalogEntry() const noexcept { return context.catalogEntry.has_value(); }

    void refreshFromExternalState(std::optional<srb::ext::InstalledExtensionRecord> installed,
                                  std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry);
    void refreshFromExternalInstalled(std::optional<srb::ext::InstalledExtensionRecord> installed);

    [[nodiscard]] GtkWidget* getWindow() const noexcept { return window; }
    [[nodiscard]] GtkWidget* getEmbeddedWidget() const noexcept { return eventBackdrop; }

    /**
     * Convert untrusted Markdown into safe Pango markup.
     * Sanitizes invalid UTF-8 with `g_utf8_make_valid` and escapes ALL raw text
     * with `g_markup_escape_text` before applying Pango formatting tags.
     */
    [[nodiscard]] static std::string markdownToSafePangoMarkup(std::string_view markdown);

    [[nodiscard]] static std::string formatDownloadsCount(int64_t downloads);
    [[nodiscard]] static std::string formatBytesSize(uint64_t bytes);

private:
    void buildUi();
    void buildEmbeddedUi();
    void buildSharedBody(GtkWidget* root, bool includeHeaderCloseBtn);
    void applyThemeCss();
    void applyDirectionality();
    void populateAll(bool resetTabAndScroll);
    void populateTabBar();
    void populateHeader();
    void populateActionButtons();
    void populateDetailsTab();
    void renderDetailsMarkdown(const std::string& markdown, const fs::path& localBaseDir,
                               const std::string& remoteBaseUrl);
    void populateFeaturesTab();
    void populateChangelogTab();
    void populateMetadataSidebar();
    void loadHeaderIcon();
    void fetchRemoteTextAsync(const std::string& url, GtkWidget* targetLabel, std::string fallbackText,
                              bool renderAsDetails = false);
    void triggerInstallOrUpdate();
    void triggerToggleEnabled();
    void triggerUninstall();
    void refreshFromService();
    void setObscuredOverlay(bool obscured);

    [[nodiscard]] std::string currentLocale() const;
    [[nodiscard]] bool isRtlLocale() const;
    [[nodiscard]] std::string resolveExtensionId() const;
    [[nodiscard]] std::string resolveTitle() const;
    [[nodiscard]] std::string resolveSummary() const;
    [[nodiscard]] std::string resolveVersion() const;
    [[nodiscard]] std::string resolvePublisher() const;
    [[nodiscard]] std::string resolveLicense() const;
    [[nodiscard]] std::string resolveAttribution() const;
    [[nodiscard]] std::string resolveRepository() const;
    [[nodiscard]] bool resolveVerified() const;

    GtkWindow* parentWindow = nullptr;
    GtkOverlay* hostOverlay = nullptr;
    Control* control = nullptr;
    ExtensionDetailsContext context;

    bool embeddedMode = false;
    bool obscuredOverlay = false;

    GtkWidget* window = nullptr;
    GtkWidget* eventBackdrop = nullptr;
    GtkWidget* rootBox = nullptr;
    GtkWidget* topTabTitleLbl = nullptr;
    GtkWidget* topTabIcon = nullptr;
    GtkWidget* mainStack = nullptr;
    GtkWidget* detailsScrollWin = nullptr;
    GtkWidget* featuresScrollWin = nullptr;
    GtkWidget* changelogScrollWin = nullptr;
    GtkWidget* sideScrollWin = nullptr;

    GtkWidget* headerIcon = nullptr;
    GtkWidget* headerTitleLbl = nullptr;
    GtkWidget* headerVersionBadge = nullptr;
    GtkWidget* headerStatusBadge = nullptr;
    GtkWidget* headerPublisherLbl = nullptr;
    GtkWidget* headerVerifiedBadge = nullptr;
    GtkWidget* headerDownloadsLbl = nullptr;
    GtkWidget* headerRatingLbl = nullptr;
    GtkWidget* headerSummaryLbl = nullptr;
    GtkWidget* headerActionsBox = nullptr;
    GtkWidget* actionStatusLbl = nullptr;
    GtkWidget* actionProgressBar = nullptr;

    GtkWidget* detailsBox = nullptr;
    GtkWidget* featuresBox = nullptr;
    GtkWidget* changelogMarkupLbl = nullptr;
    GtkWidget* metadataBox = nullptr;

    GtkCssProvider* cssProvider = nullptr;
    gulong destroySignalId = 0;
    uint64_t contentEpoch = 0;
    std::shared_ptr<std::atomic_bool> alive = std::make_shared<std::atomic_bool>(true);
    std::atomic<bool> actionInFlight{false};
    std::string activeActionExtId;
    std::string lastDisplayedExtId;
};

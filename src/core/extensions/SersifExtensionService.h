/*
 * Sersif Board
 *
 * Core Extension Service: lazy manifest discovery, enabled/disabled state,
 * isolated multi-language JSON-RPC 2.0 host lifecycle, Board RPC dispatcher,
 * and aggregated views for all 7 native UI contribution points.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "ExtensionManifest.h"
#include "JsonRpcHostManager.h"
#include "filesystem.h"
#include "model/PageRef.h"
#include "util/JsonValue.h"

class Control;

namespace srb::ext {

struct InstalledExtensionRecord {
    ExtensionManifest manifest;
    bool enabled = true;
    HostResponsiveState hostState = HostResponsiveState::Stopped;
    std::string lastError;
};

struct RegisteredShapeItem {
    std::string extensionId;
    fs::path installDir;
    ShapeContribution spec;
};

struct RegisteredToolbarTool {
    std::string extensionId;
    std::string canonicalToolId;  // "EXT::<extId>::<toolId>"
    std::string canonicalCommandId;
    fs::path installDir;
    ToolbarToolContribution spec;
};

struct RegisteredSelectionAction {
    std::string extensionId;
    std::string canonicalCommandId;
    fs::path installDir;
    SelectionActionContribution spec;
};

struct RegisteredPdfDockAction {
    std::string extensionId;
    std::string canonicalCommandId;
    fs::path installDir;
    PdfDockActionContribution spec;
};

struct RegisteredSidePanel {
    std::string extensionId;
    fs::path installDir;
    SidePanelContribution spec;
};

struct RegisteredCommand {
    std::string extensionId;
    std::string canonicalCommandId;
    CommandContribution spec;
};

using ExtensionChangeListener = std::function<void()>;

struct WebviewLaunchRequest {
    std::string extensionId;
    fs::path installDir;
    std::string title;
    std::string entry;                  // relative path inside extension (may include ?query/#fragment)
    std::string target = "floating3d";  // "floating3d" | "panel"
    std::string inspectorMode;          // "" | "3d" | "controls" | "studio" | "none"
    bool fillCanvas = false;
    bool networkAllowed = false;
    double defaultWidth = 460.0;
    double defaultHeight = 380.0;
    std::vector<std::string> localResourceRoots;
};

using OverlayLaunchCallback = std::function<bool(const WebviewLaunchRequest&, std::string* errorOut)>;
using ExtensionNotificationCallback = std::function<void(std::string_view extId, std::string_view message)>;
using ShapesDrawerToggleCallback = std::function<void(std::string_view extId)>;

/**
 * Central manager for installed Sersif Board extensions (Phase 1–3).
 * Guaranteed zero child processes spawned on startup (strict lazy activation).
 */
class SersifExtensionService {
public:
    explicit SersifExtensionService(Control* control, fs::path extensionsRoot = {});
    ~SersifExtensionService();

    SersifExtensionService(const SersifExtensionService&) = delete;
    SersifExtensionService& operator=(const SersifExtensionService&) = delete;

    [[nodiscard]] const fs::path& getExtensionsRoot() const noexcept { return extensionsRoot; }
    [[nodiscard]] fs::path getExtensionStorageDir(std::string_view extId) const;

    /**
     * Lazy discovery: reads ONLY `extension.json` files inside `extensionsRoot`.
     * Never spawns extension host processes during scan.
     */
    size_t scanInstalledExtensions();

    /**
     * Shutdown all active extension host processes cleanly.
     */
    void shutdownAllHosts();

    [[nodiscard]] std::vector<InstalledExtensionRecord> getInstalledExtensions() const;
    [[nodiscard]] std::optional<InstalledExtensionRecord> findExtension(std::string_view extId) const;
    [[nodiscard]] size_t getActiveHostCount() const;

    bool setExtensionEnabled(std::string_view extId, bool enabled);
    bool stopExtensionHost(std::string_view extId);

    /**
     * Aggregated views across enabled extensions for all 7 native UI contribution points.
     */
    [[nodiscard]] std::vector<RegisteredShapeItem> getShapesContributions() const;
    [[nodiscard]] std::vector<RegisteredShapeItem> getLegacyShapesMenuContributions() const;
    [[nodiscard]] std::vector<RegisteredToolbarTool> getToolbarToolContributions() const;
    [[nodiscard]] std::vector<RegisteredSelectionAction> getSelectionBarContributions() const;
    [[nodiscard]] std::vector<RegisteredPdfDockAction> getPdfDockContributions() const;
    [[nodiscard]] std::vector<RegisteredSidePanel> getSidePanelContributions() const;
    [[nodiscard]] std::vector<RegisteredCommand> getCommandContributions() const;

    /**
     * Execute an extension command (canonical `ext.<id>.<cmd>` or explicit extId + localCommand).
     * Lazily activates the extension host if needed.
     */
    bool executeCommand(std::string_view extId, std::string_view localCommand,
                        const srb::json::JsonValue& args = srb::json::JsonValue::object(),
                        std::string* errorOut = nullptr);

    bool executeCanonicalCommand(std::string_view canonicalCommandId,
                                 const srb::json::JsonValue& args = srb::json::JsonValue::object(),
                                 std::string* errorOut = nullptr);

    /**
     * Zero-code direct canvas insertion for an SVG or PNG asset inside an extension package.
     */
    bool insertShapeAsset(std::string_view extId, const ShapeContribution& shape, std::string* errorOut = nullptr);

    /**
     * Open a transparent floating 3D / WebView overlay for an extension shape or entry.
     */
    void setOverlayLaunchCallback(OverlayLaunchCallback cb);
    void setNotificationCallback(ExtensionNotificationCallback cb);
    void setShapesDrawerToggleCallback(ShapesDrawerToggleCallback cb);
    bool openShapeWebview(std::string_view extId, const ShapeContribution& shape, std::string* errorOut = nullptr);
    bool openWebviewEntry(std::string_view extId, std::string_view entry, std::string_view title = {},
                          std::string_view target = "floating3d", double width = 460.0, double height = 380.0,
                          std::string* errorOut = nullptr, std::string_view inspectorMode = {},
                          bool fillCanvas = false);

    /**
     * Dispatch an inbound Board RPC request from an extension host (exposed for direct unit testing too).
     */
    srb::json::JsonValue dispatchBoardRpc(std::string_view extId, std::string_view method,
                                          const srb::json::JsonValue& params, bool& handled, int& errCode,
                                          std::string& errMsg);

    /**
     * Persist / query per-extension setting values (`extensions.<extId>.<key>`).
     */
    srb::json::JsonValue getExtensionSetting(std::string_view extId, std::string_view key,
                                             const srb::json::JsonValue& defaultVal = {}) const;
    void setExtensionSetting(std::string_view extId, std::string_view key, const srb::json::JsonValue& val);

    /**
     * Subscribe to registry changes (install, uninstall, enable, disable, scan).
     */
    using ListenerId = uint64_t;
    ListenerId addChangeListener(ExtensionChangeListener listener);
    void removeChangeListener(ListenerId id);
    [[nodiscard]] std::weak_ptr<const std::atomic_bool> getLifetimeToken() const noexcept { return lifetimeToken; }

    /**
     * Notify live extensions when theme or locale changes.
     */
    void notifyThemeChanged(std::string_view themeId, bool isLight);
    void notifyLocaleChanged(std::string_view locale, std::string_view direction);

private:
    void loadStateFile();
    void saveStateFile() const;
    void notifyListeners();

    JsonRpcHostProcess* ensureHostActivated(std::string_view extId, std::string& errorOut);
    srb::json::JsonValue buildInitializeParams(const ExtensionManifest& manifest) const;

    bool insertImageDataOnPage(const PageRef& targetPage, std::string binaryData, double x, double y, double width,
                               double height, bool centerIfUnset, std::string* errorOut,
                               std::string extensionMetadata = {});
    bool insertSvgDataOnPage(const PageRef& targetPage, std::string_view svgUtf8, double x, double y, double width,
                             double height, bool centerIfUnset, std::string* errorOut);

    Control* control = nullptr;
    fs::path extensionsRoot;

    mutable std::mutex mtx;
    std::map<std::string, InstalledExtensionRecord, std::less<>> extensions;
    std::set<std::string, std::less<>> disabledExtensionIds;
    std::map<std::string, srb::json::JsonValue, std::less<>> extensionSettings;  // key: "<extId>.<settingKey>"
    std::map<std::string, std::unique_ptr<JsonRpcHostProcess>, std::less<>> activeHosts;
    struct ListenerEntry {
        ListenerId id = 0;
        ExtensionChangeListener cb;
    };

    std::vector<ListenerEntry> listeners;
    ListenerId nextListenerId = 1;
    std::shared_ptr<std::atomic_bool> lifetimeToken = std::make_shared<std::atomic_bool>(true);
    OverlayLaunchCallback overlayLaunchCb;
    ExtensionNotificationCallback notificationCb;
    ShapesDrawerToggleCallback shapesDrawerToggleCb;
};

}  // namespace srb::ext

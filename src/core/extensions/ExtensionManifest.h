/*
 * Sersif Board
 *
 * Extension manifest (`extension.json`) data structures, parser, validator,
 * localized text resolver, and targetPlatform matcher.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "filesystem.h"
#include "util/JsonValue.h"

namespace srb::ext {

struct LocalizedText {
    std::map<std::string, std::string, std::less<>> translations;

    [[nodiscard]] bool empty() const noexcept { return translations.empty(); }
    [[nodiscard]] std::string resolve(std::string_view locale) const;
    static LocalizedText fromJson(const srb::json::JsonValue* val, std::string_view fallback = {});
};

enum class RuntimeKind : uint8_t {
    ZeroCode = 0,
    Native,
    Script,
    Wasm,
    LegacyLua,
};

struct RuntimeSpec {
    RuntimeKind kind = RuntimeKind::ZeroCode;
    std::string command;  // relative path inside package or interpreter name
    std::vector<std::string> args;
};

struct CapabilitiesSpec {
    std::string network = "none";                  // "none" | "allowlist"
    std::string filesystem = "package-read-only";  // "package-read-only" | "storage-rw"
    std::vector<std::string> boardWrite;           // "insertImage", "insertSvg", "insertStrokes", "insertLatex"
    bool clipboard = false;
};

struct ShapeContribution {
    std::string id;
    LocalizedText label;
    std::string icon;          // relative SVG/PNG path inside extension
    std::string asset;         // optional zero-code SVG/PNG asset to insert directly on canvas
    std::string webviewEntry;  // optional relative HTML entry (with optional ?query/#fragment) for 3D/webview overlay
    std::string inspectorMode; // optional: "" | "3d" | "controls" | "studio" | "none"
    bool fillCanvas = false;
    std::string command;
    std::string group;
    double defaultWidth = 180.0;
    double defaultHeight = 180.0;
    bool hasCustomDimensions = false;
    bool showInLegacyMenu = true;
    bool hasExplicitShowInLegacyMenu = false;
};

struct ToolbarToolContribution {
    std::string id;
    LocalizedText label;
    LocalizedText description;
    std::string icon;
    std::string defaultToolbar = "toolbarTop2";
    bool defaultExcluded = false;
    std::string command;
};

struct SelectionActionContribution {
    std::string id;
    LocalizedText tooltip;
    std::string icon;
    std::string command;
    std::string when;
};

struct PdfDockActionContribution {
    std::string id;
    std::string location = "dockHeader";  // "dockHeader" | "selectionToolbox"
    LocalizedText label;
    std::string icon;
    std::string command;
    std::string when;
};

struct SidePanelContribution {
    std::string id;
    LocalizedText title;
    std::string icon;
    int order = 100;
    std::string kind = "declarative";  // "declarative" | "webview"
    std::string entry;                 // relative path to UI JSON or HTML
    bool retainContextWhenHidden = false;
    std::vector<std::string> localResourceRoots;
};

struct CommandContribution {
    std::string command;  // local command id
    LocalizedText title;
    std::string category = "Extensions";
    std::string keybinding;
    std::string webviewEntry;  // optional relative HTML entry for zero-code webview/3D launch
    std::string inspectorMode; // optional: "" | "3d" | "controls" | "studio" | "none"
    bool fillCanvas = false;
    std::string action;        // optional built-in host action (e.g. "shapesDrawer")
};

struct SettingPropertySpec {
    std::string key;
    std::string type = "string";  // "boolean" | "integer" | "number" | "string" | "enum"
    LocalizedText title;
    LocalizedText description;
    srb::json::JsonValue defaultValue;
    std::vector<std::string> enumValues;
    std::optional<double> minimum;
    std::optional<double> maximum;
};

struct SettingsContribution {
    LocalizedText title;
    std::vector<SettingPropertySpec> properties;
};

struct ContributionsSpec {
    std::vector<ShapeContribution> shapesMenu;
    std::vector<ToolbarToolContribution> toolbarTools;
    std::vector<SelectionActionContribution> selectionBarActions;
    std::vector<PdfDockActionContribution> pdfDockActions;
    std::vector<SidePanelContribution> sidePanels;
    std::vector<CommandContribution> commandPalette;
    std::optional<SettingsContribution> settings;
};

struct ExtensionManifest {
    int schemaVersion = 1;
    std::string id;
    std::string publisher;
    std::string name;
    LocalizedText displayName;
    LocalizedText summary;
    std::string version;
    std::string minSersifVersion;
    std::string targetPlatform = "universal";
    RuntimeSpec runtime;
    std::string license;
    std::string attribution;
    std::string homepage;
    std::string repository;
    std::string readme = "README.md";
    std::string changelog = "CHANGELOG.md";
    bool verifiedPublisher = false;
    std::vector<std::string> categories;
    std::vector<std::string> keywords;
    std::string icon;
    CapabilitiesSpec capabilities;
    std::vector<std::string> activationEvents;
    ContributionsSpec contributes;

    // Runtime-resolved directory (not serialized in extension.json)
    fs::path installDir;
    bool verifiedSignature = false;

    /**
     * Collect both explicit activationEvents and implicit events derived from contributes.
     */
    [[nodiscard]] std::set<std::string> allActivationEvents() const;
};

struct ManifestParseResult {
    std::optional<ExtensionManifest> manifest;
    std::string error;

    [[nodiscard]] bool ok() const noexcept { return manifest.has_value(); }
};

/**
 * Compile-time target platform identifier for the running binary
 * ("win32-x64", "win32-arm64", "linux-x64", "linux-arm64", "darwin-x64", "darwin-arm64").
 */
[[nodiscard]] std::string_view getHostTargetPlatform() noexcept;

[[nodiscard]] bool isPlatformCompatible(std::string_view targetPlatform,
                                        std::string_view hostPlatform = getHostTargetPlatform()) noexcept;

[[nodiscard]] bool isValidExtensionId(std::string_view id) noexcept;

/**
 * Canonical command identifier preventing cross-publisher collisions:
 *   ext.<extId>.<localCommand>
 */
[[nodiscard]] std::string makeCanonicalCommandId(std::string_view extId, std::string_view localCommand);

/**
 * Resolve a safe relative path strictly inside `installDir` (rejects `..` and escapes).
 */
[[nodiscard]] std::optional<fs::path> resolveSafeExtensionAssetPath(const fs::path& installDir,
                                                                    std::string_view relPath);

[[nodiscard]] ManifestParseResult parseExtensionManifest(std::string_view jsonText);
[[nodiscard]] ManifestParseResult parseExtensionManifestFile(const fs::path& manifestFile);

/**
 * Safe non-Turing-complete boolean expression evaluator for `when`, `visibleWhen`, `enabledWhen`.
 * Enforces max length <= 256 chars and max recursion depth <= 8.
 */
[[nodiscard]] bool evaluateWhenExpression(std::string_view expr,
                                          const std::map<std::string, srb::json::JsonValue, std::less<>>& context);

}  // namespace srb::ext

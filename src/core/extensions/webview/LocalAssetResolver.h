/*
 * Sersif Board
 *
 * Offline-first local asset resolver for `sersif-ext://<extId>/<relPath>` URIs.
 * Enforces strict path containment, symlink rejection, MIME typing for ES modules,
 * CORS headers, HTTP Range requests, and strict offline Content-Security-Policy.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "filesystem.h"

namespace srb::webview {

struct AssetResponse {
    int statusCode = 200;
    std::string statusReason = "OK";
    std::string contentType = "application/octet-stream";
    std::string contentSecurityPolicy;
    std::string accessControlAllowOrigin = "*";
    std::string acceptRanges = "bytes";
    std::string contentRange;
    std::string body;

    [[nodiscard]] std::string formatHttpHeaders() const;
};

class LocalAssetResolver {
public:
    LocalAssetResolver(std::string extensionId, fs::path installDir, std::vector<fs::path> localResourceRoots = {},
                       bool networkAllowed = false);

    /**
     * Parse `sersif-ext://<extId>/<relPath>[?query][#fragment]`.
     * Returns `{extId, relPath}` with query/fragment stripped.
     */
    [[nodiscard]] static std::optional<std::pair<std::string, std::string>> parseSersifExtUri(std::string_view uri);

    /**
     * Guess MIME Content-Type from filename/extension.
     */
    [[nodiscard]] static std::string mimeTypeForPath(std::string_view pathOrExt);

    /**
     * Resolve a full `sersif-ext://...` URI (verifies extensionId matches).
     */
    [[nodiscard]] AssetResponse resolveUri(std::string_view uri, std::string_view rangeHeader = {}) const;

    /**
     * Resolve a relative path (may include `?query` / `#fragment`, which are stripped before path resolution).
     */
    [[nodiscard]] AssetResponse resolveRelativePath(std::string_view relPath, std::string_view rangeHeader = {}) const;

    [[nodiscard]] const std::string& getExtensionId() const noexcept { return extensionId; }
    [[nodiscard]] const fs::path& getInstallDir() const noexcept { return installDir; }
    [[nodiscard]] bool isNetworkAllowed() const noexcept { return networkAllowed; }

private:
    std::string extensionId;
    fs::path installDir;
    fs::path canonInstallDir;
    std::vector<fs::path> canonAllowedRoots;
    bool networkAllowed = false;
};

}  // namespace srb::webview

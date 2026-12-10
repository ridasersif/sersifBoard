/*
 * Sersif Board
 *
 * In-app update check via GitHub Releases
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace srb::update {

inline constexpr std::string_view GITHUB_LATEST_RELEASE_API_URL =
        "https://api.github.com/repos/ridasersif/sersifBoard/releases/latest";
inline constexpr std::string_view GITHUB_RELEASES_PAGE_URL =
        "https://github.com/ridasersif/sersifBoard/releases";
inline constexpr std::string_view GITHUB_REPO_HTML_PREFIX =
        "https://github.com/ridasersif/sersifBoard/";

struct SemanticVersion {
    int major{0};
    int minor{0};
    int patch{0};
    std::string prerelease;  // e.g., "rc1", "beta", "dev" (from ~dev or -beta)
    std::string buildMeta;   // e.g., "sersif" (from +sersif, ignored for ordering)
    bool valid{false};
};

struct GitHubReleaseInfo {
    std::string tagName;      // e.g., "v1.4.0" or "v1.3.9+sersif"
    std::string releaseName;  // e.g., "Sersif Board 1.4.0"
    std::string htmlUrl;      // e.g., "https://github.com/ridasersif/sersifBoard/releases/tag/v1.4.0"
    bool draft{false};
    bool prerelease{false};
};

enum class UpdateStatus {
    UpToDate,
    UpdateAvailable,
    SkippedPrereleaseOrDraft,
    NetworkOrParseError
};

struct UpdateCheckResult {
    UpdateStatus status{UpdateStatus::NetworkOrParseError};
    std::string currentVersion;
    std::string latestVersion;
    std::string releaseUrl;
    std::string releaseName;
    std::string errorMessage;
};

SemanticVersion parseVersion(std::string_view raw);

int compareVersions(const SemanticVersion& a, const SemanticVersion& b);

bool isNewerVersion(std::string_view currentRaw, std::string_view candidateRaw);

std::string sanitizeReleaseUrl(std::string_view url);

std::optional<GitHubReleaseInfo> parseGitHubLatestReleaseJson(std::string_view json);

UpdateCheckResult evaluateReleaseResponse(std::string_view currentVersion, std::string_view json);

UpdateCheckResult fetchLatestReleaseResult(std::string_view currentVersion,
                                           std::string_view apiUrl = GITHUB_LATEST_RELEASE_API_URL);

}  // namespace srb::update

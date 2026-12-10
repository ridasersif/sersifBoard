/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#include <array>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "util/UpdateCheck.h"

namespace {
using namespace srb::update;
}  // namespace

TEST(UtilUpdateCheck, parseVersionValidCases) {
    {
        const auto v = parseVersion("1.3.8");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 3);
        EXPECT_EQ(v.patch, 8);
        EXPECT_TRUE(v.prerelease.empty());
        EXPECT_TRUE(v.buildMeta.empty());
    }
    {
        const auto v = parseVersion("  v1.3.8+sersif \n");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 3);
        EXPECT_EQ(v.patch, 8);
        EXPECT_TRUE(v.prerelease.empty());
        EXPECT_EQ(v.buildMeta, "sersif");
    }
    {
        const auto v = parseVersion("V2.4");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 2);
        EXPECT_EQ(v.minor, 4);
        EXPECT_EQ(v.patch, 0);
        EXPECT_TRUE(v.prerelease.empty());
        EXPECT_TRUE(v.buildMeta.empty());
    }
    {
        const auto v = parseVersion("1.4.0~dev");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 4);
        EXPECT_EQ(v.patch, 0);
        EXPECT_EQ(v.prerelease, "dev");
        EXPECT_TRUE(v.buildMeta.empty());
    }
    {
        const auto v = parseVersion("v1.4.0-beta.2+sersif");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 4);
        EXPECT_EQ(v.patch, 0);
        EXPECT_EQ(v.prerelease, "beta.2");
        EXPECT_EQ(v.buildMeta, "sersif");
    }
    {
        const auto v = parseVersion("1.3.8+dev");
        EXPECT_TRUE(v.valid);
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 3);
        EXPECT_EQ(v.patch, 8);
        EXPECT_TRUE(v.prerelease.empty());
        EXPECT_EQ(v.buildMeta, "dev");
    }
}

TEST(UtilUpdateCheck, parseVersionInvalidCases) {
    EXPECT_FALSE(parseVersion("").valid);
    EXPECT_FALSE(parseVersion("   ").valid);
    EXPECT_FALSE(parseVersion("v").valid);
    EXPECT_FALSE(parseVersion("1").valid);
    EXPECT_FALSE(parseVersion("1.2.3.4").valid);
    EXPECT_FALSE(parseVersion("-1.2.3").valid);
    EXPECT_FALSE(parseVersion("1.-2.3").valid);
    EXPECT_FALSE(parseVersion("1.2.abc").valid);
    EXPECT_FALSE(parseVersion("1.2.3-").valid);
    EXPECT_FALSE(parseVersion("1.2.3~").valid);
    EXPECT_FALSE(parseVersion("1.2.3+").valid);
    EXPECT_FALSE(parseVersion("not-a-version").valid);
    EXPECT_FALSE(parseVersion("99999999999999999999.0.0").valid);
    EXPECT_FALSE(parseVersion("1.99999999999999999999.0").valid);
    EXPECT_FALSE(parseVersion("1.2.99999999999999999999").valid);
}

TEST(UtilUpdateCheck, versionComparisonAndOrdering) {
    EXPECT_EQ(compareVersions(parseVersion("1.3.8+sersif"), parseVersion("v1.3.8")), 0);
    EXPECT_EQ(compareVersions(parseVersion("1.3.8+sersif"), parseVersion("v1.3.8+sersif")), 0);
    EXPECT_EQ(compareVersions(parseVersion("1.3.8+sersif"), parseVersion("1.3.8+other")), 0);
    EXPECT_EQ(compareVersions(parseVersion("01.03.08"), parseVersion("1.3.8")), 0);
    EXPECT_FALSE(isNewerVersion("1.3.8+sersif", "v1.3.8"));
    EXPECT_FALSE(isNewerVersion("1.3.8+sersif", "v1.3.8+sersif"));
    EXPECT_FALSE(isNewerVersion("1.3.8+sersif", "v1.3.7"));

    EXPECT_TRUE(isNewerVersion("1.3.8+sersif", "v1.3.9"));
    EXPECT_TRUE(isNewerVersion("1.3.8+sersif", "v1.3.9+sersif"));
    EXPECT_TRUE(isNewerVersion("1.3.8+sersif", "v1.4.0"));
    EXPECT_TRUE(isNewerVersion("1.3.8+sersif", "v2.0"));

    // Prerelease and ~dev ordering
    EXPECT_LT(compareVersions(parseVersion("1.4.0~dev"), parseVersion("1.4.0")), 0);
    EXPECT_LT(compareVersions(parseVersion("1.4.0-beta"), parseVersion("1.4.0")), 0);
    EXPECT_LT(compareVersions(parseVersion("1.4.0-rc.2"), parseVersion("1.4.0-rc.10")), 0);
    EXPECT_LT(compareVersions(parseVersion("1.4.0-rc.02"), parseVersion("1.4.0-rc.10")), 0);
    EXPECT_EQ(compareVersions(parseVersion("1.4.0-rc.02"), parseVersion("1.4.0-rc.2")), 0);
    EXPECT_LT(compareVersions(parseVersion("1.4.0-rc.10"), parseVersion("1.4.0")), 0);
    EXPECT_LT(compareVersions(parseVersion("1.4.0-alpha"), parseVersion("1.4.0-alpha.1")), 0);
    EXPECT_FALSE(isNewerVersion("1.3.8", "1.3.8~dev"));
    EXPECT_TRUE(isNewerVersion("1.4.0~dev", "1.4.0"));

    // Invalid inputs never report newer
    EXPECT_FALSE(isNewerVersion("1.3.8+sersif", "invalid"));
    EXPECT_FALSE(isNewerVersion("invalid", "1.4.0"));
}

TEST(UtilUpdateCheck, parseGitHubLatestReleaseJsonHandlesNestedAndEscapes) {
    constexpr std::string_view json = R"json({
        "id": 123456,
        "author": {
            "login": "ridasersif",
            "name": "Wrong Nested Author Name",
            "html_url": "https://github.com/ridasersif"
        },
        "tag_name": "v1.4.0\u002Bsersif",
        "name": "Sersif Board \"1.4.0\" \uD83D\uDE80",
        "draft": false,
        "prerelease": false,
        "assets": [
            {
                "name": "SersifBoard-setup.exe",
                "html_url": "https://github.com/ridasersif/sersifBoard/releases/download/v1.4.0/SersifBoard-setup.exe",
                "size": 42000000
            }
        ],
        "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.4.0"
    })json";

    const auto parsed = parseGitHubLatestReleaseJson(json);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->tagName, "v1.4.0+sersif");
    EXPECT_EQ(parsed->releaseName, "Sersif Board \"1.4.0\" \xF0\x9F\x9A\x80");
    EXPECT_EQ(parsed->htmlUrl, "https://github.com/ridasersif/sersifBoard/releases/tag/v1.4.0");
    EXPECT_FALSE(parsed->draft);
    EXPECT_FALSE(parsed->prerelease);
}

TEST(UtilUpdateCheck, parseGitHubLatestReleaseJsonAssetsBeforeTopLevelAndLargeBody) {
    std::string hugeBody(100000, 'x');
    std::string json = R"json({
        "assets": [
            {
                "name": "evil-asset",
                "html_url": "https://evil.example/asset.exe"
            }
        ],
        "body": ")json" +
                       hugeBody + R"json(",
        "tag_name": "v1.5.0",
        "name": "Sersif Board 1.5.0",
        "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.5.0",
        "draft": false,
        "prerelease": false
    })json";

    const auto parsed = parseGitHubLatestReleaseJson(json);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->tagName, "v1.5.0");
    EXPECT_EQ(parsed->releaseName, "Sersif Board 1.5.0");
    EXPECT_EQ(parsed->htmlUrl, "https://github.com/ridasersif/sersifBoard/releases/tag/v1.5.0");
}

TEST(UtilUpdateCheck, parseGitHubLatestReleaseJsonRejectsDeepNesting) {
    std::string nested = "{\"assets\":";
    for (int i = 0; i < 70; ++i) {
        nested.push_back('[');
    }
    nested += "1";
    for (int i = 0; i < 70; ++i) {
        nested.push_back(']');
    }
    nested += R"(,"tag_name":"v1.5.0"})";
    EXPECT_FALSE(parseGitHubLatestReleaseJson(nested).has_value());
}

TEST(UtilUpdateCheck, parseGitHubLatestReleaseJsonRejectsUntrustedUrlsAndMalformedJson) {
    {
        constexpr std::string_view untrustedUrlJson = R"json({
            "tag_name": "v1.5.0",
            "name": "Release 1.5.0",
            "html_url": "javascript:alert(1)",
            "draft": false,
            "prerelease": false
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(untrustedUrlJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }
    {
        constexpr std::string_view foreignHostJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "https://evil.example.com/ridasersif/sersifBoard/releases"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(foreignHostJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }
    {
        constexpr std::string_view prefixSpoofJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "https://github.com/ridasersif/sersifBoard.evil.com/releases"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(prefixSpoofJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }
    {
        constexpr std::string_view httpSchemeJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "http://github.com/ridasersif/sersifBoard/releases/tag/v1.5.0"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(httpSchemeJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }
    {
        constexpr std::string_view otherRepoJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "https://github.com/other/repo/releases"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(otherRepoJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }
    {
        constexpr std::string_view whitespaceInUrlJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases\r\n"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(whitespaceInUrlJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, "https://github.com/ridasersif/sersifBoard/releases");
    }
    {
        constexpr std::string_view embeddedSpaceInUrlJson = R"json({
            "tag_name": "v1.5.0",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases evil"
        })json";
        const auto parsed = parseGitHubLatestReleaseJson(embeddedSpaceInUrlJson);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->htmlUrl, GITHUB_RELEASES_PAGE_URL);
    }

    EXPECT_FALSE(parseGitHubLatestReleaseJson("").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson("{}").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"({"name":"no tag"})").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"({"tag_name":""})").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"({"tag_name":"   \t\n  "})").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"({"tag_name":"v1.4.0")").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"(["v1.4.0"])").has_value());
    EXPECT_FALSE(parseGitHubLatestReleaseJson(R"({"tag_name":"v1.4.0"} trailing)").has_value());
}

TEST(UtilUpdateCheck, evaluateReleaseResponseStatuses) {
    {
        constexpr std::string_view newerJson = R"json({
            "tag_name": "v1.4.0",
            "name": "Sersif Board 1.4.0",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.4.0",
            "draft": false,
            "prerelease": false
        })json";
        const auto res = evaluateReleaseResponse("1.3.8+sersif", newerJson);
        EXPECT_EQ(res.status, UpdateStatus::UpdateAvailable);
        EXPECT_EQ(res.currentVersion, "1.3.8+sersif");
        EXPECT_EQ(res.latestVersion, "1.4.0");
        EXPECT_EQ(res.releaseUrl, "https://github.com/ridasersif/sersifBoard/releases/tag/v1.4.0");
        EXPECT_EQ(res.releaseName, "Sersif Board 1.4.0");
    }

    {
        constexpr std::string_view sameJson = R"json({
            "tag_name": "v1.3.8",
            "name": "Sersif Board 1.3.8+sersif",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.3.8",
            "draft": false,
            "prerelease": false
        })json";
        const auto res = evaluateReleaseResponse("1.3.8+sersif", sameJson);
        EXPECT_EQ(res.status, UpdateStatus::UpToDate);
    }

    {
        constexpr std::string_view draftJson = R"json({
            "tag_name": "v9.9.9",
            "draft": true,
            "prerelease": false
        })json";
        EXPECT_EQ(evaluateReleaseResponse("1.3.8+sersif", draftJson).status, UpdateStatus::SkippedPrereleaseOrDraft);
    }

    {
        constexpr std::string_view preJson = R"json({
            "tag_name": "v9.9.9-rc.1",
            "draft": false,
            "prerelease": true
        })json";
        EXPECT_EQ(evaluateReleaseResponse("1.3.8+sersif", preJson).status, UpdateStatus::SkippedPrereleaseOrDraft);
    }

    {
        EXPECT_EQ(evaluateReleaseResponse("1.3.8+sersif", "{invalid json").status, UpdateStatus::NetworkOrParseError);
        EXPECT_EQ(evaluateReleaseResponse("1.3.8+sersif", R"({"tag_name":"nightly","draft":false,"prerelease":false})")
                          .status,
                  UpdateStatus::NetworkOrParseError);
    }
}

TEST(UtilUpdateCheck, v100ReleaseContract) {
    for (const std::string_view raw: {"1.0.0", "v1.0.0", "V1.0.0"}) {
        const auto v = parseVersion(raw);
        EXPECT_TRUE(v.valid) << raw;
        EXPECT_EQ(v.major, 1);
        EXPECT_EQ(v.minor, 0);
        EXPECT_EQ(v.patch, 0);
        EXPECT_TRUE(v.prerelease.empty());
        EXPECT_TRUE(v.buildMeta.empty());
    }

    EXPECT_EQ(compareVersions(parseVersion("1.0.0"), parseVersion("v1.0.0")), 0);
    EXPECT_EQ(compareVersions(parseVersion("1.0.0"), parseVersion("1.0.0+sersif")), 0);
    EXPECT_FALSE(isNewerVersion("1.0.0", "v1.0.0"));
    EXPECT_FALSE(isNewerVersion("1.0.0", "v1.0.0-rc.1"));
    EXPECT_TRUE(isNewerVersion("1.0.0-rc.1", "v1.0.0"));
    EXPECT_TRUE(isNewerVersion("1.0.0", "v1.0.1"));
    EXPECT_TRUE(isNewerVersion("1.0.0", "v1.1.0"));
    EXPECT_TRUE(isNewerVersion("1.0.0", "v2.0.0"));

    {
        constexpr std::string_view upToDateJson = R"json({
            "tag_name": "v1.0.0",
            "name": "Sersif Board V1.0.0",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0",
            "draft": false,
            "prerelease": false
        })json";
        const auto res = evaluateReleaseResponse("1.0.0", upToDateJson);
        EXPECT_EQ(res.status, UpdateStatus::UpToDate);
        EXPECT_EQ(res.currentVersion, "1.0.0");
        EXPECT_EQ(res.latestVersion, "1.0.0");
        EXPECT_EQ(res.releaseUrl, "https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0");
    }

    {
        constexpr std::string_view legacySuffixedJson = R"json({
            "tag_name": "v1.3.8-sersif",
            "name": "Legacy 1.3.8-sersif",
            "html_url": "https://github.com/ridasersif/sersifBoard/releases/tag/v1.3.8-sersif",
            "draft": false,
            "prerelease": false
        })json";
        const auto res = evaluateReleaseResponse("1.0.0", legacySuffixedJson);
        EXPECT_EQ(res.status, UpdateStatus::SkippedPrereleaseOrDraft);
    }

    struct UpdateCase {
        std::string_view tag;
        std::string_view expectedLatest;
    };
    const std::array<UpdateCase, 2> updateCases = {{
            {"v1.0.1", "1.0.1"},
            {"v1.1.0", "1.1.0"},
    }};
    for (const auto& c: updateCases) {
        const std::string json = std::string(R"json({"tag_name":")json") + std::string(c.tag) +
                                 R"json(","name":"Sersif Board ","html_url":"https://github.com/ridasersif/sersifBoard/releases/tag/)json" +
                                 std::string(c.tag) + R"json(","draft":false,"prerelease":false})json";
        const auto res = evaluateReleaseResponse("1.0.0", json);
        EXPECT_EQ(res.status, UpdateStatus::UpdateAvailable) << c.tag;
        EXPECT_EQ(res.latestVersion, c.expectedLatest) << c.tag;
        EXPECT_EQ(res.releaseUrl, std::string("https://github.com/ridasersif/sersifBoard/releases/tag/") +
                                          std::string(c.tag));
    }
}

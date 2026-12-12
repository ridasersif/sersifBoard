/*
 * Sersif Board
 *
 * Milestone M4 acceptance & unit tests:
 * - R1: Default local marketplace URL, Settings legacy URL migration, HttpClient allowFileUrl,
 *       MarketplaceClient local dir + relative URL resolution + offline cache + per-source anti-rollback
 * - R2/R3: Removed legacy geometry-3d sample, sersif-marketplace catalog + sersif.physics-3d SHA-256
 *          verification + LICENSE/THIRD_PARTY_NOTICES + offline network-purity audit
 * - R4: LocalAssetResolver (query/fragment strip, JS/MJS MIME, CORS, HTTP Range 206, offline CSP,
 *       path traversal rejection), ExtensionManifest::webviewEntry, SersifExtensionService webview
 *       dispatch + capabilities.webview + board/insertImage data:image/png;base64, stripping
 * - R5: Safe headless INativeWebView / WebView2Bridge lifecycle smoke
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "extensions/ExtensionManifest.h"
#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"
#include "extensions/webview/INativeWebView.h"
#include "extensions/webview/LocalAssetResolver.h"
#include "gui/GladeSearchpath.h"
#include "model/Document.h"
#include "model/Layer.h"
#include "model/SrbPage.h"
#include "util/CryptoVerify.h"
#include "util/HttpClient.h"
#include "util/JsonValue.h"
#include "util/PathUtil.h"
#include "util/ZipArchiveExtractor.h"

#include "filesystem.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "extensions/webview/WebView2Compat.h"
#endif

namespace {

struct TempDirGuard {
    fs::path dir;
    explicit TempDirGuard(const std::string& name): dir(fs::temp_directory_path() / name) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

GladeSearchpath createTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path tplSrc = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path tmpDir = Util::getTmpDirSubfolder("ext_m4_test_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        gladePath.addSearchDirectory(tmpDir);
    }
    return gladePath;
}

std::string readFileUtf8(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

std::string toLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c: sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

bool containsExternalNetworkUrlInCode(std::string_view text, bool quotedStringsOnly) {
    const std::string lower = toLowerAscii(text);
    const std::string_view schemes[] = {"http://", "https://", "ws://", "wss://"};
    for (const auto scheme: schemes) {
        size_t pos = 0;
        while ((pos = lower.find(scheme, pos)) != std::string::npos) {
            if (quotedStringsOnly) {
                if (pos == 0 || (lower[pos - 1] != '\'' && lower[pos - 1] != '"' && lower[pos - 1] != '`')) {
                    pos += scheme.size();
                    continue;
                }
            }
            const std::string_view tail(lower.data() + pos, lower.size() - pos);
            if (tail.rfind("http://www.w3.org/2000/svg", 0) == 0 ||
                tail.rfind("http://www.w3.org/1999/xhtml", 0) == 0) {
                pos += scheme.size();
                continue;
            }
            return true;
        }
    }
    return false;
}

// Valid 1x1 transparent PNG (67 bytes)
const std::vector<uint8_t>& tinyPngBytes() {
    static const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    return kPng;
}

}  // namespace

TEST(WebViewAndMarketplaceTest, DefaultMarketplaceSettingsAndLegacyMigration) {
    EXPECT_EQ(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL, "C:/Users/sersi/Desktop/project/sersif-marketplace");

    TempDirGuard tmp("sersif_m4_settings_mig");
    const fs::path settingsXml = tmp.dir / "settings.xml";

    // 1. Fresh Settings defaults to DEFAULT_MARKETPLACE_CATALOG_URL
    {
        Settings s(settingsXml);
        EXPECT_EQ(s.getMarketplaceCatalogUrl(), srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
    }

    // 2. Legacy remote URL is migrated on Settings::load()
    {
        std::ofstream ofs(settingsXml, std::ios::binary | std::ios::trunc);
        ofs << R"xml(<settings>
  <property name="marketplaceCatalogUrl" value="https://marketplace.sersifboard.org/api/v1/catalog.json"/>
</settings>
)xml";
    }
    {
        Settings s(settingsXml);
        ASSERT_TRUE(s.load());
        EXPECT_EQ(s.getMarketplaceCatalogUrl(), srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
    }

    // 3. Empty string is migrated on Settings::load()
    {
        std::ofstream ofs(settingsXml, std::ios::binary | std::ios::trunc);
        ofs << R"xml(<settings>
  <property name="marketplaceCatalogUrl" value=""/>
</settings>
)xml";
    }
    {
        Settings s(settingsXml);
        ASSERT_TRUE(s.load());
        EXPECT_EQ(s.getMarketplaceCatalogUrl(), srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL);
    }

    // 4. Custom marketplace URL is preserved
    {
        std::ofstream ofs(settingsXml, std::ios::binary | std::ios::trunc);
        ofs << R"xml(<settings>
  <property name="marketplaceCatalogUrl" value="https://custom.example.org/catalog.json"/>
</settings>
)xml";
    }
    {
        Settings s(settingsXml);
        ASSERT_TRUE(s.load());
        EXPECT_EQ(s.getMarketplaceCatalogUrl(), "https://custom.example.org/catalog.json");
    }
}

TEST(WebViewAndMarketplaceTest, HttpClientAndMarketplaceLocalResolutionCacheAndAntiRollback) {
    TempDirGuard tmp("sersif_m4_mkt_client");
    const fs::path mktDirA = tmp.dir / "mktA";
    const fs::path mktDirB = tmp.dir / "mktB";
    fs::create_directories(mktDirA / "packages" / "demo");
    fs::create_directories(mktDirB);

    const fs::path pkgFile = mktDirA / "packages" / "demo" / "demo.srbext";
    {
        std::ofstream ofs(pkgFile, std::ios::binary);
        ofs << "PK_DEMO_BYTES";
    }
    const fs::path catA = mktDirA / "catalog.json";
    {
        std::ofstream ofs(catA, std::ios::binary);
        ofs << R"json({
  "schemaVersion": 1,
  "catalogRevision": 10,
  "extensions": [
    {
      "id": "sersif.demo-local",
      "version": "1.0.0",
      "iconUrl": "packages/demo/icon.svg",
      "noticeUrl": "packages/demo/THIRD_PARTY_NOTICES.txt",
      "platforms": {
        "universal": {
          "downloadUrl": "packages/demo/demo.srbext",
          "sizeBytes": 13,
          "sha256": "deadbeef"
        }
      }
    }
  ]
})json";
    }

    // HttpClient: raw local path and file:// URL rejected when allowFileUrl == false, accepted when true
    const std::string rawPath = catA.string();
    const std::string fileUrl = srb::net::localPathToFileUrl(catA);
    EXPECT_FALSE(srb::net::HttpClient::getString(rawPath).ok);
    EXPECT_FALSE(srb::net::HttpClient::getString(fileUrl).ok);
    EXPECT_FALSE(srb::net::HttpClient::downloadToFile(rawPath, tmp.dir / "deny1.json").ok);
    EXPECT_FALSE(srb::net::HttpClient::downloadToFile(fileUrl, tmp.dir / "deny2.json").ok);

    srb::net::HttpRequestOptions allowOpts;
    allowOpts.allowFileUrl = true;
    EXPECT_TRUE(srb::net::HttpClient::getString(rawPath, allowOpts).ok);
    EXPECT_TRUE(srb::net::HttpClient::getString(fileUrl, allowOpts).ok);
    EXPECT_TRUE(srb::net::HttpClient::downloadToFile(rawPath, tmp.dir / "ok1.json", allowOpts).ok);

    // MarketplaceClient::resolveCatalogLocation
    const auto locDir = srb::ext::MarketplaceClient::resolveCatalogLocation(mktDirA.string());
    EXPECT_TRUE(locDir.isLocal);
    EXPECT_NE(locDir.catalogUrl.find("catalog.json"), std::string::npos);
    EXPECT_EQ(locDir.catalogUrl.rfind("file://", 0), 0U);

    const auto locRemote = srb::ext::MarketplaceClient::resolveCatalogLocation("https://mkt.example.org/v1");
    EXPECT_FALSE(locRemote.isLocal);
    EXPECT_EQ(locRemote.catalogUrl, "https://mkt.example.org/v1/catalog.json");
    EXPECT_EQ(locRemote.baseUrl, "https://mkt.example.org/v1");

    // Fetch local directory catalog -> relative URLs resolved to file:///...
    srb::ext::MarketplaceClient mkt(tmp.dir / "cache");
    const auto fetchA = mkt.fetchCatalog(mktDirA.string(), true, false);
    ASSERT_TRUE(fetchA.ok) << fetchA.errorMessage;
    ASSERT_EQ(fetchA.catalog.extensions.size(), 1U);
    const auto& entryA = fetchA.catalog.extensions[0];
    EXPECT_EQ(entryA.iconUrl.rfind("file://", 0), 0U);
    EXPECT_NE(entryA.iconUrl.find("/packages/demo/icon.svg"), std::string::npos);
    EXPECT_EQ(entryA.noticeUrl.rfind("file://", 0), 0U);
    const auto platA = entryA.resolvePlatformPackage();
    ASSERT_TRUE(platA.has_value());
    EXPECT_EQ(platA->downloadUrl.rfind("file://", 0), 0U);
    EXPECT_NE(platA->downloadUrl.find("/packages/demo/demo.srbext"), std::string::npos);

    // Cached catalog preserves relative URL resolution
    const auto cached = mkt.loadCachedCatalog();
    ASSERT_TRUE(cached.has_value());
    EXPECT_TRUE(cached->fromOfflineCache);
    ASSERT_EQ(cached->extensions.size(), 1U);
    const auto cachedPlat = cached->extensions[0].resolvePlatformPackage();
    ASSERT_TRUE(cachedPlat.has_value());
    EXPECT_EQ(cachedPlat->downloadUrl, platA->downloadUrl);

    // Same source rollback (rev 10 -> rev 5) is blocked
    const fs::path catA5 = mktDirA / "cat5.json";
    {
        std::ofstream ofs(catA5, std::ios::binary);
        ofs << R"({"schemaVersion":1,"catalogRevision":5,"extensions":[]})";
    }
    EXPECT_FALSE(mkt.fetchCatalog(catA5.string(), true, false).ok);

    // Distinct marketplace directory (mktDirB, rev 2) is NOT blocked by mktDirA's rev 10
    const fs::path catB2 = mktDirB / "catalog.json";
    {
        std::ofstream ofs(catB2, std::ios::binary);
        ofs << R"({"schemaVersion":1,"catalogRevision":2,"extensions":[]})";
    }
    const auto fetchB = mkt.fetchCatalog(mktDirB.string(), true, false);
    EXPECT_TRUE(fetchB.ok) << fetchB.errorMessage;
}

TEST(WebViewAndMarketplaceTest, LocalMarketplacePhysics3dPackageVerificationAndOfflinePurity) {
    // R2: Legacy sample geometry-3d must not exist in repository
    const fs::path legacySampleDir = fs::path(PROJECT_SOURCE_DIR) / "extensions-samples" / "sersif.geometry-3d";
    EXPECT_FALSE(fs::exists(legacySampleDir));
    const fs::path samplesRoot = fs::path(PROJECT_SOURCE_DIR) / "extensions-samples";
    if (fs::exists(samplesRoot)) {
        for (const auto& entry: fs::recursive_directory_iterator(samplesRoot)) {
            EXPECT_NE(entry.path().extension(), ".srbext");
        }
    }

    const fs::path mktRoot = fs::path(std::string(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL));
    if (!fs::exists(mktRoot / "catalog.json")) {
        GTEST_SKIP() << "Local marketplace fixture not present at " << srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL;
    }

    TempDirGuard tmp("sersif_m4_physics3d_pkg");
    srb::ext::MarketplaceClient mkt(tmp.dir / "cache");
    const auto catRes = mkt.fetchCatalog(srb::ext::DEFAULT_MARKETPLACE_CATALOG_URL, true, false);
    ASSERT_TRUE(catRes.ok) << catRes.errorMessage;

    const srb::ext::MarketplaceExtensionEntry* physicsEntry = nullptr;
    for (const auto& ext: catRes.catalog.extensions) {
        if (ext.id == "sersif.physics-3d") {
            physicsEntry = &ext;
            break;
        }
    }
    ASSERT_NE(physicsEntry, nullptr);
    EXPECT_EQ(physicsEntry->runtimeKind, "zero-code");
    EXPECT_EQ(physicsEntry->version, "3.0.0");
    EXPECT_TRUE(physicsEntry->verified);
    EXPECT_TRUE(physicsEntry->verifiedPublisher);
    EXPECT_GT(physicsEntry->rating, 0.0);
    EXPECT_GT(physicsEntry->ratingCount, 0);
    EXPECT_GT(physicsEntry->downloads, 0);
    EXPECT_FALSE(physicsEntry->readmeUrl.empty());
    EXPECT_FALSE(physicsEntry->changelogUrl.empty());
    EXPECT_FALSE(physicsEntry->publishedAt.empty());
    EXPECT_FALSE(physicsEntry->updatedAt.empty());
    EXPECT_FALSE(physicsEntry->repository.empty());

    const auto pkgSpec = physicsEntry->resolvePlatformPackage();
    ASSERT_TRUE(pkgSpec.has_value());
    EXPECT_FALSE(pkgSpec->sha256.empty());

    // Download via HttpClient (with allowFileUrl=true) and verify SHA-256 matches catalog & file
    const fs::path dlSrbext = tmp.dir / "sersif.physics-3d.srbext";
    srb::net::HttpRequestOptions opts;
    opts.allowFileUrl = true;
    const auto dlRes = srb::net::HttpClient::downloadToFile(pkgSpec->downloadUrl, dlSrbext, opts);
    ASSERT_TRUE(dlRes.ok) << dlRes.errorMessage;
    EXPECT_EQ(toLowerAscii(dlRes.sha256Hex), toLowerAscii(pkgSpec->sha256));

    // Extract .srbext and validate manifest + license/notices + zero external URLs
    const fs::path extracted = tmp.dir / "extracted";
    const auto exRes = srb::util::ZipArchiveExtractor::extractToDirectory(dlSrbext, extracted);
    ASSERT_TRUE(exRes.ok) << exRes.errorMessage;

    EXPECT_TRUE(fs::exists(extracted / "LICENSE.txt"));
    EXPECT_TRUE(fs::exists(extracted / "THIRD_PARTY_NOTICES.txt"));
    EXPECT_TRUE(fs::exists(extracted / "README.md"));
    EXPECT_TRUE(fs::exists(extracted / "CHANGELOG.md"));
    EXPECT_TRUE(fs::exists(extracted / "icon.svg"));

    const auto manifestRes = srb::ext::parseExtensionManifestFile(extracted / "extension.json");
    ASSERT_TRUE(manifestRes.ok()) << manifestRes.error;
    EXPECT_EQ(manifestRes.manifest->id, "sersif.physics-3d");
    EXPECT_EQ(manifestRes.manifest->version, "3.0.0");
    EXPECT_EQ(manifestRes.manifest->capabilities.network, "none");
    ASSERT_FALSE(manifestRes.manifest->contributes.toolbarTools.empty());
    const std::string& toolbarCmd = manifestRes.manifest->contributes.toolbarTools[0].command;
    EXPECT_EQ(toolbarCmd, "openShapesDrawer");

    // Pure Physics & Math 3D Shapes library: >= 125 shapes (target 147) across all 10 categories, 0 experiments, 0 legacy dupes
    ASSERT_GE(manifestRes.manifest->contributes.shapesMenu.size(), 125U);
    bool hasWebviewShape = false;
    std::set<std::string> observedCategories;
    for (const auto& sh: manifestRes.manifest->contributes.shapesMenu) {
        if (!sh.webviewEntry.empty()) {
            hasWebviewShape = true;
        }
        EXPECT_NE(sh.id.rfind("sim-", 0), 0U) << "Experiment sim-* must be removed: " << sh.id;
        EXPECT_FALSE(sh.showInLegacyMenu) << "Shape should not duplicate in legacy menu: " << sh.id;
        EXPECT_FALSE(sh.icon.empty()) << "Missing icon on shape: " << sh.id;
        if (!sh.icon.empty()) {
            EXPECT_TRUE(fs::exists(extracted / fs::path(sh.icon))) << "Missing SVG icon file: " << sh.icon;
        }
        observedCategories.insert(sh.group);
    }
    for (const char* expectedCat:
         {"solids", "surfaces", "coords", "mechanics", "thermo", "em", "optics", "relativity", "atomic", "custom"}) {
        EXPECT_TRUE(observedCategories.count(expectedCat) == 1U) << "Missing shape category: " << expectedCat;
    }
    EXPECT_TRUE(hasWebviewShape);
    ASSERT_FALSE(manifestRes.manifest->contributes.commandPalette.empty());
    bool hasOpenShapesDrawerAction = false;
    for (const auto& cmd: manifestRes.manifest->contributes.commandPalette) {
        EXPECT_EQ(cmd.command.find("sim-"), std::string::npos) << "Experiment command must be removed: " << cmd.command;
        if (cmd.command == toolbarCmd && cmd.action == "shapesDrawer") {
            hasOpenShapesDrawerAction = true;
        }
    }
    EXPECT_TRUE(hasOpenShapesDrawerAction)
            << "commandPalette must define toolbar command '" << toolbarCmd << "' with action='shapesDrawer'";

    // Verify new domain modules (thermo.js, relativity.js) and surface formula plotter radial `r`
    EXPECT_TRUE(fs::exists(extracted / "web" / "shapes" / "thermo.js"));
    EXPECT_TRUE(fs::exists(extracted / "web" / "shapes" / "relativity.js"));
    EXPECT_TRUE(fs::exists(extracted / "web" / "shapes" / "registry.js"));
    const fs::path surfacesJsPath = extracted / "web" / "shapes" / "surfaces.js";
    ASSERT_TRUE(fs::exists(surfacesJsPath));
    const std::string surfacesJs = readFileUtf8(surfacesJsPath);
    EXPECT_NE(surfacesJs.find("['x', 'y', 'r']"), std::string::npos);
    EXPECT_NE(surfacesJs.find("Math.hypot(x, y)"), std::string::npos);

    // Offline purity & zero cannon-es / eval / new Function audit across runtime files
    const std::string extJsonText = readFileUtf8(extracted / "extension.json");
    EXPECT_FALSE(containsExternalNetworkUrlInCode(extJsonText, false));
    EXPECT_EQ(toLowerAscii(extJsonText).find("cannon-es"), std::string::npos);
    EXPECT_EQ(toLowerAscii(readFileUtf8(extracted / "THIRD_PARTY_NOTICES.txt")).find("cannon-es"), std::string::npos);

    for (const auto& entry: fs::recursive_directory_iterator(extracted)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const auto rel = fs::relative(entry.path(), extracted).generic_string();
        EXPECT_EQ(toLowerAscii(rel).find("cannon"), std::string::npos) << "Unexpected cannon file: " << rel;
        const std::string ext = toLowerAscii(entry.path().extension().string());
        if (rel.rfind("web/", 0) == 0) {
            const bool isVendor = (rel.rfind("web/vendor/", 0) == 0);
            if (ext == ".html" || ext == ".htm" || ext == ".css" || ext == ".js" || ext == ".mjs") {
                const std::string body = readFileUtf8(entry.path());
                EXPECT_FALSE(containsExternalNetworkUrlInCode(body, isVendor))
                        << "External URL found in runtime file: " << rel;
                EXPECT_EQ(body.find("eval("), std::string::npos) << "Forbidden eval( in runtime file: " << rel;
                EXPECT_EQ(body.find("new Function("), std::string::npos)
                        << "Forbidden new Function( in runtime file: " << rel;
                EXPECT_EQ(toLowerAscii(body).find("cannon-es"), std::string::npos)
                        << "Forbidden cannon-es reference in runtime file: " << rel;
            }
        } else if (ext == ".svg") {
            EXPECT_FALSE(containsExternalNetworkUrlInCode(readFileUtf8(entry.path()), false))
                    << "External URL found in SVG: " << rel;
        }
    }
}

TEST(WebViewAndMarketplaceTest, LocalAssetResolverSecurityMimeCorsRangeAndCsp) {
    TempDirGuard tmp("sersif_m4_asset_resolver");
    const fs::path extDir = tmp.dir / "sersif.physics-3d";
    fs::create_directories(extDir / "web" / "vendor");
    const fs::path outsideFile = tmp.dir / "secret.txt";
    {
        std::ofstream(outsideFile, std::ios::binary) << "TOP_SECRET";
        std::ofstream(extDir / "web" / "viewer.html", std::ios::binary) << "<html><body>3D</body></html>";
        std::ofstream(extDir / "web" / "vendor" / "three.module.mjs", std::ios::binary)
                << "export const VERSION = '0.170.0';";
    }

    srb::webview::LocalAssetResolver resolver("sersif.physics-3d", extDir, {}, false);

    // 1. Query/fragment stripping on HTML entry
    const auto htmlResp = resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html?model=sim-pendulum#top");
    EXPECT_EQ(htmlResp.statusCode, 200);
    EXPECT_EQ(htmlResp.contentType, "text/html; charset=utf-8");
    EXPECT_EQ(htmlResp.accessControlAllowOrigin, "*");
    EXPECT_EQ(htmlResp.body, "<html><body>3D</body></html>");
    EXPECT_NE(htmlResp.contentSecurityPolicy.find("default-src 'none'"), std::string::npos);
    EXPECT_NE(htmlResp.contentSecurityPolicy.find("sersif-ext:"), std::string::npos);

    // 2. .mjs MIME type & CORS header
    const auto jsResp = resolver.resolveUri("sersif-ext://sersif.physics-3d/web/vendor/three.module.mjs");
    EXPECT_EQ(jsResp.statusCode, 200);
    EXPECT_EQ(jsResp.contentType, "application/javascript; charset=utf-8");
    EXPECT_EQ(jsResp.accessControlAllowOrigin, "*");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("web/app.js"), "application/javascript; charset=utf-8");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("README.md"), "text/markdown; charset=utf-8");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("model.obj"), "text/plain; charset=utf-8");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("mesh.stl"), "model/stl");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("scene.glb"), "model/gltf-binary");
    EXPECT_EQ(srb::webview::LocalAssetResolver::mimeTypeForPath("scene.gltf"), "model/gltf+json");

    // 3. HTTP Range: bytes=0-15 -> 206 Partial Content
    const auto rangeResp =
            resolver.resolveUri("sersif-ext://sersif.physics-3d/web/vendor/three.module.mjs", "bytes=0-15");
    EXPECT_EQ(rangeResp.statusCode, 206);
    EXPECT_EQ(rangeResp.body, "export const VER");
    EXPECT_EQ(rangeResp.contentRange.rfind("bytes 0-15/", 0), 0U);

    // 4. Path traversal & origin mismatch rejected (403)
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/../secret.txt").statusCode, 403);
    EXPECT_EQ(resolver.resolveRelativePath("web/../../secret.txt").statusCode, 403);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://other.ext/web/viewer.html").statusCode, 403);
}

TEST(WebViewAndMarketplaceTest, ManifestWebviewEntryServiceDispatchAndInsertImageBase64) {
    // 1. Manifest webviewEntry parsing & unsafe path rejection
    const std::string validManifest = R"json({
        "schemaVersion": 1,
        "id": "sersif.wv-test",
        "version": "1.0.0",
        "targetPlatform": "universal",
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "pendulum",
                    "label": { "en": "Pendulum" },
                    "webviewEntry": "web/viewer.html?model=sim-pendulum#hud",
                    "command": "open.pendulum",
                    "defaultWidth": 520,
                    "defaultHeight": 420
                }
            ],
            "commandPalette": [
                {
                    "command": "open.sandbox",
                    "title": { "en": "Open Sandbox" },
                    "webviewEntry": "web/viewer.html?model=sim-sandbox"
                }
            ]
        }
    })json";
    const auto parsedOk = srb::ext::parseExtensionManifest(validManifest);
    ASSERT_TRUE(parsedOk.ok()) << parsedOk.error;
    ASSERT_EQ(parsedOk.manifest->contributes.shapesMenu.size(), 1U);
    EXPECT_EQ(parsedOk.manifest->contributes.shapesMenu[0].webviewEntry, "web/viewer.html?model=sim-pendulum#hud");
    EXPECT_TRUE(parsedOk.manifest->contributes.shapesMenu[0].hasCustomDimensions);
    ASSERT_EQ(parsedOk.manifest->contributes.commandPalette.size(), 1U);
    EXPECT_EQ(parsedOk.manifest->contributes.commandPalette[0].webviewEntry, "web/viewer.html?model=sim-sandbox");

    const std::string badShapeWebview = R"json({
        "schemaVersion": 1, "id": "sersif.bad-wv", "version": "1.0.0",
        "contributes": { "shapesMenu": [{ "id": "x", "webviewEntry": "../escape.html?a=1" }] }
    })json";
    EXPECT_FALSE(srb::ext::parseExtensionManifest(badShapeWebview).ok());

    const std::string badCmdWebview = R"json({
        "schemaVersion": 1, "id": "sersif.bad-wv2", "version": "1.0.0",
        "contributes": { "commandPalette": [{ "command": "x", "webviewEntry": "/etc/passwd" }] }
    })json";
    EXPECT_FALSE(srb::ext::parseExtensionManifest(badCmdWebview).ok());

    // 2. SersifExtensionService: webviewEntry dispatch & board/insertImage data:image/png;base64, strip
    TempDirGuard tmp("sersif_m4_service_dispatch");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.wv-test";
    fs::create_directories(extDir / "web");
    {
        std::ofstream(extDir / "extension.json", std::ios::binary) << validManifest;
        std::ofstream(extDir / "web" / "viewer.html", std::ios::binary) << "<html></html>";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_EQ(control.getDocument()->getPageCount(), 1U);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);

    std::vector<srb::ext::WebviewLaunchRequest> launches;
    svc.setOverlayLaunchCallback([&](const srb::ext::WebviewLaunchRequest& req, std::string*) {
        launches.push_back(req);
        return true;
    });

    std::string err;
    ASSERT_TRUE(svc.executeCommand("sersif.wv-test", "open.pendulum", srb::json::JsonValue::object(), &err)) << err;
    ASSERT_EQ(launches.size(), 1U);
    EXPECT_EQ(launches[0].extensionId, "sersif.wv-test");
    EXPECT_EQ(launches[0].entry, "web/viewer.html?model=sim-pendulum#hud");
    EXPECT_DOUBLE_EQ(launches[0].defaultWidth, 520.0);
    EXPECT_DOUBLE_EQ(launches[0].defaultHeight, 420.0);
    EXPECT_FALSE(launches[0].networkAllowed);

    ASSERT_TRUE(svc.executeCommand("sersif.wv-test", "open.sandbox", srb::json::JsonValue::object(), &err)) << err;
    ASSERT_EQ(launches.size(), 2U);
    EXPECT_EQ(launches[1].entry, "web/viewer.html?model=sim-sandbox");

    // board/insertImage with data:image/png;base64, prefix
    const std::string b64 = srb::crypto::encodeBase64(tinyPngBytes());
    srb::json::JsonValue imgParams = srb::json::JsonValue::object();
    imgParams["dataBase64"] = "data:image/png;base64," + b64;
    imgParams["width"] = 120.0;
    imgParams["height"] = 120.0;

    bool handled = false;
    int errCode = 0;
    std::string errMsg;
    const auto imgRes =
            svc.dispatchBoardRpc("sersif.wv-test", "board/insertImage", imgParams, handled, errCode, errMsg);
    EXPECT_TRUE(handled) << errMsg;
    EXPECT_TRUE(imgRes.getBool("inserted"));
    EXPECT_EQ(control.getCurrentPage()->getSelectedLayer()->getElementsView().size(), 1U);

    // Non-base64 data URI rejected (-32602)
    srb::json::JsonValue badImgParams = srb::json::JsonValue::object();
    badImgParams["dataBase64"] = "data:image/png,raw";
    bool badHandled = true;
    (void)svc.dispatchBoardRpc("sersif.wv-test", "board/insertImage", badImgParams, badHandled, errCode, errMsg);
    EXPECT_FALSE(badHandled);
    EXPECT_EQ(errCode, -32602);
}

TEST(WebViewAndMarketplaceTest, InitializeParamsExposeWebviewCapabilityAndNativeWebViewSmoke) {
    // Safe headless INativeWebView lifecycle smoke (WebView2 is Windows-only; null on non-Windows)
    {
        auto wv = srb::webview::createNativeWebView();
#ifdef _WIN32
        ASSERT_NE(wv, nullptr);
#endif
        if (wv) {
            EXPECT_FALSE(wv->isVisible());
            wv->setBoundsScreen(10, 10, 320, 240);
            wv->setClipRegion(4, 6, 120, 90);
            wv->clearClipRegion();
            wv->setVisible(false);
            wv->updateThemeVars(srb::webview::WebViewThemeVars{});
            // Pre-init outbound messages must queue cleanly and flush/clear without crash
            wv->postMessageToWeb("{}");
            wv->postMessageToWeb(R"({"type":"setModel","model":"cube3d"})");
            wv->navigate("sersif-ext://sersif.physics-3d/web/viewer.html");
            wv->destroy();
        }
    }

    // Verify capabilities.webview == true in initialize params via real Python JSON-RPC host
    gchar* pyExe = g_find_program_in_path("python3");
    if (!pyExe) {
        pyExe = g_find_program_in_path("python");
    }
    if (!pyExe) {
        GTEST_SKIP() << "python3/python not found in PATH";
    }
    const std::string pythonCmd(pyExe);
    g_free(pyExe);

    TempDirGuard tmp("sersif_m4_init_caps");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.cap-probe";
    fs::create_directories(extDir / "runtime");

    const std::string pyScript = R"py(
import json, sys

def read_frame():
    headers = {}
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            return None
        if line in (b"\r\n", b"\n"):
            break
        k, _, v = line.decode("utf-8").partition(":")
        headers[k.strip().lower()] = v.strip()
    length = int(headers.get("content-length", "0"))
    return json.loads(sys.stdin.buffer.read(length).decode("utf-8"))

def send_frame(obj):
    raw = json.dumps(obj).encode("utf-8")
    sys.stdout.buffer.write(f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii") + raw)
    sys.stdout.buffer.flush()

webview_cap = False
while True:
    msg = read_frame()
    if msg is None:
        break
    m = msg.get("method")
    mid = msg.get("id")
    if m == "initialize":
        caps = (msg.get("params") or {}).get("capabilities") or {}
        webview_cap = bool(caps.get("webview", False))
        send_frame({"jsonrpc": "2.0", "id": mid, "result": {"serverInfo": {"name": "cap-probe", "version": "1.0.0"}}})
    elif m == "command/execute":
        send_frame({"jsonrpc": "2.0", "id": 99, "method": "ui/showNotification",
                    "params": {"message": "webview=" + ("true" if webview_cap else "false")}})
        _ = read_frame()
        send_frame({"jsonrpc": "2.0", "id": mid, "result": {"ok": True}})
    elif m == "shutdown":
        send_frame({"jsonrpc": "2.0", "id": mid, "result": None})
    elif m == "exit":
        break
)py";
    {
        std::ofstream(extDir / "runtime" / "host.py", std::ios::binary) << pyScript;
    }

    srb::json::JsonValue manifest = srb::json::JsonValue::object();
    manifest["schemaVersion"] = 1;
    manifest["id"] = "sersif.cap-probe";
    manifest["version"] = "1.0.0";
    manifest["targetPlatform"] = "universal";
    manifest["license"] = "MIT";
    srb::json::JsonValue rt = srb::json::JsonValue::object();
    rt["kind"] = "script";
    rt["command"] = pythonCmd;
    srb::json::JsonValue rtArgs = srb::json::JsonValue::array();
    rtArgs.pushBack("-u");
    rtArgs.pushBack("runtime/host.py");
    rt["args"] = std::move(rtArgs);
    manifest["runtime"] = std::move(rt);
    {
        std::ofstream(extDir / "extension.json", std::ios::binary) << manifest.dump(2);
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);

    std::string observedNote;
    svc.setNotificationCallback([&](std::string_view, std::string_view msg) { observedNote = std::string(msg); });

    std::string err;
    ASSERT_TRUE(svc.executeCommand("sersif.cap-probe", "probe", srb::json::JsonValue::object(), &err)) << err;
    EXPECT_EQ(observedNote, "webview=true");
    svc.shutdownAllHosts();
}

TEST(WebViewAndMarketplaceTest, LocalAssetResolverRejectsTraversalEncodingRangeAndNtfsJunction) {
    TempDirGuard tmp("sersif_m4_resolver_edge");
    const fs::path extDir = tmp.dir / "sersif.physics-3d";
    const fs::path outsideDir = tmp.dir / "outside";
    fs::create_directories(extDir / "web");
    fs::create_directories(outsideDir);
    {
        std::ofstream(tmp.dir / "secret.txt", std::ios::binary) << "SECRET_PARENT";
        std::ofstream(outsideDir / "secret.txt", std::ios::binary) << "SECRET_OUTSIDE";
        std::ofstream(extDir / "web" / "viewer.html", std::ios::binary) << "0123456789ABCDEFGHIJ";
    }

    srb::webview::LocalAssetResolver resolver("sersif.physics-3d", extDir, {}, false);

    // Backslash & percent-encoded traversal + NUL byte
    EXPECT_EQ(resolver.resolveRelativePath("web\\..\\..\\secret.txt").statusCode, 403);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/%2e%2e/%2e%2e/secret.txt").statusCode, 403);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/%2e%2e%5csecret.txt").statusCode, 403);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html%00.js").statusCode, 403);

    // Query/fragment stripping
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html?model=box3d#hud").statusCode, 200);

    // Range edge cases
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html", "bytes=999999-").statusCode, 416);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html", "bytes=5-2").statusCode, 416);
    EXPECT_EQ(resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html", "bytes=-0").statusCode, 416);
    const auto suffixResp = resolver.resolveUri("sersif-ext://sersif.physics-3d/web/viewer.html", "bytes=-10");
    EXPECT_EQ(suffixResp.statusCode, 206);
    EXPECT_EQ(suffixResp.body, "ABCDEFGHIJ");

#ifdef _WIN32
    // Windows NTFS directory junction escape outside installDir must be rejected (403)
    const fs::path juncPath = extDir / "junc_escape";
    const std::wstring cmd = L"cmd.exe /C mklink /J \"" + juncPath.wstring() + L"\" \"" + outsideDir.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmd;
    if (CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                       &pi)) {
        WaitForSingleObject(pi.hProcess, 5000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (exitCode == 0) {
            const auto juncResp = resolver.resolveUri("sersif-ext://sersif.physics-3d/junc_escape/secret.txt");
            EXPECT_EQ(juncResp.statusCode, 403) << "NTFS junction escaped installDir and returned: " << juncResp.body;
            RemoveDirectoryW(juncPath.c_str());
        }
    }
#endif
}

TEST(WebViewAndMarketplaceTest, BoardInsertImageRejectsEmptyAndInvalidPayloads) {
    TempDirGuard tmp("sersif_m4_insert_img_edge");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.img-edge";
    fs::create_directories(extDir);
    {
        std::ofstream(extDir / "extension.json", std::ios::binary)
                << R"({"schemaVersion":1,"id":"sersif.img-edge","version":"1.0.0","targetPlatform":"universal","license":"MIT"})";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);

    auto expectInvalidParams = [&](const char* label, const std::string& dataB64) {
        srb::json::JsonValue p = srb::json::JsonValue::object();
        p["dataBase64"] = dataB64;
        p["width"] = 100.0;
        p["height"] = 100.0;
        bool handled = true;
        int errCode = 0;
        std::string errMsg;
        (void)svc.dispatchBoardRpc("sersif.img-edge", "board/insertImage", p, handled, errCode, errMsg);
        EXPECT_FALSE(handled) << label;
        EXPECT_EQ(errCode, -32602) << label << " errMsg=" << errMsg;
    };

    expectInvalidParams("malformed base64", "not!!valid");
    expectInvalidParams("empty dataBase64", "");
    expectInvalidParams("empty png data URI", "data:image/png;base64,");
    expectInvalidParams("invalid len-1 base64", "A");
    expectInvalidParams("non-image data URI", "data:text/plain;base64,SGVsbG8=");
}

#ifdef _WIN32
TEST(WebViewAndMarketplaceTest, WebView2CompatAbiAndLiveBridgeInitialize) {
    // 1. ABI check for CoreWebView2Color on MinGW-w64 ucrt64
    EXPECT_EQ(sizeof(srb::webview::wv2::CoreWebView2Color), 4U);
    EXPECT_TRUE((std::is_trivial_v<srb::webview::wv2::CoreWebView2Color>));
    EXPECT_TRUE((std::is_standard_layout_v<srb::webview::wv2::CoreWebView2Color>));

    // 2. Check if Edge WebView2 Runtime is present on this Windows machine
    HKEY hKey = nullptr;
    const wchar_t* subKey =
            L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        GTEST_SKIP() << "Microsoft Edge WebView2 Runtime not installed on this host";
    }
    DWORD cb = 0;
    const bool hasPv =
            (RegQueryValueExW(hKey, L"pv", nullptr, nullptr, nullptr, &cb) == ERROR_SUCCESS && cb > sizeof(wchar_t));
    RegCloseKey(hKey);
    if (!hasPv) {
        GTEST_SKIP() << "Microsoft Edge WebView2 Runtime pv missing";
    }

    TempDirGuard tmp("sersif_m4_live_wv2");
    const fs::path extDir = tmp.dir / "ext";
    const fs::path userDataDir = tmp.dir / "udd";
    fs::create_directories(extDir / "web");
    {
        std::ofstream(extDir / "web" / "viewer.html", std::ios::binary)
                << "<!DOCTYPE html><html><body><script>"
                << "if(window.sersifBridge) window.sersifBridge.postMessage({ok:true});"
                << "</script></body></html>";
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hInst;
    wc.lpszClassName = L"SersifTestWv2Owner";
    RegisterClassExW(&wc);

    HWND owner = CreateWindowExW(0, L"SersifTestWv2Owner", L"TestOwner", WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr,
                                 nullptr, hInst, nullptr);
    ASSERT_NE(owner, nullptr);

    auto wv = srb::webview::createNativeWebView();
    ASSERT_NE(wv, nullptr);

    bool gotMsg = false;
    bool runtimeFailed = false;
    srb::webview::WebViewHostCallbacks cbs;
    cbs.onWebMessage = [&](std::string_view) { gotMsg = true; };
    cbs.onRuntimeUnavailable = [&](std::string_view) { runtimeFailed = true; };

    std::string err;
    const bool initOk = wv->initialize(reinterpret_cast<uintptr_t>(owner), userDataDir, "sersif.test", extDir, {}, false,
                                       srb::webview::WebViewThemeVars{}, std::move(cbs), &err);
    EXPECT_TRUE(initOk) << err;
    if (initOk) {
        wv->postMessageToWeb(R"({"type":"setModel","model":"cube3d"})");
        wv->setClipRegion(0, 0, 200, 160);
        wv->clearClipRegion();
        wv->navigate("sersif-ext://sersif.test/web/viewer.html");
        const ULONGLONG t0 = GetTickCount64();
        MSG msg{};
        while (GetTickCount64() - t0 < 8000 && !gotMsg && !runtimeFailed) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(20);
        }
        EXPECT_FALSE(runtimeFailed);
        EXPECT_TRUE(gotMsg);
    }
    wv->destroy();
    DestroyWindow(owner);
}
#endif

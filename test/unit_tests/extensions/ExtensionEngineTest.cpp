/*
 * Sersif Board
 *
 * Phase 1–3 unit tests:
 * - ExtensionManifest parsing, i18n resolution, implicit activation events, safe `when` evaluator
 * - RpcFrameParser 32 MiB cap & multi-frame streaming
 * - SersifExtensionService lazy startup (0 child processes at scan), zero-code SVG insertion,
 *   Board RPC dispatch (strokes/SVG/context) & filePath sandbox boundary
 * - MarketplaceClient anti-rollback & targetPlatform -> universal fallback
 * - ExtensionInstaller atomic install / update / uninstall & SHA-256 tamper rejection
 * - DeclarativeUiRenderer XML escaping safety
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>
#include <zip.h>

#include "control/Control.h"
#include "control/settings/PageTemplateSettings.h"
#include "extensions/DeclarativeUiRenderer.h"
#include "extensions/ExtensionInstaller.h"
#include "extensions/ExtensionManifest.h"
#include "extensions/JsonRpcHostManager.h"
#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"
#include "gui/GladeSearchpath.h"
#include "model/Document.h"
#include "model/Image.h"
#include "model/Layer.h"
#include "model/SrbPage.h"
#include "util/CryptoVerify.h"
#include "util/PathUtil.h"

#include "filesystem.h"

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
        const fs::path tmpDir = Util::getTmpDirSubfolder("ext_engine_test_ui");
        const fs::path tplDst = tmpDir / "pagetemplates.ini";
        if (fs::exists(tplSrc) && !fs::exists(tplDst)) {
            std::error_code ec;
            fs::copy_file(tplSrc, tplDst, fs::copy_options::overwrite_existing, ec);
        }
        gladePath.addSearchDirectory(tmpDir);
    }
    return gladePath;
}

bool makeSrbextZip(const fs::path& outPath, const std::vector<std::pair<std::string, std::string>>& files) {
    int err = 0;
    const auto u8 = outPath.u8string();
    const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
    zip_t* z = zip_open(pStr.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    if (!z) {
        return false;
    }
    for (const auto& [name, content]: files) {
        char* copy = static_cast<char*>(std::malloc(content.size() ? content.size() : 1));
        if (!copy) {
            zip_discard(z);
            return false;
        }
        if (!content.empty()) {
            std::memcpy(copy, content.data(), content.size());
        }
        zip_source_t* src = zip_source_buffer(z, copy, content.size(), 1);
        if (!src || zip_file_add(z, name.c_str(), src, ZIP_FL_ENC_UTF_8) < 0) {
            if (src) {
                zip_source_free(src);
            }
            zip_discard(z);
            return false;
        }
    }
    return zip_close(z) == 0;
}

std::string toFileUrl(const fs::path& p) {
    std::string s = p.generic_string();
    if (!s.empty() && s.front() != '/') {
        return "file:///" + s;
    }
    return "file://" + s;
}

}  // namespace

TEST(ExtensionEngineTest, ManifestValidationLocalizationAndWhenEvaluator) {
    const std::string json = R"json({
        "schemaVersion": 1,
        "id": "sersif.geometry-3d",
        "version": "1.0.0",
        "targetPlatform": "universal",
        "displayName": { "ar": "الهندسة ثلاثية الأبعاد", "en": "3D Geometry" },
        "summary": { "ar": "مكعب وأسطوانة وإحداثيات", "en": "3D solids and coordinates" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                {
                    "id": "cube",
                    "label": { "ar": "مكعب 3D", "en": "Cube 3D" },
                    "asset": "shapes/cube.svg",
                    "group": "3D"
                }
            ],
            "commandPalette": [
                { "command": "insertCube", "title": { "ar": "إدراج مكعب", "en": "Insert Cube" } }
            ]
        }
    })json";

    const auto res = srb::ext::parseExtensionManifest(json);
    ASSERT_TRUE(res.ok()) << res.error;
    EXPECT_EQ(res.manifest->id, "sersif.geometry-3d");
    EXPECT_EQ(res.manifest->displayName.resolve("ar_MA"), "الهندسة ثلاثية الأبعاد");
    EXPECT_EQ(res.manifest->displayName.resolve("fr"), "3D Geometry");
    EXPECT_EQ(srb::ext::makeCanonicalCommandId("sersif.geometry-3d", "insertCube"),
              "ext.sersif.geometry-3d.insertCube");

    // Implicit activation events derived automatically
    const auto evs = res.manifest->allActivationEvents();
    EXPECT_TRUE(evs.count("onShape:cube") == 1U);
    EXPECT_TRUE(evs.count("onCommand:insertCube") == 1U);

    // Reject path traversal in icon
    EXPECT_FALSE(srb::ext::parseExtensionManifest(R"({"schemaVersion":1,"id":"a.b","version":"1.0","icon":"../x.svg"})").ok());
    // Reject invalid extension id
    EXPECT_FALSE(srb::ext::parseExtensionManifest(R"({"schemaVersion":1,"id":"NoDotOrCaps","version":"1.0"})").ok());

    // Safe `when` evaluator
    std::map<std::string, srb::json::JsonValue, std::less<>> ctx;
    ctx["selectionHasStroke"] = true;
    ctx["selectionLocked"] = false;
    ctx["count"] = 3;
    EXPECT_TRUE(srb::ext::evaluateWhenExpression("selectionHasStroke && !selectionLocked", ctx));
    EXPECT_FALSE(srb::ext::evaluateWhenExpression("selectionHasStroke && selectionLocked", ctx));
    EXPECT_TRUE(srb::ext::evaluateWhenExpression("count >= 2 && count < 5", ctx));
    EXPECT_FALSE(srb::ext::evaluateWhenExpression(std::string(300, 'a'), ctx));  // > 256 rejected
    EXPECT_FALSE(srb::ext::evaluateWhenExpression("((((((((((true))))))))))", ctx));  // depth > 8 rejected
}

TEST(ExtensionEngineTest, RpcFrameParserHandlesStreamingAndEnforces32MiBCap) {
    srb::ext::RpcFrameParser parser;
    std::vector<std::string> frames;

    const std::string f1 =
            srb::ext::encodeRpcFrame(std::string_view(R"({"jsonrpc":"2.0","id":1,"result":{"ok":true}})"));
    const std::string f2 =
            srb::ext::encodeRpcFrame(std::string_view(R"({"jsonrpc":"2.0","method":"$/heartbeat","params":{}})"));
    const std::string combined = f1 + f2;

    // Feed in awkward 7-byte chunks
    for (size_t pos = 0; pos < combined.size(); pos += 7) {
        const auto st = parser.feed(std::string_view(combined).substr(pos, 7),
                                    [&](std::string_view p) { frames.emplace_back(p); });
        ASSERT_EQ(st, srb::ext::RpcFrameParser::FeedStatus::Ok);
    }
    ASSERT_EQ(frames.size(), 2U);
    EXPECT_EQ(frames[0], R"({"jsonrpc":"2.0","id":1,"result":{"ok":true}})");

    // Frame > 32 MiB must be rejected before allocation
    srb::ext::RpcFrameParser capParser;
    const auto capStatus = capParser.feed("Content-Length: 40000000\r\n\r\n{}", [](std::string_view) {});
    EXPECT_EQ(capStatus, srb::ext::RpcFrameParser::FeedStatus::FrameTooLarge);
}

TEST(ExtensionEngineTest, LazyStartupZeroCodeSvgInsertRpcSandboxAndAtomicInstall) {
    TempDirGuard tmp("sersif_ext_e2e_test");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path pkgDir = tmp.dir / "pkgs";
    fs::create_directories(pkgDir);

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_EQ(control.getDocument()->getPageCount(), 1U);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    srb::ext::MarketplaceClient mkt(extRoot);
    srb::ext::ExtensionInstaller installer(svc, mkt);

    const std::string cubeSvg =
            R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" width="100" height="100"><rect x="15" y="15" width="70" height="70" fill="none" stroke="#0189F9" stroke-width="4"/></svg>)svg";
    const std::string manifestV1 = R"json({
        "schemaVersion": 1,
        "id": "sersif.cube-demo",
        "version": "1.0.0",
        "targetPlatform": "universal",
        "displayName": { "en": "Cube Demo", "ar": "عرض المكعب" },
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "shapesMenu": [
                { "id": "cube", "label": { "en": "Cube" }, "asset": "shapes/cube.svg", "defaultWidth": 140, "defaultHeight": 140 }
            ]
        }
    })json";

    const fs::path pkgV1 = pkgDir / "cube-1.0.0.srbext";
    ASSERT_TRUE(makeSrbextZip(pkgV1, {{"extension.json", manifestV1}, {"shapes/cube.svg", cubeSvg}}));

    // 1. Install local `.srbext` package
    const auto instRes = installer.installFromLocalSrbext(pkgV1);
    ASSERT_TRUE(instRes.ok) << instRes.errorMessage;
    EXPECT_EQ(instRes.extensionId, "sersif.cube-demo");
    EXPECT_EQ(instRes.version, "1.0.0");

    // 2. Lazy boot invariant: 0 child processes spawned after scan!
    EXPECT_EQ(svc.getActiveHostCount(), 0U);
    ASSERT_EQ(svc.getShapesContributions().size(), 1U);

    // 3. Zero-code SVG shape insertion onto live page
    const auto shape = svc.getShapesContributions().front().spec;
    std::string insertErr;
    ASSERT_TRUE(svc.insertShapeAsset("sersif.cube-demo", shape, &insertErr)) << insertErr;
    EXPECT_EQ(control.getCurrentPage()->getSelectedLayer()->getElementsView().size(), 1U);

    // 4. Board RPC: insertStrokes succeeds & filePath sandbox escape is rejected
    {
        bool handled = false;
        int errCode = 0;
        std::string errMsg;
        const auto strokeParams = srb::json::parse(R"json({
            "strokes": [{
                "tool": "pen", "color": "#10B981", "width": 2.5,
                "points": [{"x": 20, "y": 20}, {"x": 120, "y": 80}]
            }]
        })json");
        ASSERT_TRUE(strokeParams.ok());
        const auto rpcRes = svc.dispatchBoardRpc("sersif.cube-demo", "board/insertStrokes", *strokeParams.value,
                                                 handled, errCode, errMsg);
        EXPECT_TRUE(handled) << errMsg;
        EXPECT_EQ(rpcRes.getInt("insertedStrokes"), 1);
        EXPECT_EQ(control.getCurrentPage()->getSelectedLayer()->getElementsView().size(), 2U);

        // Escape outside extensionPath/storagePath must be denied (-32003)
        srb::json::JsonValue escapeParams = srb::json::JsonValue::object();
        escapeParams["filePath"] = (tmp.dir / "outside_secret.svg").string();
        bool escHandled = true;
        (void)svc.dispatchBoardRpc("sersif.cube-demo", "board/insertSvg", escapeParams, escHandled, errCode, errMsg);
        EXPECT_FALSE(escHandled);
        EXPECT_EQ(errCode, -32003);
    }

    // 5. Marketplace SHA-256 tamper rejection & Anti-Rollback
    {
        const auto realSha = srb::crypto::sha256FileHex(pkgV1);
        ASSERT_TRUE(realSha.has_value());
        std::string badSha = *realSha;
        badSha[0] = (badSha[0] == 'a') ? 'b' : 'a';

        srb::ext::MarketplaceExtensionEntry badEntry;
        badEntry.id = "sersif.cube-demo";
        badEntry.version = "1.0.0";
        srb::ext::PlatformPackageSpec pkgSpec;
        pkgSpec.targetPlatform = "universal";
        pkgSpec.downloadUrl = toFileUrl(pkgV1);
        pkgSpec.sha256 = badSha;
        badEntry.platforms["universal"] = pkgSpec;

        srb::ext::InstallOptions opts;
        opts.allowFileUrl = true;
        const auto tamperRes = installer.installFromMarketplace(badEntry, opts);
        EXPECT_FALSE(tamperRes.ok);

        // Anti-Rollback: fetch revision 10, then reject revision 5
        const fs::path cat10 = pkgDir / "cat10.json";
        const fs::path cat5 = pkgDir / "cat5.json";
        {
            std::ofstream(cat10) << R"({"schemaVersion":1,"catalogRevision":10,"extensions":[]})";
            std::ofstream(cat5) << R"({"schemaVersion":1,"catalogRevision":5,"extensions":[]})";
        }
        EXPECT_TRUE(mkt.fetchCatalog(toFileUrl(cat10), true, false).ok);
        EXPECT_EQ(mkt.getLastCatalogRevision(), 10U);
        EXPECT_FALSE(mkt.fetchCatalog(toFileUrl(cat5), true, false).ok);
    }

    // 6. Uninstall removes extension cleanly
    ASSERT_TRUE(installer.uninstall("sersif.cube-demo", true));
    EXPECT_TRUE(svc.getInstalledExtensions().empty());
}

TEST(ExtensionEngineTest, DeclarativeUiMarkdownEscapesXmlEntities) {
    const std::string escaped =
            srb::ext::DeclarativeUiRenderer::markdownToSafePangoMarkup("Hello **<script>&\"world\"**");
    EXPECT_EQ(escaped, "Hello <b>&lt;script&gt;&amp;&quot;world&quot;</b>");
}

TEST(ExtensionEngineTest, OutOfProcessPythonJsonRpcExtensionDrawsOnBoard) {
    // Locate python3 / python in PATH; skip only if absent on CI host
    gchar* pyExe = g_find_program_in_path("python3");
    if (!pyExe) {
        pyExe = g_find_program_in_path("python");
    }
    if (!pyExe) {
        GTEST_SKIP() << "python3/python not found in PATH";
    }
    const std::string pythonCmd(pyExe);
    g_free(pyExe);

    TempDirGuard tmp("sersif_py_rpc_ext_test");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.py-plotter";
    fs::create_directories(extDir / "runtime");

    // Minimal real Python JSON-RPC 2.0 extension speaking Content-Length framing over stdio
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
    body = sys.stdin.buffer.read(length)
    return json.loads(body.decode("utf-8"))

def send_frame(obj):
    raw = json.dumps(obj).encode("utf-8")
    sys.stdout.buffer.write(f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii") + raw)
    sys.stdout.buffer.flush()

req_id = 100
while True:
    msg = read_frame()
    if msg is None:
        break
    method = msg.get("method")
    mid = msg.get("id")
    if method == "initialize":
        send_frame({"jsonrpc": "2.0", "id": mid, "result": {"serverInfo": {"name": "py-plotter", "version": "1.0.0"}}})
    elif method == "$/heartbeat":
        send_frame({"jsonrpc": "2.0", "id": mid, "result": {"alive": True}})
    elif method == "command/execute":
        # Call back into Sersif Board core to insert a plotted stroke!
        req_id += 1
        send_frame({
            "jsonrpc": "2.0", "id": req_id, "method": "board/insertStrokes",
            "params": {"strokes": [{"tool": "pen", "color": "#EF4444", "width": 2.0,
                                    "points": [{"x": 10, "y": 50}, {"x": 60, "y": 20}, {"x": 110, "y": 50}]}]}
        })
        _ = read_frame()  # consume core response
        send_frame({"jsonrpc": "2.0", "id": mid, "result": {"plotted": True}})
    elif method == "shutdown":
        send_frame({"jsonrpc": "2.0", "id": mid, "result": None})
    elif method == "exit":
        break
)py";
    {
        std::ofstream(extDir / "runtime" / "host.py", std::ios::binary) << pyScript;
    }

    srb::json::JsonValue manifest = srb::json::JsonValue::object();
    manifest["schemaVersion"] = 1;
    manifest["id"] = "sersif.py-plotter";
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
    // Strict lazy activation: 0 processes spawned at scan!
    EXPECT_EQ(svc.getActiveHostCount(), 0U);

    // Execute command -> lazily spawns Python process -> Python draws stroke onto board via JSON-RPC!
    std::string execErr;
    ASSERT_TRUE(svc.executeCommand("sersif.py-plotter", "plotSin", srb::json::JsonValue::object(), &execErr))
            << execErr;
    EXPECT_EQ(svc.getActiveHostCount(), 1U);
    EXPECT_EQ(control.getCurrentPage()->getSelectedLayer()->getElementsView().size(), 1U);

    svc.shutdownAllHosts();
    EXPECT_EQ(svc.getActiveHostCount(), 0U);
}

TEST(ExtensionEngineTest, ManifestMetadataDeferredLegacyShowAndDrawerAction) {
    // 1. Valid manifest with metadata, toolbarTools, deferred & explicit showInLegacyMenu, and drawer command action
    const std::string jsonWithToolbar = R"json({
        "schemaVersion": 1,
        "id": "sersif.physics-demo",
        "version": "2.0.0",
        "targetPlatform": "universal",
        "verifiedPublisher": true,
        "repository": "sersif/sersif-marketplace",
        "readme": "docs/README.md",
        "changelog": "docs/CHANGELOG.md",
        "runtime": { "kind": "zero-code" },
        "license": "MIT",
        "contributes": {
            "toolbarTools": [
                {
                    "id": "drawerBtn",
                    "label": { "en": "3D Shapes" },
                    "icon": "icon.svg",
                    "command": "openDrawer"
                }
            ],
            "shapesMenu": [
                {
                    "id": "cube3d",
                    "label": { "en": "Cube" },
                    "webviewEntry": "web/viewer.html?model=cube3d",
                    "group": "solids"
                },
                {
                    "id": "legacyCube",
                    "label": { "en": "Legacy Cube" },
                    "webviewEntry": "web/viewer.html?model=cube3d",
                    "group": "solids",
                    "showInLegacyMenu": true
                }
            ],
            "commandPalette": [
                {
                    "command": "openDrawer",
                    "title": { "en": "Toggle 3D Drawer" },
                    "action": "shapesDrawer"
                }
            ]
        }
    })json";

    const auto parsedToolbar = srb::ext::parseExtensionManifest(jsonWithToolbar);
    ASSERT_TRUE(parsedToolbar.ok()) << parsedToolbar.error;
    EXPECT_EQ(parsedToolbar.manifest->readme, "docs/README.md");
    EXPECT_EQ(parsedToolbar.manifest->changelog, "docs/CHANGELOG.md");
    EXPECT_EQ(parsedToolbar.manifest->repository, "sersif/sersif-marketplace");
    EXPECT_TRUE(parsedToolbar.manifest->verifiedPublisher);
    ASSERT_EQ(parsedToolbar.manifest->contributes.shapesMenu.size(), 2U);
    EXPECT_FALSE(parsedToolbar.manifest->contributes.shapesMenu[0].hasExplicitShowInLegacyMenu);
    EXPECT_FALSE(parsedToolbar.manifest->contributes.shapesMenu[0].showInLegacyMenu);
    EXPECT_TRUE(parsedToolbar.manifest->contributes.shapesMenu[1].hasExplicitShowInLegacyMenu);
    EXPECT_TRUE(parsedToolbar.manifest->contributes.shapesMenu[1].showInLegacyMenu);
    ASSERT_EQ(parsedToolbar.manifest->contributes.commandPalette.size(), 1U);
    EXPECT_EQ(parsedToolbar.manifest->contributes.commandPalette[0].action, "shapesDrawer");

    // 2. Without toolbarTools, omitted showInLegacyMenu defaults to true
    const std::string jsonNoToolbar = R"json({
        "schemaVersion": 1,
        "id": "sersif.legacy-only",
        "version": "1.0.0",
        "contributes": {
            "shapesMenu": [
                { "id": "tri", "label": { "en": "Triangle" }, "asset": "tri.svg" }
            ]
        }
    })json";
    const auto parsedNoToolbar = srb::ext::parseExtensionManifest(jsonNoToolbar);
    ASSERT_TRUE(parsedNoToolbar.ok()) << parsedNoToolbar.error;
    ASSERT_EQ(parsedNoToolbar.manifest->contributes.shapesMenu.size(), 1U);
    EXPECT_TRUE(parsedNoToolbar.manifest->contributes.shapesMenu[0].showInLegacyMenu);

    // 3. Reject path traversal in readme and changelog
    EXPECT_FALSE(srb::ext::parseExtensionManifest(
                         R"({"schemaVersion":1,"id":"a.b","version":"1.0","readme":"../secret.md"})")
                         .ok());
    EXPECT_FALSE(srb::ext::parseExtensionManifest(
                         R"({"schemaVersion":1,"id":"a.b","version":"1.0","changelog":"docs/../../secret.md"})")
                         .ok());
    EXPECT_FALSE(srb::ext::parseExtensionManifest(
                         R"({"schemaVersion":1,"id":"a.b","version":"1.0","readme":"/etc/passwd"})")
                         .ok());

    // 4. Service filtering (getLegacyShapesMenuContributions vs getShapesContributions) & shapesDrawer callback
    TempDirGuard tmp("sersif_ext_drawer_action_test");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.physics-demo";
    fs::create_directories(extDir);
    {
        std::ofstream(extDir / "extension.json", std::ios::binary) << jsonWithToolbar;
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);
    EXPECT_EQ(svc.getShapesContributions().size(), 2U);
    const auto legacyShapes = svc.getLegacyShapesMenuContributions();
    ASSERT_EQ(legacyShapes.size(), 1U);
    EXPECT_EQ(legacyShapes[0].spec.id, "legacyCube");

    std::vector<std::string> toggledExtIds;
    svc.setShapesDrawerToggleCallback([&](std::string_view extId) { toggledExtIds.emplace_back(extId); });

    // Regression: addChangeListener + removeChangeListener(id) unregisters cleanly without retaining dead callbacks
    int listener1Calls = 0;
    int listener2Calls = 0;
    const auto lid1 = svc.addChangeListener([&]() { ++listener1Calls; });
    const auto lid2 = svc.addChangeListener([&]() { ++listener2Calls; });
    EXPECT_NE(lid1, 0U);
    EXPECT_NE(lid2, 0U);
    EXPECT_NE(lid1, lid2);

    ASSERT_TRUE(svc.setExtensionEnabled("sersif.physics-demo", false));
    EXPECT_EQ(listener1Calls, 1);
    EXPECT_EQ(listener2Calls, 1);

    svc.removeChangeListener(lid1);
    svc.removeChangeListener(0);       // Safe no-op for invalid id
    svc.removeChangeListener(999999);  // Safe no-op for unknown id
    ASSERT_TRUE(svc.setExtensionEnabled("sersif.physics-demo", true));
    EXPECT_EQ(listener1Calls, 1);
    EXPECT_EQ(listener2Calls, 2);

    std::string execErr;
    ASSERT_TRUE(svc.executeCommand("sersif.physics-demo", "openDrawer", srb::json::JsonValue::object(), &execErr))
            << execErr;
    ASSERT_TRUE(svc.executeCanonicalCommand("ext.sersif.physics-demo.openDrawer", srb::json::JsonValue::object(),
                                            &execErr))
            << execErr;
    ASSERT_EQ(toggledExtIds.size(), 2U);
    EXPECT_EQ(toggledExtIds[0], "sersif.physics-demo");
    EXPECT_EQ(toggledExtIds[1], "sersif.physics-demo");
}

TEST(ExtensionEngineTest, BoardInsertImageExplicitPageIndexAndCoordinates) {
    TempDirGuard tmp("sersif_ext_insert_page_idx");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.img-page";
    fs::create_directories(extDir);
    {
        std::ofstream(extDir / "extension.json", std::ios::binary)
                << R"({"schemaVersion":1,"id":"sersif.img-page","version":"1.0.0","targetPlatform":"universal","license":"MIT"})";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    control.addDefaultPage(std::nullopt);
    ASSERT_EQ(control.getDocument()->getPageCount(), 2U);
    EXPECT_EQ(control.getCurrentPageNo(), 0U);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);

    // Valid 1x1 transparent PNG
    const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["dataBase64"] = "data:image/png;base64," + srb::crypto::encodeBase64(kPng);
    params["pageIndex"] = 1;
    params["x"] = -12.0;
    params["y"] = 14.0;
    params["width"] = 150.0;
    params["height"] = 90.0;

    bool handled = false;
    int errCode = 0;
    std::string errMsg;
    const auto res = svc.dispatchBoardRpc("sersif.img-page", "board/insertImage", params, handled, errCode, errMsg);
    ASSERT_TRUE(handled) << errMsg;
    EXPECT_TRUE(res.getBool("inserted"));

    // Page 0 untouched; Page 1 has image at exact explicit (x, y, width, height)
    EXPECT_EQ(control.getDocument()->getPage(0)->getSelectedLayer()->getElementsView().size(), 0U);
    const auto& p1Elems = control.getDocument()->getPage(1)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(p1Elems.size(), 1U);
    const auto bounds = p1Elems[0]->getSnappedBounds();
    EXPECT_NEAR(bounds.x, -12.0, 1e-4);
    EXPECT_NEAR(bounds.y, 14.0, 1e-4);
    EXPECT_NEAR(bounds.width, 150.0, 1e-4);
    EXPECT_NEAR(bounds.height, 90.0, 1e-4);

    // Out-of-range and negative pageIndex rejected (-32602)
    params["pageIndex"] = 99;
    handled = true;
    (void)svc.dispatchBoardRpc("sersif.img-page", "board/insertImage", params, handled, errCode, errMsg);
    EXPECT_FALSE(handled);
    EXPECT_EQ(errCode, -32602);

    params["pageIndex"] = -1;
    handled = true;
    (void)svc.dispatchBoardRpc("sersif.img-page", "board/insertImage", params, handled, errCode, errMsg);
    EXPECT_FALSE(handled);
    EXPECT_EQ(errCode, -32602);
}

TEST(ExtensionEngineTest, MarketplaceCatalogMetadataFieldsAndVerifiedSync) {
    const std::string catJson = R"json({
        "schemaVersion": 1,
        "catalogRevision": 42,
        "generatedAt": "2026-12-11T18:30:00Z",
        "marketplaceUrl": ".",
        "extensions": [
            {
                "id": "sersif.pub-sync",
                "version": "2.0.0",
                "verified": false,
                "verifiedPublisher": true,
                "rating": 4.9,
                "ratingCount": 128,
                "downloads": 14200,
                "readmeUrl": "packages/sersif.pub-sync/2.0.0/README.md",
                "changelogUrl": "packages/sersif.pub-sync/2.0.0/CHANGELOG.md",
                "repository": "sersif/sersif-marketplace",
                "publishedAt": "2026-10-15T10:00:00Z",
                "updatedAt": "2026-12-11T18:30:00Z"
            },
            {
                "id": "sersif.legacy-verified",
                "version": "1.2.0",
                "verified": true,
                "rating": 4.5,
                "ratingCount": 10,
                "downloads": 500
            }
        ]
    })json";

    std::string err;
    const auto catOpt =
            srb::ext::MarketplaceClient::parseCatalogJson(catJson, &err, "https://cdn.example.org/mkt");
    ASSERT_TRUE(catOpt.has_value()) << err;
    ASSERT_EQ(catOpt->extensions.size(), 2U);

    const auto& e0 = catOpt->extensions[0];
    EXPECT_TRUE(e0.verified);
    EXPECT_TRUE(e0.verifiedPublisher);
    EXPECT_DOUBLE_EQ(e0.rating, 4.9);
    EXPECT_EQ(e0.ratingCount, 128);
    EXPECT_EQ(e0.downloads, 14200);
    EXPECT_EQ(e0.readmeUrl, "https://cdn.example.org/mkt/packages/sersif.pub-sync/2.0.0/README.md");
    EXPECT_EQ(e0.changelogUrl, "https://cdn.example.org/mkt/packages/sersif.pub-sync/2.0.0/CHANGELOG.md");
    EXPECT_EQ(e0.repository, "sersif/sersif-marketplace");
    EXPECT_EQ(e0.publishedAt, "2026-10-15T10:00:00Z");
    EXPECT_EQ(e0.updatedAt, "2026-12-11T18:30:00Z");

    const auto& e1 = catOpt->extensions[1];
    EXPECT_TRUE(e1.verified);
    EXPECT_TRUE(e1.verifiedPublisher);
}

TEST(ExtensionEngineTest, BoardInsertImageAttachesAndCapsExtensionMetadata) {
    TempDirGuard tmp("sersif_ext_insert_meta");
    const fs::path extRoot = tmp.dir / "extensions";
    const fs::path extDir = extRoot / "sersif.meta-test";
    fs::create_directories(extDir);
    {
        std::ofstream(extDir / "extension.json", std::ios::binary)
                << R"({"schemaVersion":1,"id":"sersif.meta-test","version":"1.0.0","targetPlatform":"universal","license":"MIT"})";
    }

    GladeSearchpath gladePath = createTestGladeSearchpath();
    Control control(nullptr, &gladePath);
    control.addDefaultPage(std::nullopt);
    ASSERT_EQ(control.getDocument()->getPageCount(), 1U);

    srb::ext::SersifExtensionService svc(&control, extRoot);
    ASSERT_EQ(svc.scanInstalledExtensions(), 1U);

    const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    const std::string dataUri = "data:image/png;base64," + srb::crypto::encodeBase64(kPng);

    // 1. board/insertImage attaches valid extensionMetadata JSON to created Image
    const std::string metaJson =
            R"({"extensionId":"sersif.meta-test","modelId":"coord-spherical","params":{"r":2.0,"theta":48,"phi":40}})";
    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["dataBase64"] = dataUri;
    params["x"] = 40.0;
    params["y"] = 50.0;
    params["width"] = 180.0;
    params["height"] = 140.0;
    params["extensionMetadata"] = metaJson;

    bool handled = false;
    int errCode = 0;
    std::string errMsg;
    const auto res = svc.dispatchBoardRpc("sersif.meta-test", "board/insertImage", params, handled, errCode, errMsg);
    ASSERT_TRUE(handled) << errMsg;
    EXPECT_TRUE(res.getBool("inserted"));

    Layer* layer = control.getCurrentPage()->getSelectedLayer();
    ASSERT_NE(layer, nullptr);
    {
        const auto elems = layer->getElementsView();
        ASSERT_EQ(elems.size(), 1U);
        const auto* imgWithMeta = dynamic_cast<const Image*>(elems[0]);
        ASSERT_NE(imgWithMeta, nullptr);
        EXPECT_TRUE(imgWithMeta->hasExtensionMetadata());
        EXPECT_EQ(imgWithMeta->getExtensionMetadata(), metaJson);
    }

    // 2. board/insertImage without extensionMetadata leaves Image metadata empty
    srb::json::JsonValue plainParams = srb::json::JsonValue::object();
    plainParams["dataBase64"] = dataUri;
    plainParams["width"] = 100.0;
    plainParams["height"] = 100.0;
    handled = false;
    errCode = 0;
    errMsg.clear();
    const auto plainRes =
            svc.dispatchBoardRpc("sersif.meta-test", "board/insertImage", plainParams, handled, errCode, errMsg);
    ASSERT_TRUE(handled) << errMsg;
    EXPECT_TRUE(plainRes.getBool("inserted"));
    {
        const auto elems = layer->getElementsView();
        ASSERT_EQ(elems.size(), 2U);
        const auto* imgPlain = dynamic_cast<const Image*>(elems[1]);
        ASSERT_NE(imgPlain, nullptr);
        EXPECT_FALSE(imgPlain->hasExtensionMetadata());
    }

    // 3. Oversized extensionMetadata (> 65536 bytes) must either be rejected (-32602) or capped <= 65536 bytes
    srb::json::JsonValue oversizedParams = srb::json::JsonValue::object();
    oversizedParams["dataBase64"] = dataUri;
    oversizedParams["width"] = 100.0;
    oversizedParams["height"] = 100.0;
    oversizedParams["extensionMetadata"] = std::string(70000, 'a');
    handled = true;
    errCode = 0;
    errMsg.clear();
    const size_t countBeforeOversized = layer->getElementsView().size();
    (void)svc.dispatchBoardRpc("sersif.meta-test", "board/insertImage", oversizedParams, handled, errCode, errMsg);
    {
        const auto elems = layer->getElementsView();
        if (!handled) {
            EXPECT_EQ(errCode, -32602);
            EXPECT_EQ(elems.size(), countBeforeOversized);
        } else {
            ASSERT_EQ(elems.size(), countBeforeOversized + 1U);
            const auto* imgCapped = dynamic_cast<const Image*>(elems.back());
            ASSERT_NE(imgCapped, nullptr);
            EXPECT_LE(imgCapped->getExtensionMetadata().size(), 65536U);
        }
    }

    // 4. Invalid UTF-8 in extensionMetadata must either be rejected (-32602) or stripped so stored metadata is valid UTF-8
    srb::json::JsonValue badUtf8Params = srb::json::JsonValue::object();
    badUtf8Params["dataBase64"] = dataUri;
    badUtf8Params["width"] = 100.0;
    badUtf8Params["height"] = 100.0;
    badUtf8Params["extensionMetadata"] = std::string("{\"bad\":\"\xFF\xFE\"}");
    handled = true;
    errCode = 0;
    errMsg.clear();
    const size_t countBeforeBadUtf8 = layer->getElementsView().size();
    (void)svc.dispatchBoardRpc("sersif.meta-test", "board/insertImage", badUtf8Params, handled, errCode, errMsg);
    {
        const auto elems = layer->getElementsView();
        if (!handled) {
            EXPECT_EQ(errCode, -32602);
            EXPECT_EQ(elems.size(), countBeforeBadUtf8);
        } else {
            ASSERT_EQ(elems.size(), countBeforeBadUtf8 + 1U);
            const auto* imgSanitized = dynamic_cast<const Image*>(elems.back());
            ASSERT_NE(imgSanitized, nullptr);
            const auto& stored = imgSanitized->getExtensionMetadata();
            EXPECT_TRUE(g_utf8_validate(stored.data(), static_cast<gssize>(stored.size()), nullptr));
        }
    }
}

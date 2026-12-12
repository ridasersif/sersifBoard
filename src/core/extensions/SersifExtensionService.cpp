#include "SersifExtensionService.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <librsvg/rsvg.h>

#include "config.h"
#include "control/Control.h"
#include "control/settings/Settings.h"
#include "control/tools/EditSelection.h"
#include "control/tools/ImageHandler.h"
#include "gui/BoardView.h"
#include "gui/PageView.h"
#include "model/Document.h"
#include "model/Element.h"
#include "model/Image.h"
#include "model/Layer.h"
#include "model/Point.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "undo/GroupUndoAction.h"
#include "undo/InsertUndoAction.h"
#include "undo/UndoRedoHandler.h"
#include "util/Color.h"
#include "util/CryptoVerify.h"
#include "util/PathUtil.h"
#include "util/Util.h"
#include "util/ZipArchiveExtractor.h"
#include "util/raii/GObjectSPtr.h"

namespace srb::ext {

namespace {

constexpr size_t MAX_INSERT_ASSET_BYTES = 16U * 1024U * 1024U;
constexpr size_t MAX_EXTENSION_METADATA_BYTES = 65536U;

bool isPathStrictlyInside(const fs::path& candidate, const fs::path& root) {
    std::error_code ec;
    const fs::path cRoot = fs::weakly_canonical(root, ec);
    if (ec) {
        return false;
    }
    const fs::path cCand = fs::weakly_canonical(candidate, ec);
    if (ec) {
        return false;
    }
    auto rIt = cRoot.begin();
    auto cIt = cCand.begin();
    for (; rIt != cRoot.end(); ++rIt, ++cIt) {
        if (cIt == cCand.end() || *rIt != *cIt) {
            return false;
        }
    }
    return true;
}

std::optional<std::string> readBinaryFileCapped(const fs::path& path, size_t maxBytes) {
    std::error_code ec;
    if (!fs::exists(path, ec) || !fs::is_regular_file(path, ec)) {
        return std::nullopt;
    }
    const auto sz = fs::file_size(path, ec);
    if (ec || sz > maxBytes) {
        return std::nullopt;
    }
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        return std::nullopt;
    }
    std::string out(static_cast<size_t>(sz), '\0');
    if (sz > 0) {
        ifs.read(out.data(), static_cast<std::streamsize>(sz));
        if (!ifs.good() && !ifs.eof()) {
            return std::nullopt;
        }
    }
    return out;
}

cairo_status_t pngWriteToString(void* closure, const unsigned char* data, unsigned int length) {
    auto* out = static_cast<std::string*>(closure);
    out->append(reinterpret_cast<const char*>(data), length);
    return CAIRO_STATUS_SUCCESS;
}

/**
 * Render an SVG string at crisp 3x DPI via librsvg into PNG bytes suitable for Image elements.
 */
std::optional<std::string> rasterizeSvgToPng(std::string_view svgUtf8, double targetWidth, double targetHeight) {
    if (svgUtf8.empty()) {
        return std::nullopt;
    }
    GError* err = nullptr;
    RsvgHandle* handle = rsvg_handle_new_from_data(reinterpret_cast<const guint8*>(svgUtf8.data()), svgUtf8.size(), &err);
    if (!handle) {
        if (err) {
            g_error_free(err);
        }
        return std::nullopt;
    }

    gdouble outW = targetWidth > 4.0 ? targetWidth : 180.0;
    gdouble outH = targetHeight > 4.0 ? targetHeight : 180.0;
    gdouble intrinsicW = 0.0;
    gdouble intrinsicH = 0.0;
    if (rsvg_handle_get_intrinsic_size_in_pixels(handle, &intrinsicW, &intrinsicH) && intrinsicW > 1.0 &&
        intrinsicH > 1.0) {
        if (targetWidth <= 0.0 && targetHeight <= 0.0) {
            outW = intrinsicW;
            outH = intrinsicH;
        } else if (targetWidth > 0.0 && targetHeight <= 0.0) {
            outW = targetWidth;
            outH = targetWidth * (intrinsicH / intrinsicW);
        } else if (targetHeight > 0.0 && targetWidth <= 0.0) {
            outH = targetHeight;
            outW = targetHeight * (intrinsicW / intrinsicH);
        }
    }

    constexpr double SCALE = 3.0;
    const int pxW = std::clamp(static_cast<int>(std::ceil(outW * SCALE)), 16, 2048);
    const int pxH = std::clamp(static_cast<int>(std::ceil(outH * SCALE)), 16, 2048);

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pxW, pxH);
    cairo_t* cr = cairo_create(surf);
    RsvgRectangle viewport{0.0, 0.0, static_cast<double>(pxW), static_cast<double>(pxH)};
    const gboolean rendered = rsvg_handle_render_document(handle, cr, &viewport, &err);
    cairo_destroy(cr);
    g_object_unref(handle);
    if (err) {
        g_error_free(err);
    }
    if (!rendered) {
        cairo_surface_destroy(surf);
        return std::nullopt;
    }

    std::string pngBytes;
    const cairo_status_t st = cairo_surface_write_to_png_stream(surf, pngWriteToString, &pngBytes);
    cairo_surface_destroy(surf);
    if (st != CAIRO_STATUS_SUCCESS || pngBytes.empty()) {
        return std::nullopt;
    }
    return pngBytes;
}

Color parseHexColorOrDefault(std::string_view hex, Color fallback) {
    if (hex.empty()) {
        return fallback;
    }
    if (hex.front() == '#') {
        hex.remove_prefix(1);
    }
    if (hex.size() != 6) {
        return fallback;
    }
    const auto bytes = srb::crypto::decodeHex(hex);
    if (!bytes || bytes->size() != 3) {
        return fallback;
    }
    return Color{static_cast<uint32_t>((static_cast<uint32_t>((*bytes)[0]) << 16U) |
                                       (static_cast<uint32_t>((*bytes)[1]) << 8U) |
                                       static_cast<uint32_t>((*bytes)[2]))};
}

bool isSafeRelativeWebviewEntry(std::string_view entry) noexcept {
    if (entry.empty()) {
        return false;
    }
    const size_t q = entry.find('?');
    const size_t h = entry.find('#');
    const size_t cut = std::min(q, h);
    const std::string_view base = (cut == std::string_view::npos) ? entry : entry.substr(0, cut);
    if (base.empty()) {
        return false;
    }
    return srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath(base);
}

bool startsWithAsciiI(std::string_view str, std::string_view prefix) noexcept {
    if (str.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(str[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

std::string toLowerAscii(std::string_view str) {
    std::string out;
    out.reserve(str.size());
    for (char c: str) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

}  // namespace

SersifExtensionService::SersifExtensionService(Control* control, fs::path root):
        control(control), extensionsRoot(std::move(root)) {
    if (this->extensionsRoot.empty()) {
        this->extensionsRoot = Util::getConfigSubfolder("extensions");
    }
    std::error_code ec;
    fs::create_directories(this->extensionsRoot, ec);
    loadStateFile();
}

SersifExtensionService::~SersifExtensionService() {
    if (lifetimeToken) {
        lifetimeToken->store(false);
        lifetimeToken.reset();
    }
    shutdownAllHosts();
}

fs::path SersifExtensionService::getExtensionStorageDir(std::string_view extId) const {
    const fs::path base = extensionsRoot.parent_path() / "ext-storage";
    const fs::path dir =
            base / fs::path(std::u8string(reinterpret_cast<const char8_t*>(extId.data()), extId.size()));
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

void SersifExtensionService::loadStateFile() {
    const fs::path stateFile = extensionsRoot / "extensions-state.json";
    const auto raw = readBinaryFileCapped(stateFile, 2U * 1024U * 1024U);
    if (!raw) {
        return;
    }
    const auto parsed = srb::json::parse(*raw);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return;
    }
    const auto& root = *parsed.value;
    if (const auto* dis = root.find("disabled"); dis && dis->isArray()) {
        for (const auto& item: dis->asArray()) {
            if (item.isString()) {
                disabledExtensionIds.insert(item.asString());
            }
        }
    }
    if (const auto* st = root.find("settings"); st && st->isObject()) {
        for (const auto& [k, v]: st->asObject()) {
            extensionSettings[k] = v;
        }
    }
}

void SersifExtensionService::saveStateFile() const {
    srb::json::JsonValue root = srb::json::JsonValue::object();
    srb::json::JsonValue dis = srb::json::JsonValue::array();
    for (const auto& id: disabledExtensionIds) {
        dis.pushBack(id);
    }
    root["disabled"] = std::move(dis);

    srb::json::JsonValue st = srb::json::JsonValue::object();
    for (const auto& [k, v]: extensionSettings) {
        st[k] = v;
    }
    root["settings"] = std::move(st);

    std::error_code ec;
    fs::create_directories(extensionsRoot, ec);
    const fs::path stateFile = extensionsRoot / "extensions-state.json";
    std::ofstream ofs(stateFile, std::ios::binary | std::ios::trunc);
    if (ofs.is_open()) {
        ofs << root.dump(2);
    }
}

size_t SersifExtensionService::scanInstalledExtensions() {
    std::map<std::string, InstalledExtensionRecord, std::less<>> discovered;
    std::error_code ec;
    if (fs::exists(extensionsRoot, ec) && fs::is_directory(extensionsRoot, ec)) {
        for (const auto& entry: fs::directory_iterator(extensionsRoot, ec)) {
            if (!entry.is_directory(ec)) {
                continue;
            }
            const auto dirName = entry.path().filename().string();
            // Skip internal staging/backup/hidden folders
            if (dirName.empty() || dirName.front() == '.') {
                continue;
            }
            const fs::path manifestPath = entry.path() / "extension.json";
            if (!fs::exists(manifestPath, ec)) {
                continue;
            }
            auto parsed = parseExtensionManifestFile(manifestPath);
            if (!parsed.ok()) {
                continue;
            }
            if (!isPlatformCompatible(parsed.manifest->targetPlatform)) {
                continue;
            }
            // Check verified marker file written by ExtensionInstaller
            if (fs::exists(entry.path() / ".sersif-verified", ec)) {
                parsed.manifest->verifiedSignature = true;
            }
            InstalledExtensionRecord rec;
            rec.manifest = std::move(*parsed.manifest);
            discovered.insert_or_assign(rec.manifest.id, std::move(rec));
        }
    }

    {
        std::lock_guard lock(mtx);
        for (auto& [id, rec]: discovered) {
            rec.enabled = (disabledExtensionIds.find(id) == disabledExtensionIds.end());
            if (auto it = activeHosts.find(id); it != activeHosts.end() && it->second) {
                rec.hostState = it->second->getState();
            }
        }
        extensions = std::move(discovered);
    }

    notifyListeners();
    return extensions.size();
}

void SersifExtensionService::shutdownAllHosts() {
    std::map<std::string, std::unique_ptr<JsonRpcHostProcess>, std::less<>> hostsToStop;
    {
        std::lock_guard lock(mtx);
        hostsToStop.swap(activeHosts);
    }
    for (auto& [id, host]: hostsToStop) {
        if (host) {
            host->stop(800);
        }
    }
}

std::vector<InstalledExtensionRecord> SersifExtensionService::getInstalledExtensions() const {
    std::lock_guard lock(mtx);
    std::vector<InstalledExtensionRecord> out;
    out.reserve(extensions.size());
    for (const auto& [id, rec]: extensions) {
        out.push_back(rec);
    }
    return out;
}

std::optional<InstalledExtensionRecord> SersifExtensionService::findExtension(std::string_view extId) const {
    std::lock_guard lock(mtx);
    if (auto it = extensions.find(extId); it != extensions.end()) {
        return it->second;
    }
    return std::nullopt;
}

size_t SersifExtensionService::getActiveHostCount() const {
    std::lock_guard lock(mtx);
    size_t count = 0;
    for (const auto& [id, host]: activeHosts) {
        if (host && host->isRunning()) {
            ++count;
        }
    }
    return count;
}

bool SersifExtensionService::setExtensionEnabled(std::string_view extId, bool enabled) {
    std::unique_ptr<JsonRpcHostProcess> hostToStop;
    {
        std::lock_guard lock(mtx);
        auto it = extensions.find(extId);
        if (it == extensions.end()) {
            return false;
        }
        it->second.enabled = enabled;
        if (enabled) {
            disabledExtensionIds.erase(std::string(extId));
        } else {
            disabledExtensionIds.insert(std::string(extId));
            if (auto hit = activeHosts.find(extId); hit != activeHosts.end()) {
                hostToStop = std::move(hit->second);
                activeHosts.erase(hit);
            }
            it->second.hostState = HostResponsiveState::Stopped;
        }
        saveStateFile();
    }
    if (hostToStop) {
        hostToStop->stop(800);
    }
    notifyListeners();
    return true;
}

bool SersifExtensionService::stopExtensionHost(std::string_view extId) {
    std::unique_ptr<JsonRpcHostProcess> hostToStop;
    {
        std::lock_guard lock(mtx);
        if (auto hit = activeHosts.find(extId); hit != activeHosts.end()) {
            hostToStop = std::move(hit->second);
            activeHosts.erase(hit);
        }
        if (auto it = extensions.find(extId); it != extensions.end()) {
            it->second.hostState = HostResponsiveState::Stopped;
        }
    }
    if (hostToStop) {
        hostToStop->stop(800);
        return true;
    }
    return false;
}

std::vector<RegisteredShapeItem> SersifExtensionService::getShapesContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredShapeItem> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& sh: rec.manifest.contributes.shapesMenu) {
            out.push_back({id, rec.manifest.installDir, sh});
        }
    }
    return out;
}

std::vector<RegisteredShapeItem> SersifExtensionService::getLegacyShapesMenuContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredShapeItem> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& sh: rec.manifest.contributes.shapesMenu) {
            if (sh.showInLegacyMenu) {
                out.push_back({id, rec.manifest.installDir, sh});
            }
        }
    }
    return out;
}

std::vector<RegisteredToolbarTool> SersifExtensionService::getToolbarToolContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredToolbarTool> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& tb: rec.manifest.contributes.toolbarTools) {
            out.push_back({
                    id,
                    "EXT::" + id + "::" + tb.id,
                    makeCanonicalCommandId(id, tb.command.empty() ? tb.id : tb.command),
                    rec.manifest.installDir,
                    tb,
            });
        }
    }
    return out;
}

std::vector<RegisteredSelectionAction> SersifExtensionService::getSelectionBarContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredSelectionAction> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& sa: rec.manifest.contributes.selectionBarActions) {
            out.push_back({
                    id,
                    makeCanonicalCommandId(id, sa.command.empty() ? sa.id : sa.command),
                    rec.manifest.installDir,
                    sa,
            });
        }
    }
    return out;
}

std::vector<RegisteredPdfDockAction> SersifExtensionService::getPdfDockContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredPdfDockAction> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& pa: rec.manifest.contributes.pdfDockActions) {
            out.push_back({
                    id,
                    makeCanonicalCommandId(id, pa.command.empty() ? pa.id : pa.command),
                    rec.manifest.installDir,
                    pa,
            });
        }
    }
    return out;
}

std::vector<RegisteredSidePanel> SersifExtensionService::getSidePanelContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredSidePanel> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& sp: rec.manifest.contributes.sidePanels) {
            out.push_back({id, rec.manifest.installDir, sp});
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.spec.order < b.spec.order; });
    return out;
}

std::vector<RegisteredCommand> SersifExtensionService::getCommandContributions() const {
    std::lock_guard lock(mtx);
    std::vector<RegisteredCommand> out;
    for (const auto& [id, rec]: extensions) {
        if (!rec.enabled) {
            continue;
        }
        for (const auto& cmd: rec.manifest.contributes.commandPalette) {
            out.push_back({id, makeCanonicalCommandId(id, cmd.command), cmd});
        }
    }
    return out;
}

srb::json::JsonValue SersifExtensionService::buildInitializeParams(const ExtensionManifest& manifest) const {
    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["protocolVersion"] = "1.0";
    params["sersifVersion"] = std::string(PROJECT_VERSION);
    params["extensionId"] = manifest.id;
    const auto u8Install = manifest.installDir.u8string();
    params["extensionPath"] = std::string(reinterpret_cast<const char*>(u8Install.data()), u8Install.size());
    const auto storageDir = getExtensionStorageDir(manifest.id);
    const auto u8Storage = storageDir.u8string();
    params["storagePath"] = std::string(reinterpret_cast<const char*>(u8Storage.data()), u8Storage.size());

    std::string locale = "en";
    if (control && control->getSettings()) {
        const auto pref = control->getSettings()->getPreferredLocale();
        if (!pref.empty()) {
            locale = pref;
        }
    }
    params["locale"] = locale;
    params["direction"] = (locale.rfind("ar", 0) == 0 || locale.rfind("he", 0) == 0) ? "rtl" : "ltr";

    srb::json::JsonValue caps = srb::json::JsonValue::object();
    caps["webview"] = true;
    caps["declarativeUi"] = true;
    caps["canvasVectorInsert"] = true;
    caps["pdfDock"] = true;
    caps["selectionSnapshot"] = true;
    params["capabilities"] = std::move(caps);
    return params;
}

JsonRpcHostProcess* SersifExtensionService::ensureHostActivated(std::string_view extId, std::string& errorOut) {
    ExtensionManifest manifest;
    {
        std::lock_guard lock(mtx);
        auto it = extensions.find(extId);
        if (it == extensions.end()) {
            errorOut = "Extension not found: " + std::string(extId);
            return nullptr;
        }
        if (!it->second.enabled) {
            errorOut = "Extension is disabled: " + std::string(extId);
            return nullptr;
        }
        manifest = it->second.manifest;
        if (auto hit = activeHosts.find(extId); hit != activeHosts.end() && hit->second && hit->second->isRunning()) {
            return hit->second.get();
        }
    }

    if (manifest.runtime.kind == RuntimeKind::ZeroCode) {
        errorOut = "Zero-code extension has no external process";
        return nullptr;
    }

    std::string execCmd = manifest.runtime.command;
    if (manifest.runtime.kind == RuntimeKind::Native) {
        const auto safeBin = resolveSafeExtensionAssetPath(manifest.installDir, manifest.runtime.command);
        if (!safeBin || !fs::exists(*safeBin)) {
            errorOut = "Native extension binary not found: " + manifest.runtime.command;
            return nullptr;
        }
        const auto u8 = safeBin->u8string();
        execCmd.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    if (execCmd.empty()) {
        errorOut = "Extension runtime.command is empty";
        return nullptr;
    }

    auto host = std::make_unique<JsonRpcHostProcess>(manifest.id, execCmd, manifest.runtime.args, manifest.installDir);
    const std::string extIdStr = manifest.id;
    host->setInboundRequestHandler([this, extIdStr](std::string_view method, const srb::json::JsonValue& params,
                                                    bool& handled, int& errCode, std::string& errMsg) {
        return this->dispatchBoardRpc(extIdStr, method, params, handled, errCode, errMsg);
    });
    host->setStateCallback([this, extIdStr](HostResponsiveState newState) {
        std::lock_guard lock(mtx);
        if (auto it = extensions.find(extIdStr); it != extensions.end()) {
            it->second.hostState = newState;
        }
    });

    if (!host->start(errorOut)) {
        return nullptr;
    }

    const auto initRes = host->sendRequest("initialize", buildInitializeParams(manifest), UNRESPONSIVE_TIME_MS);
    if (!initRes.ok) {
        errorOut = "Extension initialize handshake failed: " + initRes.errorMessage;
        host->stop(300);
        return nullptr;
    }
    (void)host->sendNotification("initialized", srb::json::JsonValue::object());

    JsonRpcHostProcess* rawPtr = host.get();
    {
        std::lock_guard lock(mtx);
        activeHosts[manifest.id] = std::move(host);
        if (auto it = extensions.find(manifest.id); it != extensions.end()) {
            it->second.hostState = HostResponsiveState::Responsive;
            it->second.lastError.clear();
        }
    }
    return rawPtr;
}

bool SersifExtensionService::executeCommand(std::string_view extId, std::string_view localCommand,
                                            const srb::json::JsonValue& args, std::string* errorOut) {
    auto recOpt = findExtension(extId);
    if (!recOpt || !recOpt->enabled) {
        if (errorOut) {
            *errorOut = "Extension not found or disabled";
        }
        return false;
    }

    // Built-in host command action shortcut (e.g. toggling the compact shapes drawer)
    for (const auto& cmd: recOpt->manifest.contributes.commandPalette) {
        if (cmd.command == localCommand && cmd.action == "shapesDrawer") {
            ShapesDrawerToggleCallback drawerCb;
            {
                std::lock_guard lock(mtx);
                drawerCb = shapesDrawerToggleCb;
            }
            if (drawerCb) {
                drawerCb(extId);
                return true;
            }
            if (errorOut) {
                *errorOut = "No shapes drawer host registered";
            }
            return false;
        }
    }

    // Zero-code command shortcut: dispatch webviewEntry (3D overlay) or static SVG/PNG asset!
    if (recOpt->manifest.runtime.kind == RuntimeKind::ZeroCode) {
        std::string locale = "en";
        if (control && control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
            locale = control->getSettings()->getPreferredLocale();
        }
        for (const auto& sh: recOpt->manifest.contributes.shapesMenu) {
            if (sh.command == localCommand || sh.id == localCommand) {
                if (!sh.webviewEntry.empty()) {
                    return openShapeWebview(extId, sh, errorOut);
                }
                if (!sh.asset.empty()) {
                    return insertShapeAsset(extId, sh, errorOut);
                }
            }
        }
        for (const auto& cmd: recOpt->manifest.contributes.commandPalette) {
            if (cmd.command == localCommand && !cmd.webviewEntry.empty()) {
                double w = 460.0;
                double h = 380.0;
                std::string inspectorMode = cmd.inspectorMode;
                bool fillCanvas = cmd.fillCanvas;
                const auto& shapes = recOpt->manifest.contributes.shapesMenu;
                bool matchedShape = false;
                for (const auto& sh: shapes) {
                    if (sh.command == localCommand || sh.id == localCommand ||
                        (!sh.webviewEntry.empty() && sh.webviewEntry == cmd.webviewEntry)) {
                        if (sh.hasCustomDimensions) {
                            if (sh.defaultWidth > 4.0) w = sh.defaultWidth;
                            if (sh.defaultHeight > 4.0) h = sh.defaultHeight;
                        }
                        if (inspectorMode.empty()) {
                            inspectorMode = sh.inspectorMode;
                        }
                        if (!fillCanvas) {
                            fillCanvas = sh.fillCanvas;
                        }
                        matchedShape = true;
                        break;
                    }
                }
                if (!matchedShape && shapes.size() == 1) {
                    if (shapes[0].hasCustomDimensions) {
                        if (shapes[0].defaultWidth > 4.0) w = shapes[0].defaultWidth;
                        if (shapes[0].defaultHeight > 4.0) h = shapes[0].defaultHeight;
                    }
                    if (inspectorMode.empty()) {
                        inspectorMode = shapes[0].inspectorMode;
                    }
                    if (!fillCanvas) {
                        fillCanvas = shapes[0].fillCanvas;
                    }
                }
                return openWebviewEntry(extId, cmd.webviewEntry, cmd.title.resolve(locale), "floating3d", w, h,
                                        errorOut, inspectorMode, fillCanvas);
            }
        }
        if (errorOut) {
            *errorOut = "Zero-code command has no bound asset or webview handler";
        }
        return false;
    }

    std::string err;
    JsonRpcHostProcess* host = ensureHostActivated(extId, err);
    if (!host) {
        if (errorOut) {
            *errorOut = err;
        }
        return false;
    }

    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["commandId"] = std::string(localCommand);
    params["args"] = args;
    const auto res = host->sendRequest("command/execute", params, UNRESPONSIVE_TIME_MS);
    if (!res.ok) {
        if (errorOut) {
            *errorOut = res.errorMessage;
        }
        return false;
    }
    return true;
}

bool SersifExtensionService::executeCanonicalCommand(std::string_view canonicalCommandId,
                                                     const srb::json::JsonValue& args, std::string* errorOut) {
    // Format: ext.<publisher>.<name>.<localCommand>
    if (canonicalCommandId.rfind("ext.", 0) != 0) {
        if (errorOut) {
            *errorOut = "Invalid canonical command id";
        }
        return false;
    }
    const std::string_view rest = canonicalCommandId.substr(4);
    std::string matchedExtId;
    std::string matchedLocalCmd;
    {
        std::lock_guard lock(mtx);
        for (const auto& [id, rec]: extensions) {
            const std::string prefix = id + ".";
            if (rest.rfind(prefix, 0) == 0) {
                matchedExtId = id;
                matchedLocalCmd = std::string(rest.substr(prefix.size()));
                break;
            }
        }
    }
    if (matchedExtId.empty() || matchedLocalCmd.empty()) {
        if (errorOut) {
            *errorOut = "No installed extension matches command: " + std::string(canonicalCommandId);
        }
        return false;
    }
    return executeCommand(matchedExtId, matchedLocalCmd, args, errorOut);
}

bool SersifExtensionService::insertShapeAsset(std::string_view extId, const ShapeContribution& shape,
                                              std::string* errorOut) {
    auto recOpt = findExtension(extId);
    if (!recOpt || !recOpt->enabled) {
        if (errorOut) {
            *errorOut = "Extension not found or disabled";
        }
        return false;
    }
    const auto assetPath = resolveSafeExtensionAssetPath(recOpt->manifest.installDir, shape.asset);
    if (!assetPath) {
        if (errorOut) {
            *errorOut = "Unsafe or invalid shape asset path";
        }
        return false;
    }
    const auto bytes = readBinaryFileCapped(*assetPath, MAX_INSERT_ASSET_BYTES);
    if (!bytes) {
        if (errorOut) {
            *errorOut = "Failed to read shape asset file";
        }
        return false;
    }

    const std::string extLower = [&]() {
        std::string s = assetPath->extension().string();
        for (char& c: s) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    }();

    PageRef targetPage = control ? control->getCurrentPage() : nullptr;
    if (extLower == ".svg") {
        return insertSvgDataOnPage(targetPage, *bytes, -1.0, -1.0, shape.defaultWidth, shape.defaultHeight, true,
                                   errorOut);
    }
    return insertImageDataOnPage(targetPage, *bytes, -1.0, -1.0, shape.defaultWidth, shape.defaultHeight, true,
                                 errorOut);
}

void SersifExtensionService::setOverlayLaunchCallback(OverlayLaunchCallback cb) {
    std::lock_guard lock(mtx);
    overlayLaunchCb = std::move(cb);
}

void SersifExtensionService::setNotificationCallback(ExtensionNotificationCallback cb) {
    std::lock_guard lock(mtx);
    notificationCb = std::move(cb);
}

void SersifExtensionService::setShapesDrawerToggleCallback(ShapesDrawerToggleCallback cb) {
    std::lock_guard lock(mtx);
    shapesDrawerToggleCb = std::move(cb);
}

bool SersifExtensionService::openShapeWebview(std::string_view extId, const ShapeContribution& shape,
                                              std::string* errorOut) {
    if (shape.webviewEntry.empty()) {
        if (errorOut) {
            *errorOut = "Shape has no webviewEntry";
        }
        return false;
    }
    std::string locale = "en";
    if (control && control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
        locale = control->getSettings()->getPreferredLocale();
    }
    const double w = (shape.hasCustomDimensions && shape.defaultWidth > 4.0) ? shape.defaultWidth : 460.0;
    const double h = (shape.hasCustomDimensions && shape.defaultHeight > 4.0) ? shape.defaultHeight : 380.0;
    return openWebviewEntry(extId, shape.webviewEntry, shape.label.resolve(locale), "floating3d", w, h, errorOut,
                            shape.inspectorMode, shape.fillCanvas);
}

bool SersifExtensionService::openWebviewEntry(std::string_view extId, std::string_view entry, std::string_view title,
                                              std::string_view target, double width, double height,
                                              std::string* errorOut, std::string_view inspectorMode,
                                              bool fillCanvas) {
    auto recOpt = findExtension(extId);
    if (!recOpt || !recOpt->enabled) {
        if (errorOut) {
            *errorOut = "Extension not found or disabled";
        }
        return false;
    }
    if (!isSafeRelativeWebviewEntry(entry)) {
        if (errorOut) {
            *errorOut = "Unsafe or empty webview entry path";
        }
        return false;
    }

    OverlayLaunchCallback cb;
    {
        std::lock_guard lock(mtx);
        cb = overlayLaunchCb;
    }
    if (!cb) {
        if (errorOut) {
            *errorOut = "No 3D/WebView overlay host registered";
        }
        return false;
    }

    std::string resolvedTitle(title);
    if (resolvedTitle.empty()) {
        std::string locale = "en";
        if (control && control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
            locale = control->getSettings()->getPreferredLocale();
        }
        resolvedTitle = recOpt->manifest.displayName.resolve(locale);
    }

    WebviewLaunchRequest req;
    req.extensionId = recOpt->manifest.id;
    req.installDir = recOpt->manifest.installDir;
    req.title = std::move(resolvedTitle);
    req.entry = std::string(entry);
    req.target = target.empty() ? "floating3d" : std::string(target);
    req.inspectorMode = std::string(inspectorMode);
    req.fillCanvas = fillCanvas;
    req.networkAllowed = (recOpt->manifest.capabilities.network != "none");
    req.defaultWidth = width > 40.0 ? width : 460.0;
    req.defaultHeight = height > 40.0 ? height : 380.0;
    return cb(req, errorOut);
}

bool SersifExtensionService::insertImageDataOnPage(const PageRef& targetPage, std::string binaryData, double x,
                                                   double y, double width, double height, bool centerIfUnset,
                                                   std::string* errorOut, std::string extensionMetadata) {
    if (!control) {
        if (errorOut) {
            *errorOut = "Control unavailable";
        }
        return false;
    }
    if (!targetPage) {
        if (errorOut) {
            *errorOut = "No active page";
        }
        return false;
    }

    if (binaryData.empty()) {
        if (errorOut) {
            *errorOut = "Empty image data";
        }
        return false;
    }
    {
        srb::util::GObjectSPtr<GdkPixbufLoader> loader(gdk_pixbuf_loader_new(), srb::util::adopt);
        const bool wrote = gdk_pixbuf_loader_write(
                loader.get(), reinterpret_cast<const guchar*>(binaryData.data()), binaryData.size(), nullptr);
        gdk_pixbuf_loader_close(loader.get(), nullptr);
        if (!wrote || gdk_pixbuf_loader_get_format(loader.get()) == nullptr) {
            if (errorOut) {
                *errorOut = "Unsupported or invalid image data";
            }
            return false;
        }
    }

    auto img = std::make_unique<Image>();
    img->setImage(std::move(binaryData));
    if (!extensionMetadata.empty()) {
        if (extensionMetadata.size() > MAX_EXTENSION_METADATA_BYTES) {
            extensionMetadata.resize(MAX_EXTENSION_METADATA_BYTES);
        }
        if (g_utf8_validate(extensionMetadata.data(), static_cast<gssize>(extensionMetadata.size()), nullptr)) {
            img->setExtensionMetadata(std::move(extensionMetadata));
        }
    }
    if (auto renderErr = img->renderBuffer(); renderErr.has_value()) {
        if (errorOut) {
            *errorOut = *renderErr;
        }
        return false;
    }

    const double w = width > 4.0 ? width : std::min(240.0, targetPage->getWidth() * 0.45);
    const double h = height > 4.0 ? height : std::min(240.0, targetPage->getHeight() * 0.45);
    const double px = centerIfUnset ? std::max(16.0, (targetPage->getWidth() - w) * 0.5) : x;
    const double py = centerIfUnset ? std::max(16.0, (targetPage->getHeight() - h) * 0.5) : y;

    if (centerIfUnset) {
        ImageHandler::automaticScaling(*img, srb::util::Rectangle<double>(px, py, w, h), targetPage);
    } else {
        const auto [natW, natH] = img->getNaturalSize();
        if (natW > 0.0 && natH > 0.0) {
            img->setTransformation({w / natW, 0.0, 0.0, h / natH, {px, py}});
        } else {
            img->setTransformation({1.0, 0.0, 0.0, 1.0, {px, py}});
        }
    }

    Layer* layer = targetPage->getSelectedLayer();
    if (!layer) {
        if (errorOut) {
            *errorOut = "No active layer";
        }
        return false;
    }
    Image* rawPtr = img.get();
    if (control->getUndoRedoHandler()) {
        control->getUndoRedoHandler()->addUndoAction(std::make_unique<InsertUndoAction>(targetPage, layer, rawPtr));
    }
    if (Document* doc = control->getDocument()) {
        doc->lock();
        layer->addElement(std::move(img));
        doc->unlock();
    } else {
        layer->addElement(std::move(img));
    }
    targetPage->fireElementChanged(rawPtr);

    if (control->getBoardView() && control->getDocument() && targetPage == control->getCurrentPage()) {
        BoardView* bv = control->getBoardView();
        SrbPageView* view = bv->getViewFor(bv->getCurrentPage());
        if (view && view->getPage() == targetPage) {
            auto sel = SelectionFactory::createFromElementOnActiveLayer(control, targetPage, view, rawPtr);
            bv->setSelection(sel.release());
        }
    }
    return true;
}

bool SersifExtensionService::insertSvgDataOnPage(const PageRef& targetPage, std::string_view svgUtf8, double x, double y,
                                                 double width, double height, bool centerIfUnset,
                                                 std::string* errorOut) {
    auto pngBytes = rasterizeSvgToPng(svgUtf8, width, height);
    if (!pngBytes) {
        if (errorOut) {
            *errorOut = "Failed to render SVG via librsvg";
        }
        return false;
    }
    return insertImageDataOnPage(targetPage, std::move(*pngBytes), x, y, width, height, centerIfUnset, errorOut);
}

srb::json::JsonValue SersifExtensionService::dispatchBoardRpc(std::string_view extId, std::string_view method,
                                                              const srb::json::JsonValue& params, bool& handled,
                                                              int& errCode, std::string& errMsg) {
    handled = false;
    auto recOpt = findExtension(extId);
    if (!recOpt) {
        errCode = -32001;
        errMsg = "Unknown extension";
        return {};
    }

    if (method == "board/getContext") {
        handled = true;
        srb::json::JsonValue res = srb::json::JsonValue::object();
        if (control && control->getDocument()) {
            Document* doc = control->getDocument();
            doc->lock_shared();
            const size_t pageCount = doc->getPageCount();
            const size_t pageIdx = control->getCurrentPageNo();
            PageRef page = (pageIdx < pageCount) ? doc->getPage(pageIdx) : nullptr;
            res["pageCount"] = static_cast<int64_t>(pageCount);
            res["pageIndex"] = static_cast<int64_t>(pageIdx);
            res["pageWidth"] = page ? page->getWidth() : 0.0;
            res["pageHeight"] = page ? page->getHeight() : 0.0;
            res["layerId"] = page ? static_cast<int64_t>(page->getSelectedLayerId()) : 0;
            doc->unlock_shared();
        }
        return res;
    }

    if (method == "board/insertSvg" || method == "board/insertImage") {
        if (!control) {
            handled = false;
            errCode = -32005;
            errMsg = "Control unavailable";
            return {};
        }

        PageRef targetPage;
        if (params.contains("pageIndex")) {
            const auto* idxVal = params.find("pageIndex");
            if (!idxVal || !idxVal->isNumber()) {
                handled = false;
                errCode = -32602;
                errMsg = "Invalid params: pageIndex must be a non-negative integer";
                return {};
            }
            if (idxVal->isDouble()) {
                const double d = idxVal->asDouble();
                if (d < 0.0 || std::floor(d) != d) {
                    handled = false;
                    errCode = -32602;
                    errMsg = "Invalid params: pageIndex must be a non-negative integer";
                    return {};
                }
            }
            const int64_t rawIdx = idxVal->asInt(-1);
            Document* doc = control->getDocument();
            if (!doc) {
                handled = false;
                errCode = -32005;
                errMsg = "No active document";
                return {};
            }
            doc->lock_shared();
            const size_t pageCount = doc->getPageCount();
            if (rawIdx < 0 || static_cast<size_t>(rawIdx) >= pageCount) {
                doc->unlock_shared();
                handled = false;
                errCode = -32602;
                errMsg = "Invalid params: pageIndex out of range";
                return {};
            }
            targetPage = doc->getPage(static_cast<size_t>(rawIdx));
            doc->unlock_shared();
        } else {
            targetPage = control->getCurrentPage();
        }
        if (!targetPage) {
            handled = false;
            errCode = -32005;
            errMsg = "No active page";
            return {};
        }

        const bool hasX = params.contains("x") && params.find("x")->isNumber();
        const bool hasY = params.contains("y") && params.find("y")->isNumber();
        const bool center = (!hasX || !hasY);
        const double x = hasX ? params.getDouble("x", 0.0) : -1.0;
        const double y = hasY ? params.getDouble("y", 0.0) : -1.0;
        const double w = params.getDouble("width", 180.0);
        const double h = params.getDouble("height", 180.0);

        std::string payload;
        if (params.contains("filePath")) {
            const std::string fpStr = params.getString("filePath");
            const fs::path candidate =
                    fs::path(std::u8string(reinterpret_cast<const char8_t*>(fpStr.data()), fpStr.size()));
            const fs::path storageDir = getExtensionStorageDir(extId);
            if (!isPathStrictlyInside(candidate, recOpt->manifest.installDir) &&
                !isPathStrictlyInside(candidate, storageDir)) {
                handled = false;
                errCode = -32003;
                errMsg = "Access denied: filePath must stay within extensionPath or storagePath";
                return {};
            }
            auto fileBytes = readBinaryFileCapped(candidate, MAX_INSERT_ASSET_BYTES);
            if (!fileBytes) {
                handled = false;
                errCode = -32004;
                errMsg = "Failed to read filePath";
                return {};
            }
            payload = std::move(*fileBytes);
        } else if (method == "board/insertSvg" && params.contains("svgContent")) {
            payload = params.getString("svgContent");
        } else if (method == "board/insertImage" && params.contains("dataBase64")) {
            const std::string rawB64 = params.getString("dataBase64");
            std::string_view b64View(rawB64);
            if (startsWithAsciiI(b64View, "data:")) {
                const size_t comma = b64View.find(',');
                if (comma == std::string_view::npos) {
                    handled = false;
                    errCode = -32602;
                    errMsg = "Invalid params: dataBase64 must be an image/*;base64 data URI";
                    return {};
                }
                const std::string_view header = b64View.substr(0, comma);
                const std::string lowerHeader = toLowerAscii(header);
                if (!startsWithAsciiI(header, "data:image/") || header.size() <= 11 || header[11] == ';' ||
                    lowerHeader.find(";base64") == std::string::npos) {
                    handled = false;
                    errCode = -32602;
                    errMsg = "Invalid params: dataBase64 must be an image/*;base64 data URI";
                    return {};
                }
                b64View.remove_prefix(comma + 1);
            }
            auto decoded = srb::crypto::decodeBase64(b64View);
            if (!decoded || decoded->empty()) {
                handled = false;
                errCode = -32602;
                errMsg = "Invalid Base64 image data";
                return {};
            }
            payload.assign(reinterpret_cast<const char*>(decoded->data()), decoded->size());
        } else {
            handled = false;
            errCode = -32602;
            errMsg = "Missing svgContent/dataBase64 or filePath";
            return {};
        }

        std::string extensionMetadata;
        if (method == "board/insertImage" && params.contains("extensionMetadata")) {
            const auto* metaVal = params.find("extensionMetadata");
            if (!metaVal || (!metaVal->isString() && !metaVal->isNull())) {
                handled = false;
                errCode = -32602;
                errMsg = "Invalid params: extensionMetadata must be a string";
                return {};
            }
            if (metaVal->isString()) {
                extensionMetadata = metaVal->asString();
                if (extensionMetadata.size() > MAX_EXTENSION_METADATA_BYTES) {
                    handled = false;
                    errCode = -32602;
                    errMsg = "Invalid params: extensionMetadata exceeds 65536 bytes";
                    return {};
                }
                if (!extensionMetadata.empty() &&
                    !g_utf8_validate(extensionMetadata.data(), static_cast<gssize>(extensionMetadata.size()), nullptr)) {
                    handled = false;
                    errCode = -32602;
                    errMsg = "Invalid params: extensionMetadata must be valid UTF-8";
                    return {};
                }
            }
        }

        std::string insertErr;
        const bool ok = (method == "board/insertSvg")
                                ? insertSvgDataOnPage(targetPage, payload, x, y, w, h, center, &insertErr)
                                : insertImageDataOnPage(targetPage, std::move(payload), x, y, w, h, center, &insertErr,
                                                        std::move(extensionMetadata));
        if (!ok) {
            handled = false;
            errCode = -32005;
            errMsg = insertErr;
            return {};
        }
        handled = true;
        srb::json::JsonValue res = srb::json::JsonValue::object();
        res["inserted"] = true;
        return res;
    }

    if (method == "board/insertStrokes") {
        if (!control || !control->getCurrentPage()) {
            errCode = -32005;
            errMsg = "No active page";
            return {};
        }
        const auto* strokesArr = params.find("strokes");
        if (!strokesArr || !strokesArr->isArray() || strokesArr->asArray().empty()) {
            errCode = -32602;
            errMsg = "Missing strokes array";
            return {};
        }

        PageRef page = control->getCurrentPage();
        Layer* layer = page->getSelectedLayer();
        auto groupUndo = std::make_unique<GroupUndoAction>();
        size_t addedCount = 0;

        for (const auto& sObj: strokesArr->asArray()) {
            if (!sObj.isObject()) {
                continue;
            }
            const auto* ptsArr = sObj.find("points");
            if (!ptsArr || !ptsArr->isArray() || ptsArr->asArray().size() < 2) {
                continue;
            }
            auto stroke = std::make_unique<Stroke>();
            stroke->setToolType(sObj.getString("tool", "pen") == "highlighter" ? StrokeTool::HIGHLIGHTER
                                                                                : StrokeTool::PEN);
            stroke->setColor(parseHexColorOrDefault(sObj.getString("color", "#0189F9"), Color{0x0189F9U}));
            stroke->setWidth(std::clamp(sObj.getDouble("width", 2.0), 0.2, 60.0));
            for (const auto& ptObj: ptsArr->asArray()) {
                if (!ptObj.isObject()) {
                    continue;
                }
                const double px = ptObj.getDouble("x", 0.0);
                const double py = ptObj.getDouble("y", 0.0);
                const double pz = ptObj.getDouble("pressure", Point::NO_PRESSURE);
                stroke->addPoint(pz > 0.0 ? Point(px, py, pz) : Point(px, py));
            }
            if (stroke->getPointCount() >= 2) {
                Stroke* rawPtr = stroke.get();
                groupUndo->addAction(std::make_unique<InsertUndoAction>(page, layer, rawPtr));
                control->getDocument()->lock();
                layer->addElement(std::move(stroke));
                control->getDocument()->unlock();
                page->fireElementChanged(rawPtr);
                ++addedCount;
            }
        }
        if (addedCount > 0 && control->getUndoRedoHandler()) {
            control->getUndoRedoHandler()->addUndoAction(std::move(groupUndo));
        }
        handled = true;
        srb::json::JsonValue res = srb::json::JsonValue::object();
        res["insertedStrokes"] = static_cast<int64_t>(addedCount);
        return res;
    }

    if (method == "board/getSelection") {
        handled = true;
        srb::json::JsonValue res = srb::json::JsonValue::object();
        EditSelection* sel = (control && control->getBoardView()) ? control->getBoardView()->getSelection() : nullptr;
        res["hasSelection"] = (sel != nullptr);
        if (sel) {
            srb::json::JsonValue elems = srb::json::JsonValue::array();
            for (const Element* e: sel->getElementsView()) {
                srb::json::JsonValue eo = srb::json::JsonValue::object();
                eo["type"] = static_cast<int64_t>(e->getType());
                eo["locked"] = e->isLocked();
                if (e->getType() == ELEMENT_TEXT) {
                    eo["text"] = static_cast<const Text*>(e)->getText();
                }
                elems.pushBack(std::move(eo));
            }
            res["elements"] = std::move(elems);
        }
        return res;
    }

    if (method == "ui/openWebview") {
        const std::string entry = params.getString("entry");
        const std::string title = params.getString("title");
        const std::string target = params.getString("target", "floating3d");
        const double w = params.getDouble("width", 460.0);
        const double h = params.getDouble("height", 380.0);
        const bool fillCanvas = params.getBool("fillCanvas", false);
        std::string openErr;
        if (!openWebviewEntry(extId, entry, title, target, w, h, &openErr, {}, fillCanvas)) {
            handled = false;
            errCode = -32005;
            errMsg = openErr.empty() ? "Failed to open webview overlay" : openErr;
            return {};
        }
        handled = true;
        srb::json::JsonValue res = srb::json::JsonValue::object();
        res["opened"] = true;
        return res;
    }

    if (method == "ui/showNotification") {
        handled = true;
        const std::string msg = params.getString("message");
        g_message("[Extension %s] %s", std::string(extId).c_str(), msg.c_str());
        ExtensionNotificationCallback cb;
        {
            std::lock_guard lock(mtx);
            cb = notificationCb;
        }
        if (cb) {
            cb(extId, msg);
        }
        return srb::json::JsonValue::object();
    }

    errCode = -32601;
    errMsg = "Unsupported RPC method: " + std::string(method);
    return {};
}

srb::json::JsonValue SersifExtensionService::getExtensionSetting(std::string_view extId, std::string_view key,
                                                                 const srb::json::JsonValue& defaultVal) const {
    std::lock_guard lock(mtx);
    const std::string fullKey = std::string(extId) + "." + std::string(key);
    if (auto it = extensionSettings.find(fullKey); it != extensionSettings.end()) {
        return it->second;
    }
    return defaultVal;
}

void SersifExtensionService::setExtensionSetting(std::string_view extId, std::string_view key,
                                                 const srb::json::JsonValue& val) {
    {
        std::lock_guard lock(mtx);
        extensionSettings[std::string(extId) + "." + std::string(key)] = val;
        saveStateFile();
    }
    // Notify active host if running
    std::lock_guard lock(mtx);
    if (auto it = activeHosts.find(extId); it != activeHosts.end() && it->second && it->second->isRunning()) {
        srb::json::JsonValue params = srb::json::JsonValue::object();
        srb::json::JsonValue values = srb::json::JsonValue::object();
        values[std::string(key)] = val;
        params["values"] = std::move(values);
        (void)it->second->sendNotification("settings/didChange", params);
    }
}

SersifExtensionService::ListenerId SersifExtensionService::addChangeListener(ExtensionChangeListener listener) {
    ListenerId id = 0;
    {
        std::lock_guard lock(mtx);
        id = nextListenerId++;
        listeners.push_back({id, std::move(listener)});
    }
    return id;
}

void SersifExtensionService::removeChangeListener(ListenerId id) {
    if (id == 0) {
        return;
    }
    std::lock_guard lock(mtx);
    listeners.erase(
            std::remove_if(listeners.begin(), listeners.end(), [id](const ListenerEntry& e) { return e.id == id; }),
            listeners.end());
}

void SersifExtensionService::notifyListeners() {
    std::vector<ExtensionChangeListener> copy;
    {
        std::lock_guard lock(mtx);
        copy.reserve(listeners.size());
        for (const auto& entry: listeners) {
            if (entry.cb) {
                copy.push_back(entry.cb);
            }
        }
    }
    for (const auto& cb: copy) {
        cb();
    }
}

void SersifExtensionService::notifyThemeChanged(std::string_view themeId, bool isLight) {
    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["id"] = std::string(themeId);
    params["isLight"] = isLight;
    std::lock_guard lock(mtx);
    for (auto& [id, host]: activeHosts) {
        if (host && host->isRunning()) {
            (void)host->sendNotification("theme/changed", params);
        }
    }
}

void SersifExtensionService::notifyLocaleChanged(std::string_view locale, std::string_view direction) {
    srb::json::JsonValue params = srb::json::JsonValue::object();
    params["locale"] = std::string(locale);
    params["direction"] = std::string(direction);
    std::lock_guard lock(mtx);
    for (auto& [id, host]: activeHosts) {
        if (host && host->isRunning()) {
            (void)host->sendNotification("locale/changed", params);
        }
    }
}

}  // namespace srb::ext

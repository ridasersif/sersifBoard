#include "LocalAssetResolver.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "util/ZipArchiveExtractor.h"

namespace srb::webview {

namespace {

constexpr uint64_t MAX_LOCAL_ASSET_BYTES = 64ULL * 1024ULL * 1024ULL;

constexpr std::string_view OFFLINE_CSP =
        "default-src 'none'; "
        "script-src 'self' 'unsafe-inline' 'wasm-unsafe-eval' sersif-ext:; "
        "style-src 'self' 'unsafe-inline' sersif-ext:; "
        "img-src 'self' data: blob: sersif-ext:; "
        "font-src 'self' data: sersif-ext:; "
        "worker-src 'self' blob: sersif-ext:; "
        "connect-src 'self' data: blob: sersif-ext:; "
        "object-src 'none'; base-uri 'none'; form-action 'none';";

bool iequals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c: s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

int hexVal(char c) noexcept {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

std::optional<std::string> percentDecodeSafe(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '%') {
            if (i + 2 >= s.size()) {
                return std::nullopt;
            }
            const int hi = hexVal(s[i + 1]);
            const int lo = hexVal(s[i + 2]);
            if (hi < 0 || lo < 0) {
                return std::nullopt;
            }
            const char decoded = static_cast<char>((hi << 4) | lo);
            if (decoded == '\0') {
                return std::nullopt;
            }
            out.push_back(decoded);
            i += 2;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string_view stripQueryAndFragment(std::string_view s) noexcept {
    const size_t q = s.find('?');
    const size_t h = s.find('#');
    const size_t cut = std::min(q, h);
    return (cut == std::string_view::npos) ? s : s.substr(0, cut);
}

bool isPathPrefix(const fs::path& root, const fs::path& target) {
    if (root.empty()) {
        return false;
    }
    auto rIt = root.begin();
    auto tIt = target.begin();
    for (; rIt != root.end(); ++rIt, ++tIt) {
        if (tIt == target.end() || *rIt != *tIt) {
            return false;
        }
    }
    return true;
}

bool isReparsePointWin32(const fs::path& p) {
#ifdef _WIN32
    const DWORD attrs = GetFileAttributesW(p.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    (void)p;
    return false;
#endif
}

bool hasSymlinkComponentUnderRoot(const fs::path& root, const fs::path& rel) {
    std::error_code ec;
    const auto rootStatus = fs::symlink_status(root, ec);
    if (ec || fs::is_symlink(rootStatus)) {
        return true;
    }
    fs::path cur = root;
    for (const auto& part: rel) {
        if (part.empty() || part == ".") {
            continue;
        }
        cur /= part;
        const auto st = fs::symlink_status(cur, ec);
        if (!ec && fs::is_symlink(st)) {
            return true;
        }
        if (isReparsePointWin32(cur)) {
            return true;
        }
    }
    return false;
}

AssetResponse makeErrorResponse(int code, std::string_view reason, std::string_view msg = {}) {
    AssetResponse r;
    r.statusCode = code;
    r.statusReason = std::string(reason);
    r.contentType = "text/plain; charset=utf-8";
    r.acceptRanges.clear();
    r.body = std::string(msg.empty() ? reason : msg);
    return r;
}

std::string_view trimView(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

}  // namespace

std::string AssetResponse::formatHttpHeaders() const {
    std::string hdrs;
    hdrs.reserve(512);
    hdrs += "Content-Type: ";
    hdrs += contentType;
    hdrs += "\r\n";
    if (!accessControlAllowOrigin.empty()) {
        hdrs += "Access-Control-Allow-Origin: ";
        hdrs += accessControlAllowOrigin;
        hdrs += "\r\n";
    }
    if (!acceptRanges.empty()) {
        hdrs += "Accept-Ranges: ";
        hdrs += acceptRanges;
        hdrs += "\r\n";
    }
    if (!contentRange.empty()) {
        hdrs += "Content-Range: ";
        hdrs += contentRange;
        hdrs += "\r\n";
    }
    if (!contentSecurityPolicy.empty()) {
        hdrs += "Content-Security-Policy: ";
        hdrs += contentSecurityPolicy;
        hdrs += "\r\n";
    }
    hdrs += "X-Content-Type-Options: nosniff\r\n";
    hdrs += "Cache-Control: no-store\r\n";
    return hdrs;
}

LocalAssetResolver::LocalAssetResolver(std::string extId, fs::path dir, std::vector<fs::path> localResourceRoots,
                                       bool netAllowed):
        extensionId(std::move(extId)), installDir(std::move(dir)), networkAllowed(netAllowed) {
    std::error_code ec;
    if (!installDir.empty()) {
        canonInstallDir = fs::weakly_canonical(installDir, ec);
        if (ec) {
            canonInstallDir.clear();
        }
    }
    if (!canonInstallDir.empty()) {
        for (const auto& root: localResourceRoots) {
            if (root.empty()) {
                continue;
            }
            const fs::path candidate = root.is_absolute() ? root : (canonInstallDir / root);
            const fs::path relRoot = candidate.lexically_relative(canonInstallDir);
            if (!relRoot.empty() && relRoot != "." && hasSymlinkComponentUnderRoot(canonInstallDir, relRoot)) {
                continue;
            }
            const fs::path canon = fs::weakly_canonical(candidate, ec);
            if (!ec && isPathPrefix(canonInstallDir, canon) && !isReparsePointWin32(canon)) {
                canonAllowedRoots.push_back(canon);
            }
        }
        if (canonAllowedRoots.empty() && localResourceRoots.empty()) {
            canonAllowedRoots.push_back(canonInstallDir);
        }
    }
}

std::optional<std::pair<std::string, std::string>> LocalAssetResolver::parseSersifExtUri(std::string_view uri) {
    constexpr std::string_view SCHEME = "sersif-ext://";
    if (uri.size() < SCHEME.size() || !iequals(uri.substr(0, SCHEME.size()), SCHEME)) {
        return std::nullopt;
    }
    std::string_view rest = stripQueryAndFragment(uri.substr(SCHEME.size()));
    const size_t slash = rest.find('/');
    std::string_view host = (slash == std::string_view::npos) ? rest : rest.substr(0, slash);
    std::string_view rel = (slash == std::string_view::npos) ? std::string_view{} : rest.substr(slash + 1);
    while (!rel.empty() && rel.front() == '/') {
        rel.remove_prefix(1);
    }
    if (host.empty()) {
        return std::nullopt;
    }
    if (rel.empty()) {
        rel = "index.html";
    }
    return std::make_pair(toLowerAscii(host), std::string(rel));
}

std::string LocalAssetResolver::mimeTypeForPath(std::string_view pathOrExt) {
    std::string_view clean = stripQueryAndFragment(pathOrExt);
    const size_t slash = clean.find_last_of("/\\");
    if (slash != std::string_view::npos) {
        clean.remove_prefix(slash + 1);
    }
    const size_t dot = clean.rfind('.');
    if (dot == std::string_view::npos) {
        return "application/octet-stream";
    }
    const std::string ext = toLowerAscii(clean.substr(dot));
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "application/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".md") return "text/markdown; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".webp") return "image/webp";
    if (ext == ".wasm") return "application/wasm";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".woff") return "font/woff";
    if (ext == ".ttf") return "font/ttf";
    if (ext == ".glb") return "model/gltf-binary";
    if (ext == ".gltf") return "model/gltf+json";
    if (ext == ".obj") return "text/plain; charset=utf-8";
    if (ext == ".stl") return "model/stl";
    return "application/octet-stream";
}

AssetResponse LocalAssetResolver::resolveUri(std::string_view uri, std::string_view rangeHeader) const {
    const auto parsed = parseSersifExtUri(uri);
    if (!parsed) {
        return makeErrorResponse(403, "Forbidden", "Invalid sersif-ext URI");
    }
    if (!iequals(parsed->first, extensionId)) {
        return makeErrorResponse(403, "Forbidden", "Extension origin mismatch");
    }
    return resolveRelativePath(parsed->second, rangeHeader);
}

AssetResponse LocalAssetResolver::resolveRelativePath(std::string_view relPath, std::string_view rangeHeader) const {
    if (canonInstallDir.empty() || canonAllowedRoots.empty()) {
        return makeErrorResponse(403, "Forbidden", "Extension root unavailable");
    }

    // 1. Strip ?query and #fragment BEFORE decoding or canonicalizing
    const std::string_view stripped = stripQueryAndFragment(relPath);
    if (stripped.empty()) {
        return makeErrorResponse(404, "Not Found");
    }

    auto decodedOpt = percentDecodeSafe(stripped);
    if (!decodedOpt) {
        return makeErrorResponse(403, "Forbidden", "Invalid percent-encoding");
    }
    std::string normalized = std::move(*decodedOpt);
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    while (!normalized.empty() && normalized.front() == '/') {
        normalized.erase(normalized.begin());
    }

    // 2. Reject path traversal, Windows drive colons, control chars
    if (!srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath(normalized)) {
        return makeErrorResponse(403, "Forbidden", "Unsafe relative asset path");
    }

    const fs::path relFs =
            fs::path(std::u8string(reinterpret_cast<const char8_t*>(normalized.data()), normalized.size()));

    // 3. Reject symlinks anywhere along the path
    if (hasSymlinkComponentUnderRoot(canonInstallDir, relFs)) {
        return makeErrorResponse(403, "Forbidden", "Symlink access denied");
    }

    // 4. Canonicalize and enforce containment inside installDir + localResourceRoots
    std::error_code ec;
    const fs::path target = fs::weakly_canonical(canonInstallDir / relFs, ec);
    if (ec || !isPathPrefix(canonInstallDir, target)) {
        return makeErrorResponse(403, "Forbidden", "Path escapes extension directory");
    }

    bool inAllowedRoot = false;
    for (const auto& root: canonAllowedRoots) {
        if (isPathPrefix(root, target)) {
            inAllowedRoot = true;
            break;
        }
    }
    if (!inAllowedRoot) {
        return makeErrorResponse(403, "Forbidden", "Path outside localResourceRoots");
    }

    // 5. Existence & regular file check
    if (isReparsePointWin32(target)) {
        return makeErrorResponse(403, "Forbidden", "Reparse point access denied");
    }
    const auto st = fs::symlink_status(target, ec);
    if (ec || !fs::exists(st) || fs::is_symlink(st) || !fs::is_regular_file(st)) {
        return makeErrorResponse(404, "Not Found");
    }

    const uint64_t totalSize = fs::file_size(target, ec);
    if (ec || totalSize > MAX_LOCAL_ASSET_BYTES) {
        return makeErrorResponse(403, "Forbidden", "Asset exceeds maximum size limit");
    }

    std::ifstream ifs(target, std::ios::binary);
    if (!ifs.is_open()) {
        return makeErrorResponse(404, "Not Found");
    }

    AssetResponse resp;
    resp.contentType = mimeTypeForPath(normalized);
    resp.accessControlAllowOrigin = "*";
    resp.acceptRanges = "bytes";
    if (!networkAllowed) {
        resp.contentSecurityPolicy = std::string(OFFLINE_CSP);
    }

    // 6. Optional HTTP Range: bytes=start-end
    const std::string_view trimmedRange = trimView(rangeHeader);
    if (!trimmedRange.empty() && trimmedRange.rfind("bytes=", 0) == 0 &&
        trimmedRange.find(',') == std::string_view::npos) {
        if (totalSize == 0) {
            AssetResponse r416 = makeErrorResponse(416, "Range Not Satisfiable");
            r416.contentRange = "bytes */0";
            r416.body.clear();
            return r416;
        }
        std::string_view spec = trimView(trimmedRange.substr(6));
        const size_t dash = spec.find('-');
        if (dash != std::string_view::npos) {
            const std::string_view left = trimView(spec.substr(0, dash));
            const std::string_view right = trimView(spec.substr(dash + 1));

            uint64_t start = 0;
            uint64_t end = totalSize - 1;
            bool valid = true;

            if (left.empty() && !right.empty()) {
                uint64_t suffix = 0;
                const auto [ptr, res] = std::from_chars(right.data(), right.data() + right.size(), suffix);
                if (res != std::errc{} || ptr != right.data() + right.size() || suffix == 0) {
                    valid = false;
                } else {
                    start = (suffix >= totalSize) ? 0 : (totalSize - suffix);
                    end = totalSize - 1;
                }
            } else if (!left.empty()) {
                const auto [ptr1, res1] = std::from_chars(left.data(), left.data() + left.size(), start);
                if (res1 != std::errc{} || ptr1 != left.data() + left.size() || start >= totalSize) {
                    valid = false;
                } else if (!right.empty()) {
                    const auto [ptr2, res2] = std::from_chars(right.data(), right.data() + right.size(), end);
                    if (res2 != std::errc{} || ptr2 != right.data() + right.size()) {
                        valid = false;
                    } else {
                        end = std::min(end, totalSize - 1);
                    }
                }
            } else {
                valid = false;
            }

            if (!valid || start > end) {
                AssetResponse r416 = makeErrorResponse(416, "Range Not Satisfiable");
                r416.contentRange = "bytes */" + std::to_string(totalSize);
                r416.body.clear();
                return r416;
            }

            const uint64_t len = end - start + 1;
            resp.body.resize(static_cast<size_t>(len));
            ifs.seekg(static_cast<std::streamoff>(start), std::ios::beg);
            ifs.read(resp.body.data(), static_cast<std::streamsize>(len));
            if (!ifs.good() && !ifs.eof()) {
                return makeErrorResponse(404, "Not Found");
            }
            resp.statusCode = 206;
            resp.statusReason = "Partial Content";
            resp.contentRange =
                    "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" + std::to_string(totalSize);
            return resp;
        }
    }

    resp.body.resize(static_cast<size_t>(totalSize));
    if (totalSize > 0) {
        ifs.read(resp.body.data(), static_cast<std::streamsize>(totalSize));
        if (!ifs.good() && !ifs.eof()) {
            return makeErrorResponse(404, "Not Found");
        }
    }
    resp.statusCode = 200;
    resp.statusReason = "OK";
    return resp;
}

}  // namespace srb::webview

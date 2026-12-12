#include "MarketplaceClient.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

#include "util/CryptoVerify.h"
#include "util/HttpClient.h"
#include "util/JsonValue.h"
#include "util/PathUtil.h"

namespace srb::ext {

namespace {

std::optional<std::string> readTextFileSmall(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        return std::nullopt;
    }
    ifs.seekg(0, std::ios::end);
    const auto sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    std::string out;
    if (sz > 0) {
        out.resize(static_cast<size_t>(sz));
        ifs.read(out.data(), sz);
        out.resize(static_cast<size_t>(ifs.gcount()));
    } else {
        char buf[4096];
        while (ifs.good()) {
            ifs.read(buf, sizeof(buf));
            if (ifs.gcount() > 0) {
                out.append(buf, static_cast<size_t>(ifs.gcount()));
            }
        }
    }
    return out;
}

std::string_view trimAsciiWs(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool startsWithAsciiCI(std::string_view s, std::string_view prefix) noexcept {
    if (s.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool endsWithAsciiCI(std::string_view s, std::string_view suffix) noexcept {
    if (s.size() < suffix.size()) {
        return false;
    }
    const size_t off = s.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

fs::path pathFromUtf8(std::string_view sv) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(sv.data()), sv.size()));
}

std::string normalizeSourceKey(std::string_view raw) {
    std::string out(trimAsciiWs(raw));
    for (char& c: out) {
        if (c == '\\') {
            c = '/';
        }
    }
    while (out.size() > 1 && out.back() == '/') {
        if (out == "file:///" || out == "https://" || out == "http://") {
            break;
        }
        out.pop_back();
    }
    if (const size_t schemePos = out.find("://"); schemePos != std::string::npos) {
        for (size_t i = 0; i < schemePos; ++i) {
            out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
        }
        if (out.rfind("file:///", 0) == 0 && out.size() >= 10 &&
            std::isalpha(static_cast<unsigned char>(out[8])) != 0 && out[9] == ':') {
            out[8] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[8])));
        }
    }
#ifdef _WIN32
    if (out.rfind("file://", 0) == 0 || out.find("://") == std::string::npos) {
        for (char& c: out) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
#endif
    return out;
}

std::string encodeRelativeSpaces(std::string_view rel) {
    std::string out;
    out.reserve(rel.size());
    for (unsigned char c: rel) {
        if (c == ' ') {
            out += "%20";
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

std::string resolveRelativeUrl(std::string_view urlOrRel, std::string_view baseUrl) {
    const std::string_view trimmed = trimAsciiWs(urlOrRel);
    if (trimmed.empty()) {
        return {};
    }
    if (startsWithAsciiCI(trimmed, "https://") || startsWithAsciiCI(trimmed, "http://") ||
        startsWithAsciiCI(trimmed, "file://") || startsWithAsciiCI(trimmed, "data:")) {
        return std::string(trimmed);
    }
    if (srb::net::isLocalPathOrFileUrl(trimmed)) {
        return srb::net::localPathToFileUrl(pathFromUtf8(trimmed));
    }
    if (baseUrl.empty()) {
        return std::string(trimmed);
    }

    std::string_view rel = trimmed;
    while (rel.rfind("./", 0) == 0 || rel.rfind(".\\", 0) == 0) {
        rel.remove_prefix(2);
    }
    if (rel == ".") {
        return std::string(baseUrl);
    }

    std::string baseClean(trimAsciiWs(baseUrl));
    while (baseClean.size() > 1 && baseClean.back() == '/') {
        if (baseClean == "file:///") {
            break;
        }
        baseClean.pop_back();
    }

    if (!rel.empty() && rel.front() == '/') {
        if (startsWithAsciiCI(baseClean, "http://") || startsWithAsciiCI(baseClean, "https://")) {
            const size_t schemeEnd = baseClean.find("://");
            const size_t hostSlash = baseClean.find('/', schemeEnd + 3);
            const std::string origin =
                    (hostSlash == std::string::npos) ? baseClean : baseClean.substr(0, hostSlash);
            return origin + std::string(rel);
        }
        rel.remove_prefix(1);
    }

    std::string relClean(rel);
    for (char& c: relClean) {
        if (c == '\\') {
            c = '/';
        }
    }
    if (startsWithAsciiCI(baseClean, "file://")) {
        relClean = encodeRelativeSpaces(relClean);
    }
    if (!baseClean.empty() && baseClean.back() == '/') {
        return baseClean + relClean;
    }
    return baseClean + "/" + relClean;
}

std::vector<std::string> jsonToStrings(const srb::json::JsonValue* v) {
    std::vector<std::string> out;
    if (!v || !v->isArray()) {
        return out;
    }
    for (const auto& item: v->asArray()) {
        if (item.isString()) {
            out.push_back(item.asString());
        }
    }
    return out;
}

}  // namespace

std::optional<PlatformPackageSpec> MarketplaceExtensionEntry::resolvePlatformPackage(
        std::string_view hostPlatform) const {
    if (auto it = platforms.find(hostPlatform); it != platforms.end()) {
        return it->second;
    }
    if (auto it = platforms.find("universal"); it != platforms.end()) {
        return it->second;
    }
    return std::nullopt;
}

MarketplaceClient::MarketplaceClient(fs::path dir): cacheDir(std::move(dir)) {
    if (this->cacheDir.empty()) {
        this->cacheDir = Util::getConfigSubfolder("extensions");
    }
    std::error_code ec;
    fs::create_directories(this->cacheDir, ec);
}

void MarketplaceClient::setPinnedRootPublicKeyBase64(std::string keyId, std::string pubKeyBase64) {
    TrustedKeyInfo info;
    info.keyId = std::move(keyId);
    info.publicKeyBase64 = std::move(pubKeyBase64);
    info.role = "root";
    info.status = "active";
    trustedKeys[info.keyId] = std::move(info);
}

void MarketplaceClient::registerTrustedKey(TrustedKeyInfo key) { trustedKeys[key.keyId] = std::move(key); }

std::optional<TrustedKeyInfo> MarketplaceClient::findTrustedKey(std::string_view keyId) const {
    if (auto it = trustedKeys.find(keyId); it != trustedKeys.end()) {
        return it->second;
    }
    return std::nullopt;
}

CatalogLocation MarketplaceClient::resolveCatalogLocation(std::string_view source) {
    std::string_view trimmed = trimAsciiWs(source);
    if (trimmed.empty()) {
        trimmed = DEFAULT_MARKETPLACE_CATALOG_URL;
    }

    CatalogLocation loc;
    loc.isLocal = srb::net::isLocalPathOrFileUrl(trimmed);

    if (startsWithAsciiCI(trimmed, "file://")) {
        const size_t qPos = trimmed.find_first_of("?#");
        std::string_view pathPart = (qPos == std::string_view::npos) ? trimmed : trimmed.substr(0, qPos);
        const std::string_view queryFrag = (qPos == std::string_view::npos) ? std::string_view{} : trimmed.substr(qPos);
        while (pathPart.size() > 8 && pathPart.back() == '/') {
            pathPart.remove_suffix(1);
        }
        if (endsWithAsciiCI(pathPart, ".json")) {
            loc.catalogUrl = std::string(trimmed);
            const size_t lastSlash = pathPart.rfind('/');
            if (lastSlash != std::string_view::npos && lastSlash >= 7) {
                loc.baseUrl = (lastSlash == 7) ? "file:///" : std::string(pathPart.substr(0, lastSlash));
            }
        } else {
            loc.baseUrl = std::string(pathPart);
            loc.catalogUrl = loc.baseUrl + "/catalog.json" + std::string(queryFrag);
        }
        loc.sourceKey = normalizeSourceKey(loc.baseUrl);
        return loc;
    }

    if (loc.isLocal) {
        const fs::path rawPath = pathFromUtf8(trimmed);
        std::error_code ec;
        const bool isDir = fs::is_directory(rawPath, ec);
        if (!isDir && endsWithAsciiCI(trimmed, ".json")) {
            const fs::path catPath = rawPath.lexically_normal();
            const fs::path baseDir = catPath.parent_path();
            loc.catalogUrl = srb::net::localPathToFileUrl(catPath);
            loc.baseUrl = baseDir.empty() ? std::string{} : srb::net::localPathToFileUrl(baseDir);
        } else {
            fs::path baseDir = rawPath.lexically_normal();
            if (baseDir.filename() == ".") {
                baseDir = baseDir.parent_path();
            }
            const fs::path catPath = baseDir / "catalog.json";
            loc.baseUrl = srb::net::localPathToFileUrl(baseDir);
            loc.catalogUrl = srb::net::localPathToFileUrl(catPath);
        }
        loc.sourceKey = normalizeSourceKey(loc.baseUrl);
        return loc;
    }

    // Remote HTTP/HTTPS URL
    const size_t qPos = trimmed.find_first_of("?#");
    std::string_view pathPart = (qPos == std::string_view::npos) ? trimmed : trimmed.substr(0, qPos);
    const std::string_view queryFrag = (qPos == std::string_view::npos) ? std::string_view{} : trimmed.substr(qPos);
    while (pathPart.size() > 8 && pathPart.back() == '/') {
        pathPart.remove_suffix(1);
    }
    if (endsWithAsciiCI(pathPart, ".json")) {
        loc.catalogUrl = std::string(trimmed);
        const size_t schemeEnd = pathPart.find("://");
        const size_t lastSlash = pathPart.rfind('/');
        if (schemeEnd != std::string_view::npos && lastSlash != std::string_view::npos && lastSlash > schemeEnd + 2) {
            loc.baseUrl = std::string(pathPart.substr(0, lastSlash));
        } else {
            loc.baseUrl = std::string(pathPart);
        }
    } else {
        loc.baseUrl = std::string(pathPart);
        loc.catalogUrl = loc.baseUrl + "/catalog.json" + std::string(queryFrag);
    }
    loc.sourceKey = normalizeSourceKey(loc.baseUrl);
    return loc;
}

std::optional<MarketplaceCatalog> MarketplaceClient::parseCatalogJson(std::string_view jsonText,
                                                                      std::string* errorOut,
                                                                      std::string_view baseUrl) {
    const auto parsed = srb::json::parse(jsonText);
    if (!parsed.ok() || !parsed.value->isObject()) {
        if (errorOut) {
            *errorOut = parsed.ok() ? "catalog.json must be a JSON object" : parsed.error;
        }
        return std::nullopt;
    }
    const auto& root = *parsed.value;
    MarketplaceCatalog cat;
    cat.schemaVersion = static_cast<int>(root.getInt("schemaVersion", 1));
    if (cat.schemaVersion != 1) {
        if (errorOut) {
            *errorOut = "Unsupported catalog schemaVersion";
        }
        return std::nullopt;
    }
    const int64_t rev = root.getInt("catalogRevision", 0);
    cat.catalogRevision = rev > 0 ? static_cast<uint64_t>(rev) : 0ULL;
    cat.generatedAt = root.getString("generatedAt");
    cat.marketplaceUrl = root.getString("marketplaceUrl");
    if (!baseUrl.empty() && !cat.marketplaceUrl.empty()) {
        cat.marketplaceUrl = resolveRelativeUrl(cat.marketplaceUrl, baseUrl);
    }

    if (const auto* exts = root.find("extensions"); exts && exts->isArray()) {
        for (const auto& item: exts->asArray()) {
            if (!item.isObject()) {
                continue;
            }
            MarketplaceExtensionEntry e;
            e.id = item.getString("id");
            if (!isValidExtensionId(e.id)) {
                continue;
            }
            const size_t dot = e.id.find('.');
            e.publisher = item.getString("publisher", e.id.substr(0, dot));
            e.name = item.getString("name", e.id.substr(dot + 1));
            e.verified = item.getBool("verified", false);
            e.verifiedPublisher = item.getBool("verifiedPublisher", e.verified);
            e.verified = e.verified || e.verifiedPublisher;
            e.rating = std::max(0.0, item.getDouble("rating", 0.0));
            e.ratingCount = std::max<int64_t>(0, item.getInt("ratingCount", 0));
            e.downloads = std::max<int64_t>(0, item.getInt("downloads", 0));
            e.displayName = LocalizedText::fromJson(item.find("displayName"), e.name);
            e.summary = LocalizedText::fromJson(item.find("summary"));
            e.version = item.getString("version");
            e.minSersifVersion = item.getString("minSersifVersion", "1.0.0");
            e.categories = jsonToStrings(item.find("categories"));
            e.keywords = jsonToStrings(item.find("keywords"));
            e.license = item.getString("license", "UNKNOWN");
            e.attribution = item.getString("attribution");
            e.noticeUrl = resolveRelativeUrl(item.getString("noticeUrl"), baseUrl);
            e.sourceUrl = resolveRelativeUrl(item.getString("sourceUrl"), baseUrl);
            e.iconUrl = resolveRelativeUrl(item.getString("iconUrl"), baseUrl);
            e.readmeUrl = resolveRelativeUrl(item.getString("readmeUrl"), baseUrl);
            e.changelogUrl = resolveRelativeUrl(item.getString("changelogUrl"), baseUrl);
            e.repository = item.getString("repository");
            e.publishedAt = item.getString("publishedAt");
            e.updatedAt = item.getString("updatedAt");
            e.runtimeKind = item.getString("runtimeKind", "zero-code");

            if (const auto* plats = item.find("platforms"); plats && plats->isObject()) {
                for (const auto& [platName, pObj]: plats->asObject()) {
                    if (!pObj.isObject()) {
                        continue;
                    }
                    PlatformPackageSpec pkg;
                    pkg.targetPlatform = platName;
                    pkg.downloadUrl = resolveRelativeUrl(pObj.getString("downloadUrl"), baseUrl);
                    pkg.sizeBytes = static_cast<uint64_t>(std::max<int64_t>(0, pObj.getInt("sizeBytes", 0)));
                    pkg.unpackedSizeBytes =
                            static_cast<uint64_t>(std::max<int64_t>(0, pObj.getInt("unpackedSizeBytes", 0)));
                    pkg.sha256 = pObj.getString("sha256");
                    pkg.ed25519Sig = pObj.getString("ed25519Sig");
                    pkg.keyId = pObj.getString("keyId");
                    if (!pkg.downloadUrl.empty()) {
                        e.platforms[platName] = std::move(pkg);
                    }
                }
            }
            cat.extensions.push_back(std::move(e));
        }
    }
    return cat;
}

std::vector<TrustedKeyInfo> MarketplaceClient::parseKeysJson(std::string_view jsonText) {
    std::vector<TrustedKeyInfo> out;
    const auto parsed = srb::json::parse(jsonText);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return out;
    }
    const auto* keys = parsed.value->find("keys");
    if (!keys || !keys->isArray()) {
        return out;
    }
    for (const auto& item: keys->asArray()) {
        if (!item.isObject()) {
            continue;
        }
        TrustedKeyInfo k;
        k.keyId = item.getString("keyId");
        k.publicKeyBase64 = item.getString("publicKeyBase64");
        k.role = item.getString("role", "publisher");
        k.status = item.getString("status", "active");
        k.revocationPolicy = item.getString("revocationPolicy", "warn");
        if (!k.keyId.empty() && !k.publicKeyBase64.empty()) {
            out.push_back(std::move(k));
        }
    }
    return out;
}

uint64_t MarketplaceClient::loadAntiRollbackRevision(std::string_view sourceKey) const {
    const auto txt = readTextFileSmall(cacheDir / "marketplace-state.json");
    if (!txt) {
        return 0;
    }
    const auto parsed = srb::json::parse(*txt);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return 0;
    }
    if (!sourceKey.empty()) {
        if (const auto* revs = parsed.value->find("revisions"); revs && revs->isObject()) {
            const int64_t rev = revs->getInt(sourceKey, 0);
            return rev > 0 ? static_cast<uint64_t>(rev) : 0ULL;
        }
        const std::string lastKey = parsed.value->getString("lastSourceKey");
        const bool legacyHttpsMatch = lastKey.empty() && startsWithAsciiCI(sourceKey, "https://");
        const bool sameKeyMatch = (!lastKey.empty() && normalizeSourceKey(lastKey) == normalizeSourceKey(sourceKey));
        if (!legacyHttpsMatch && !sameKeyMatch) {
            return 0;
        }
    }
    const int64_t rev = parsed.value->getInt("lastCatalogRevision", 0);
    return rev > 0 ? static_cast<uint64_t>(rev) : 0ULL;
}

std::string MarketplaceClient::loadCachedBaseUrl() const {
    const auto txt = readTextFileSmall(cacheDir / "marketplace-state.json");
    if (!txt) {
        return {};
    }
    const auto parsed = srb::json::parse(*txt);
    if (!parsed.ok() || !parsed.value->isObject()) {
        return {};
    }
    return parsed.value->getString("lastBaseUrl");
}

uint64_t MarketplaceClient::getLastCatalogRevision() const { return loadAntiRollbackRevision({}); }

bool MarketplaceClient::saveCatalogCache(std::string_view rawJson, uint64_t revision, std::string_view sourceKey,
                                         std::string_view baseUrl) const {
    std::error_code ec;
    fs::create_directories(cacheDir, ec);
    std::ofstream ofs(cacheDir / "marketplace-cache.json", std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(rawJson.data(), static_cast<std::streamsize>(rawJson.size()));
    ofs.close();

    srb::json::JsonValue state = srb::json::JsonValue::object();
    if (const auto existing = readTextFileSmall(cacheDir / "marketplace-state.json")) {
        const auto parsed = srb::json::parse(*existing);
        if (parsed.ok() && parsed.value->isObject()) {
            state = *parsed.value;
        }
    }

    if (!baseUrl.empty()) {
        state["lastBaseUrl"] = std::string(baseUrl);
    }
    if (!sourceKey.empty()) {
        state["lastSourceKey"] = std::string(sourceKey);
    }
    if (revision > 0) {
        state["lastCatalogRevision"] = static_cast<int64_t>(revision);
        if (!sourceKey.empty()) {
            auto* revs = state.find("revisions");
            srb::json::JsonValue revMap = (revs && revs->isObject()) ? *revs : srb::json::JsonValue::object();
            revMap[std::string(sourceKey)] = static_cast<int64_t>(revision);
            state["revisions"] = std::move(revMap);
        }
    }

    std::ofstream stateOfs(cacheDir / "marketplace-state.json", std::ios::binary | std::ios::trunc);
    if (stateOfs.is_open()) {
        const std::string dumped = state.dump(2);
        stateOfs.write(dumped.data(), static_cast<std::streamsize>(dumped.size()));
    }
    return true;
}

std::optional<MarketplaceCatalog> MarketplaceClient::loadCachedCatalog() const {
    const auto txt = readTextFileSmall(cacheDir / "marketplace-cache.json");
    if (!txt) {
        return std::nullopt;
    }
    const std::string baseUrl = loadCachedBaseUrl();
    auto cat = parseCatalogJson(*txt, nullptr, baseUrl);
    if (cat) {
        cat->fromOfflineCache = true;
    }
    return cat;
}

CatalogFetchResult MarketplaceClient::fetchCatalog(std::string_view catalogUrl, bool allowFileUrl,
                                                   bool requireCatalogSignature) {
    CatalogFetchResult res;
    const CatalogLocation loc = resolveCatalogLocation(catalogUrl);

    srb::net::HttpRequestOptions opts;
    opts.maxBytes = 8U * 1024U * 1024U;
    opts.allowFileUrl = allowFileUrl;
    opts.computeSha256 = false;

    const auto http = srb::net::HttpClient::getString(loc.catalogUrl, opts);
    if (!http.ok) {
        // Offline fallback: return cached catalog if available
        if (auto cached = loadCachedCatalog()) {
            res.ok = true;
            res.catalog = std::move(*cached);
            res.errorMessage = "Offline mode (cached catalog): " + http.errorMessage;
            return res;
        }
        res.errorMessage = http.errorMessage;
        return res;
    }

    std::string parseErr;
    auto parsed = parseCatalogJson(http.body, &parseErr, loc.baseUrl);
    if (!parsed) {
        res.errorMessage = "Invalid catalog.json: " + parseErr;
        return res;
    }

    std::string sourceKey = loc.sourceKey;
    if (!parsed->marketplaceUrl.empty()) {
        sourceKey = normalizeSourceKey(
                (srb::net::isLocalPathOrFileUrl(parsed->marketplaceUrl) &&
                 !startsWithAsciiCI(parsed->marketplaceUrl, "file://")) ?
                        srb::net::localPathToFileUrl(pathFromUtf8(parsed->marketplaceUrl)) :
                        std::string_view(parsed->marketplaceUrl));
    }

    // Anti-rollback check: reject any catalog older than previously verified revision for this source
    const uint64_t lastRev = loadAntiRollbackRevision(sourceKey);
    if (lastRev > 0 && parsed->catalogRevision > 0 && parsed->catalogRevision < lastRev) {
        res.errorMessage = "Rejected catalog rollback (catalogRevision " + std::to_string(parsed->catalogRevision) +
                           " < stored " + std::to_string(lastRev) + ")";
        return res;
    }

    // Optional / required detached Ed25519 signature check (`catalog.json.sig`)
    const std::string sigUrl = loc.catalogUrl + ".sig";
    const auto sigHttp = srb::net::HttpClient::getString(sigUrl, opts);
    if (sigHttp.ok) {
        const auto sigJson = srb::json::parse(sigHttp.body);
        if (!sigJson.ok() || !sigJson.value->isObject()) {
            res.errorMessage = "Malformed catalog.json.sig";
            return res;
        }
        const std::string keyId = sigJson.value->getString("keyId");
        const std::string sigB64 = sigJson.value->getString("signatureBase64");
        const auto keyInfo = findTrustedKey(keyId);
        if (!keyInfo || keyInfo->status != "active") {
            res.errorMessage = "Catalog signed by unknown or revoked key: " + keyId;
            return res;
        }
        if (!srb::crypto::verifyEd25519Base64(keyInfo->publicKeyBase64, http.body, sigB64)) {
            res.errorMessage = "Catalog Ed25519 signature verification failed";
            return res;
        }
        parsed->signatureVerified = true;
    } else if (requireCatalogSignature) {
        res.errorMessage = "Missing required catalog.json.sig: " + sigHttp.errorMessage;
        return res;
    }

    saveCatalogCache(http.body, parsed->catalogRevision, sourceKey, loc.baseUrl);
    res.ok = true;
    res.catalog = std::move(*parsed);
    return res;
}

}  // namespace srb::ext

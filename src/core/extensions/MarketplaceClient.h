/*
 * Sersif Board
 *
 * Self-hosted VPS Marketplace Client: fetches & caches signed catalog.json,
 * verifies Ed25519 signatures with key revocation & anti-rollback protection,
 * and resolves targetPlatform -> universal packages.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ExtensionManifest.h"
#include "filesystem.h"

namespace srb::ext {

inline constexpr std::string_view DEFAULT_MARKETPLACE_CATALOG_URL =
        "C:/Users/sersi/Desktop/project/sersif-marketplace";

struct CatalogLocation {
    std::string catalogUrl;
    std::string baseUrl;
    std::string sourceKey;
    bool isLocal = false;
};

struct TrustedKeyInfo {
    std::string keyId;
    std::string publicKeyBase64;
    std::string role = "publisher";  // "root" | "publisher"
    std::string status = "active";   // "active" | "revoked"
    std::string revocationPolicy = "warn";
};

struct PlatformPackageSpec {
    std::string targetPlatform;
    std::string downloadUrl;
    uint64_t sizeBytes = 0;
    uint64_t unpackedSizeBytes = 0;
    std::string sha256;
    std::string ed25519Sig;
    std::string keyId;
};

struct MarketplaceExtensionEntry {
    std::string id;
    std::string publisher;
    std::string name;
    bool verified = false;
    bool verifiedPublisher = false;
    double rating = 0.0;
    int64_t ratingCount = 0;
    int64_t downloads = 0;
    LocalizedText displayName;
    LocalizedText summary;
    std::string version;
    std::string minSersifVersion;
    std::vector<std::string> categories;
    std::vector<std::string> keywords;
    std::string license;
    std::string attribution;
    std::string noticeUrl;
    std::string sourceUrl;
    std::string iconUrl;
    std::string readmeUrl;
    std::string changelogUrl;
    std::string repository;
    std::string publishedAt;
    std::string updatedAt;
    std::string runtimeKind = "zero-code";
    std::map<std::string, PlatformPackageSpec, std::less<>> platforms;

    [[nodiscard]] std::optional<PlatformPackageSpec> resolvePlatformPackage(
            std::string_view hostPlatform = getHostTargetPlatform()) const;
};

struct MarketplaceCatalog {
    int schemaVersion = 1;
    uint64_t catalogRevision = 0;
    std::string generatedAt;
    std::string marketplaceUrl;
    bool fromOfflineCache = false;
    bool signatureVerified = false;
    std::vector<MarketplaceExtensionEntry> extensions;
};

struct CatalogFetchResult {
    bool ok = false;
    MarketplaceCatalog catalog;
    std::string errorMessage;
};

class MarketplaceClient {
public:
    explicit MarketplaceClient(fs::path cacheDir = {});

    void setPinnedRootPublicKeyBase64(std::string keyId, std::string pubKeyBase64);
    void registerTrustedKey(TrustedKeyInfo key);
    [[nodiscard]] std::optional<TrustedKeyInfo> findTrustedKey(std::string_view keyId) const;

    /**
     * Normalize a marketplace directory path, file:// URL, or http(s):// URL into
     * its `catalog.json` URL, base directory/URL, and per-source anti-rollback key.
     */
    [[nodiscard]] static CatalogLocation resolveCatalogLocation(std::string_view source);

    /**
     * Parse and validate a `catalog.json` document, resolving relative URLs against `baseUrl`.
     */
    [[nodiscard]] static std::optional<MarketplaceCatalog> parseCatalogJson(std::string_view jsonText,
                                                                            std::string* errorOut = nullptr,
                                                                            std::string_view baseUrl = {});

    /**
     * Parse `keys.json` registry document.
     */
    [[nodiscard]] static std::vector<TrustedKeyInfo> parseKeysJson(std::string_view jsonText);

    /**
     * Fetch catalog from `catalogUrl` (with optional Ed25519 verification & anti-rollback).
     * Automatically falls back to cached catalog when network is unreachable (offline mode).
     */
    [[nodiscard]] CatalogFetchResult fetchCatalog(std::string_view catalogUrl = DEFAULT_MARKETPLACE_CATALOG_URL,
                                                  bool allowFileUrl = false, bool requireCatalogSignature = false);

    /**
     * Load last cached catalog from disk (instant offline mode).
     */
    [[nodiscard]] std::optional<MarketplaceCatalog> loadCachedCatalog() const;

    /**
     * Query last verified catalog revision (anti-rollback state).
     */
    [[nodiscard]] uint64_t getLastCatalogRevision() const;

private:
    bool saveCatalogCache(std::string_view rawJson, uint64_t revision, std::string_view sourceKey,
                          std::string_view baseUrl) const;
    uint64_t loadAntiRollbackRevision(std::string_view sourceKey = {}) const;
    std::string loadCachedBaseUrl() const;

    fs::path cacheDir;
    std::map<std::string, TrustedKeyInfo, std::less<>> trustedKeys;
};

}  // namespace srb::ext

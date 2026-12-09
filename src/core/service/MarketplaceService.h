/*
 * Sersif Board
 *
 * Asynchronous Open-Source Extensions Marketplace Service
 * Uses libcurl (HTTP/HTTPS), jsoncpp (catalog JSON), and libzip (ZIP install).
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "filesystem.h"

namespace sersif::service {

struct MarketplaceExtension {
    std::string id;
    std::string name;
    std::string version;
    std::string category;
    std::string author;
    std::string description;
    std::string overview;
    std::vector<std::string> features;
    std::string usage;
    int downloads = 0;
    double rating = 0.0;
    std::vector<std::string> tags;
    std::string iconUrl;
    std::string localIconPath;
    std::string previewImageUrl;
    std::string localPreviewPath;
    std::string readmeUrl;
    std::string readmeMarkdown;
    std::string packageUrl;
    std::uint64_t sizeBytes = 0;
    std::string sha256;
};

struct MarketplaceCatalogResult {
    bool ok = false;
    std::string marketplaceTitle;
    std::string errorMessage;
    std::vector<MarketplaceExtension> extensions;
};

struct MarketplaceInstallResult {
    bool ok = false;
    std::string extensionId;
    fs::path installedDir;
    std::string errorMessage;
};

class MarketplaceService {
public:
    using CatalogCallback = std::function<void(MarketplaceCatalogResult)>;
    using InstallCallback = std::function<void(MarketplaceInstallResult)>;

    MarketplaceService();
    ~MarketplaceService();

    MarketplaceService(const MarketplaceService&) = delete;
    MarketplaceService& operator=(const MarketplaceService&) = delete;

    /// Fetch & parse catalog.json (plus cache extension icons) on the background worker thread.
    void fetchCatalogAsync(std::string catalogUrl, fs::path iconCacheDir, CatalogCallback cb);

    /// Download extension .zip and extract safely via libzip into targetPluginDir.
    void installExtensionAsync(MarketplaceExtension ext, fs::path targetPluginDir, InstallCallback cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    void enqueueTask(std::function<void()> task);
    void dispatchToMainLoop(std::function<void()> fn);
};

}  // namespace sersif::service

/*
 * Sersif Board
 *
 * Atomic `.srbext` Extension Installer & Uninstaller:
 * - Per-extension concurrency lock
 * - Orphaned downloads/.staging/.backup cleanup on startup
 * - Streaming download with SHA-256 + Ed25519 canonical payload verification
 * - Zip-Slip & symlink-safe staging extraction + atomic directory swap with rollback
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

#include "MarketplaceClient.h"
#include "SersifExtensionService.h"
#include "filesystem.h"
#include "util/HttpClient.h"

namespace srb::ext {

struct InstallResult {
    bool ok = false;
    bool canceled = false;
    bool verifiedSignature = false;
    std::string extensionId;
    std::string version;
    std::string errorMessage;
};

struct InstallOptions {
    bool allowFileUrl = false;
    bool requireSignature = false;
    bool allowUnsignedLocal = true;
    srb::net::ProgressCallback onProgress;
    std::atomic<bool>* cancelToken = nullptr;
};

class ExtensionInstaller {
public:
    ExtensionInstaller(SersifExtensionService& service, MarketplaceClient& marketplace);

    /**
     * Clean up leftover `.part`, `.staging`, and orphaned `.backup` directories from interrupted runs.
     */
    void cleanupOrphanedState();

    /**
     * Download, verify (SHA-256 + Ed25519), extract to staging, and atomically install from Marketplace.
     */
    [[nodiscard]] InstallResult installFromMarketplace(const MarketplaceExtensionEntry& entry,
                                                       const InstallOptions& options = {});

    /**
     * Safely install a local `.srbext` archive from disk.
     */
    [[nodiscard]] InstallResult installFromLocalSrbext(const fs::path& srbextPath, const InstallOptions& options = {});

    /**
     * Stop host (if running) and remove an installed extension.
     * Preserves user data in `ext-storage/<id>` unless `purgeData == true`.
     */
    bool uninstall(std::string_view extId, bool purgeData = false, std::string* errorOut = nullptr);

private:
    class OperationLockGuard {
    public:
        OperationLockGuard(ExtensionInstaller& owner, std::string extId);
        ~OperationLockGuard();
        [[nodiscard]] bool acquired() const noexcept { return locked; }

    private:
        ExtensionInstaller& owner;
        std::string id;
        bool locked = false;
    };

    InstallResult stageAndCommitArchive(const fs::path& archivePath, std::string_view expectedId,
                                        std::string_view expectedVersion, bool verifiedSig);

    SersifExtensionService& service;
    MarketplaceClient& marketplace;

    std::mutex opMtx;
    std::set<std::string, std::less<>> activeOperations;
};

}  // namespace srb::ext

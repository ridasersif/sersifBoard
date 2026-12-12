#include "ExtensionInstaller.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <system_error>

#include "util/CryptoVerify.h"
#include "util/ZipArchiveExtractor.h"

namespace srb::ext {

namespace {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c: out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

uint64_t uniqueStamp() {
    return static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

}  // namespace

ExtensionInstaller::OperationLockGuard::OperationLockGuard(ExtensionInstaller& owner, std::string extId):
        owner(owner), id(std::move(extId)) {
    std::lock_guard lock(owner.opMtx);
    if (owner.activeOperations.find(id) == owner.activeOperations.end()) {
        owner.activeOperations.insert(id);
        locked = true;
    }
}

ExtensionInstaller::OperationLockGuard::~OperationLockGuard() {
    if (locked) {
        std::lock_guard lock(owner.opMtx);
        owner.activeOperations.erase(id);
    }
}

ExtensionInstaller::ExtensionInstaller(SersifExtensionService& service, MarketplaceClient& marketplace):
        service(service), marketplace(marketplace) {}

void ExtensionInstaller::cleanupOrphanedState() {
    const fs::path root = service.getExtensionsRoot();
    std::error_code ec;

    // Remove aborted downloads and staging directories
    fs::remove_all(root / ".staging", ec);
    fs::remove_all(root / "downloads", ec);

    // Recover orphaned `.backup/<extId>` if the live `<extId>` directory is missing
    const fs::path backupRoot = root / ".backup";
    if (fs::exists(backupRoot, ec) && fs::is_directory(backupRoot, ec)) {
        for (const auto& entry: fs::directory_iterator(backupRoot, ec)) {
            if (!entry.is_directory(ec)) {
                continue;
            }
            const fs::path liveDir = root / entry.path().filename();
            if (!fs::exists(liveDir, ec)) {
                fs::rename(entry.path(), liveDir, ec);
            }
        }
        fs::remove_all(backupRoot, ec);
    }
}

InstallResult ExtensionInstaller::stageAndCommitArchive(const fs::path& archivePath, std::string_view expectedId,
                                                        std::string_view expectedVersion, bool verifiedSig) {
    InstallResult res;
    const fs::path root = service.getExtensionsRoot();
    const fs::path stagingDir = root / ".staging" / ("stage_" + std::to_string(uniqueStamp()));

    std::error_code ec;
    const auto extractRes = srb::util::ZipArchiveExtractor::extractToDirectory(archivePath, stagingDir);
    if (!extractRes.ok) {
        fs::remove_all(stagingDir, ec);
        res.errorMessage = extractRes.errorMessage;
        return res;
    }

    const fs::path manifestPath = stagingDir / "extension.json";
    auto parsed = parseExtensionManifestFile(manifestPath);
    if (!parsed.ok()) {
        fs::remove_all(stagingDir, ec);
        res.errorMessage = "Invalid extension.json in package: " + parsed.error;
        return res;
    }

    const auto& manifest = *parsed.manifest;
    if (!expectedId.empty() && manifest.id != expectedId) {
        fs::remove_all(stagingDir, ec);
        res.errorMessage = "Package extension id mismatch (expected " + std::string(expectedId) + ", got " +
                           manifest.id + ")";
        return res;
    }
    if (!expectedVersion.empty() && manifest.version != expectedVersion) {
        fs::remove_all(stagingDir, ec);
        res.errorMessage = "Package version mismatch";
        return res;
    }
    if (!isPlatformCompatible(manifest.targetPlatform)) {
        fs::remove_all(stagingDir, ec);
        res.errorMessage = "Incompatible targetPlatform: " + manifest.targetPlatform;
        return res;
    }

    // Write verified signature marker if verified
    if (verifiedSig) {
        std::ofstream marker(stagingDir / ".sersif-verified", std::ios::binary | std::ios::trunc);
        marker << "verified\n";
    }

    // Stop active host if updating an already-installed extension (releases Windows file locks)
    service.stopExtensionHost(manifest.id);

    const fs::path liveDir = root / manifest.id;
    const fs::path backupRoot = root / ".backup";
    const fs::path backupDir = backupRoot / manifest.id;
    fs::create_directories(backupRoot, ec);
    fs::remove_all(backupDir, ec);

    bool backedUp = false;
    if (fs::exists(liveDir, ec)) {
        fs::rename(liveDir, backupDir, ec);
        if (ec) {
            fs::remove_all(stagingDir, ec);
            res.errorMessage = "Failed to back up existing extension directory: " + ec.message();
            return res;
        }
        backedUp = true;
    }

    fs::rename(stagingDir, liveDir, ec);
    if (ec) {
        // Atomic rollback to previous working version
        std::error_code rbEc;
        if (backedUp) {
            fs::rename(backupDir, liveDir, rbEc);
        }
        fs::remove_all(stagingDir, rbEc);
        res.errorMessage = "Failed to commit staged extension directory: " + ec.message();
        return res;
    }

    if (backedUp) {
        fs::remove_all(backupDir, ec);
    }

    service.scanInstalledExtensions();
    res.ok = true;
    res.verifiedSignature = verifiedSig;
    res.extensionId = manifest.id;
    res.version = manifest.version;
    return res;
}

InstallResult ExtensionInstaller::installFromMarketplace(const MarketplaceExtensionEntry& entry,
                                                         const InstallOptions& options) {
    InstallResult res;
    if (!isValidExtensionId(entry.id)) {
        res.errorMessage = "Invalid extension id";
        return res;
    }

    OperationLockGuard lock(*this, entry.id);
    if (!lock.acquired()) {
        res.errorMessage = "Another operation is already in progress for " + entry.id;
        return res;
    }

    const auto pkgOpt = entry.resolvePlatformPackage();
    if (!pkgOpt) {
        res.errorMessage = "No compatible package for platform " + std::string(getHostTargetPlatform());
        return res;
    }
    const auto& pkg = *pkgOpt;

    const fs::path root = service.getExtensionsRoot();
    const fs::path dlDir = root / "downloads";
    std::error_code ec;
    fs::create_directories(dlDir, ec);
    const fs::path partFile = dlDir / (entry.id + "-" + std::to_string(uniqueStamp()) + ".part");

    srb::net::HttpRequestOptions httpOpts;
    httpOpts.allowFileUrl = options.allowFileUrl;
    httpOpts.onProgress = options.onProgress;
    httpOpts.cancelToken = options.cancelToken;
    httpOpts.computeSha256 = true;
    if (pkg.sizeBytes > 0) {
        httpOpts.maxBytes = std::max<uint64_t>(pkg.sizeBytes + 1024ULL * 1024ULL, 64ULL * 1024ULL * 1024ULL);
    }

    const auto dl = srb::net::HttpClient::downloadToFile(pkg.downloadUrl, partFile, httpOpts);
    if (!dl.ok) {
        fs::remove(partFile, ec);
        res.canceled = dl.canceled;
        res.errorMessage = dl.errorMessage;
        return res;
    }

    // 1. Verify SHA-256 digest
    if (!pkg.sha256.empty()) {
        const std::string expectedSha = toLowerAscii(pkg.sha256);
        const std::string actualSha = toLowerAscii(dl.sha256Hex);
        if (!srb::crypto::constantTimeEqual(
                    std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(expectedSha.data()), expectedSha.size()),
                    std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(actualSha.data()), actualSha.size()))) {
            fs::remove(partFile, ec);
            res.errorMessage = "SHA-256 integrity check failed for " + entry.id;
            return res;
        }
    }

    // 2. Verify Ed25519 signature over canonical payload
    bool verifiedSig = false;
    if (!pkg.ed25519Sig.empty()) {
        const auto keyInfo = marketplace.findTrustedKey(pkg.keyId);
        if (!keyInfo || keyInfo->status != "active") {
            fs::remove(partFile, ec);
            res.errorMessage = "Package signed by unknown or revoked key: " + pkg.keyId;
            return res;
        }
        const uint64_t signedSize = pkg.sizeBytes > 0 ? pkg.sizeBytes : dl.bytesWritten;
        const std::string canonicalPayload = srb::crypto::buildCanonicalSrbextPayload(
                entry.id, entry.version, pkg.targetPlatform, dl.sha256Hex, signedSize);
        if (!srb::crypto::verifyEd25519Base64(keyInfo->publicKeyBase64, canonicalPayload, pkg.ed25519Sig)) {
            fs::remove(partFile, ec);
            res.errorMessage = "Ed25519 signature verification failed for " + entry.id;
            return res;
        }
        verifiedSig = true;
    } else if (options.requireSignature) {
        fs::remove(partFile, ec);
        res.errorMessage = "Unsigned package rejected (signature required)";
        return res;
    }

    res = stageAndCommitArchive(partFile, entry.id, entry.version, verifiedSig);
    fs::remove(partFile, ec);
    return res;
}

InstallResult ExtensionInstaller::installFromLocalSrbext(const fs::path& srbextPath, const InstallOptions& options) {
    InstallResult res;
    const auto manifestText = srb::util::ZipArchiveExtractor::readEntryText(srbextPath, "extension.json");
    if (!manifestText) {
        res.errorMessage = "Archive does not contain a valid extension.json";
        return res;
    }
    const auto parsed = parseExtensionManifest(*manifestText);
    if (!parsed.ok()) {
        res.errorMessage = "Invalid extension.json: " + parsed.error;
        return res;
    }

    OperationLockGuard lock(*this, parsed.manifest->id);
    if (!lock.acquired()) {
        res.errorMessage = "Another operation is already in progress for " + parsed.manifest->id;
        return res;
    }

    if (!options.allowUnsignedLocal && options.requireSignature) {
        res.errorMessage = "Local unsigned .srbext installation is disabled";
        return res;
    }

    return stageAndCommitArchive(srbextPath, parsed.manifest->id, parsed.manifest->version, false);
}

bool ExtensionInstaller::uninstall(std::string_view extId, bool purgeData, std::string* errorOut) {
    if (!isValidExtensionId(extId)) {
        if (errorOut) {
            *errorOut = "Invalid extension id";
        }
        return false;
    }

    OperationLockGuard lock(*this, std::string(extId));
    if (!lock.acquired()) {
        if (errorOut) {
            *errorOut = "Operation already in progress";
        }
        return false;
    }

    service.stopExtensionHost(extId);

    const fs::path liveDir = service.getExtensionsRoot() / std::string(extId);
    std::error_code ec;
    if (fs::exists(liveDir, ec)) {
        fs::remove_all(liveDir, ec);
        if (ec) {
            if (errorOut) {
                *errorOut = "Failed to remove extension directory: " + ec.message();
            }
            return false;
        }
    }

    if (purgeData) {
        const fs::path storageDir = service.getExtensionsRoot().parent_path() / "ext-storage" / std::string(extId);
        fs::remove_all(storageDir, ec);
    }

    service.scanInstalledExtensions();
    return true;
}

}  // namespace srb::ext

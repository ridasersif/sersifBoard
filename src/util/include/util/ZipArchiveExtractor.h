/*
 * Sersif Board
 *
 * Safe ZIP / .srbext archive reader & extractor built on libzip with Zip-Slip,
 * symlink, and decompression-bomb protections.
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "filesystem.h"

namespace srb::util {

struct ZipExtractOptions {
    uint64_t maxTotalUnpackedBytes = 512ULL * 1024ULL * 1024ULL;  // 512 MiB default cap
    uint64_t maxSingleEntryBytes = 256ULL * 1024ULL * 1024ULL;    // 256 MiB single entry cap
    size_t maxEntryCount = 10000;
    double maxCompressionRatio = 100.0;  // enforced when unpacked >= 1 MiB
    bool rejectSymlinks = true;
};

struct ZipExtractResult {
    bool ok = false;
    uint64_t extractedBytes = 0;
    size_t extractedFiles = 0;
    std::string errorMessage;
};

class ZipArchiveExtractor {
public:
    /**
     * Validate a relative entry path inside a ZIP archive (rejects Zip-Slip,
     * absolute paths, drive letters, backslashes escaping root, control chars).
     */
    [[nodiscard]] static bool isSafeRelativeEntryPath(std::string_view entryName) noexcept;

    /**
     * Safely extract all entries of `archivePath` into `destDir`.
     * Creates `destDir` if needed. On any error, stops immediately and reports `errorMessage`.
     */
    [[nodiscard]] static ZipExtractResult extractToDirectory(const fs::path& archivePath, const fs::path& destDir,
                                                             const ZipExtractOptions& options = {});

    /**
     * Read a single UTF-8 text entry (e.g. "extension.json") directly from a ZIP archive
     * without extracting to disk.
     */
    [[nodiscard]] static std::optional<std::string> readEntryText(const fs::path& archivePath,
                                                                  std::string_view entryName,
                                                                  size_t maxBytes = 2U * 1024U * 1024U);
};

}  // namespace srb::util

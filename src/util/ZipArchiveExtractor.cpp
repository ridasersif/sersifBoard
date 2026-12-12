#include "util/ZipArchiveExtractor.h"

#include <array>
#include <cstring>
#include <fstream>
#include <memory>
#include <system_error>

#include <zip.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace srb::util {

namespace {

constexpr uint32_t UNIX_S_IFMT = 0170000U;
constexpr uint32_t UNIX_S_IFLNK = 0120000U;

struct ZipCloser {
    void operator()(zip_t* z) const noexcept {
        if (z) {
            zip_close(z);
        }
    }
};

struct ZipFileCloser {
    void operator()(zip_file_t* f) const noexcept {
        if (f) {
            zip_fclose(f);
        }
    }
};

using ZipPtr = std::unique_ptr<zip_t, ZipCloser>;
using ZipFilePtr = std::unique_ptr<zip_file_t, ZipFileCloser>;

std::string normalizeEntryPath(std::string_view raw) {
    std::string s(raw);
    for (char& c: s) {
        if (c == '\\') {
            c = '/';
        }
    }
    return s;
}

bool isSymlinkEntry(zip_t* archive, zip_uint64_t index) noexcept {
    zip_uint8_t opsys = 0;
    zip_uint32_t attr = 0;
    if (zip_file_get_external_attributes(archive, index, 0, &opsys, &attr) != 0) {
        return false;
    }
    if (opsys == ZIP_OPSYS_UNIX || opsys == 19U) {
        const uint32_t mode = (attr >> 16U) & UNIX_S_IFMT;
        return mode == UNIX_S_IFLNK;
    }
    return false;
}

bool isExecutableEntry(zip_t* archive, zip_uint64_t index, std::string_view normName) noexcept {
    zip_uint8_t opsys = 0;
    zip_uint32_t attr = 0;
    if (zip_file_get_external_attributes(archive, index, 0, &opsys, &attr) == 0 &&
        (opsys == ZIP_OPSYS_UNIX || opsys == 19U)) {
        const uint32_t mode = (attr >> 16U) & 0777U;
        if ((mode & 0111U) != 0) {
            return true;
        }
    }
    return normName.rfind("bin/", 0) == 0;
}

}  // namespace

bool ZipArchiveExtractor::isSafeRelativeEntryPath(std::string_view entryName) noexcept {
    if (entryName.empty()) {
        return false;
    }
    // Reject control characters or NUL bytes
    for (unsigned char c: entryName) {
        if (c < 0x20U || c == 0x7FU) {
            return false;
        }
    }
    // Reject leading slash / backslash or Windows drive prefix ("C:", "\\server")
    if (entryName.front() == '/' || entryName.front() == '\\') {
        return false;
    }
    if (entryName.size() >= 2 && entryName[1] == ':') {
        return false;
    }

    // Normalize separators and inspect each path segment
    size_t pos = 0;
    while (pos < entryName.size()) {
        size_t next = entryName.find_first_of("/\\", pos);
        const std::string_view seg =
                (next == std::string_view::npos) ? entryName.substr(pos) : entryName.substr(pos, next - pos);
        if (seg == ".." || seg == ".") {
            return false;
        }
        if (seg.find(':') != std::string_view::npos) {
            return false;
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + 1;
    }
    return true;
}

ZipExtractResult ZipArchiveExtractor::extractToDirectory(const fs::path& archivePath, const fs::path& destDir,
                                                         const ZipExtractOptions& options) {
    ZipExtractResult result;
    int errCode = 0;
    const auto u8Archive = archivePath.u8string();
    const std::string archivePathStr(reinterpret_cast<const char*>(u8Archive.data()), u8Archive.size());
    ZipPtr archive(zip_open(archivePathStr.c_str(), ZIP_RDONLY, &errCode));
    if (!archive) {
        zip_error_t zerr;
        zip_error_init_with_code(&zerr, errCode);
        result.errorMessage = std::string("Failed to open ZIP archive: ") + zip_error_strerror(&zerr);
        zip_error_fini(&zerr);
        return result;
    }

    const zip_int64_t numEntriesSigned = zip_get_num_entries(archive.get(), 0);
    if (numEntriesSigned < 0) {
        result.errorMessage = "Failed to inspect ZIP entry count";
        return result;
    }
    const auto numEntries = static_cast<size_t>(numEntriesSigned);
    if (numEntries > options.maxEntryCount) {
        result.errorMessage = "ZIP archive exceeds maximum entry count limit";
        return result;
    }

    std::error_code ec;
    fs::create_directories(destDir, ec);
    if (ec) {
        result.errorMessage = "Failed to create destination directory: " + ec.message();
        return result;
    }
    const fs::path canonicalRoot = fs::weakly_canonical(destDir, ec);
    if (ec) {
        result.errorMessage = "Failed to canonicalize destination directory: " + ec.message();
        return result;
    }

    uint64_t totalExtracted = 0;
    size_t fileCount = 0;
    std::array<char, 65536> ioBuf{};

    for (zip_uint64_t i = 0; i < numEntries; ++i) {
        struct zip_stat st{};
        if (zip_stat_index(archive.get(), i, ZIP_FL_ENC_RAW, &st) != 0) {
            result.errorMessage = "Failed to read ZIP entry metadata";
            return result;
        }
        if ((st.valid & ZIP_STAT_NAME) == 0 || !st.name) {
            result.errorMessage = "ZIP entry missing name";
            return result;
        }

        const std::string_view rawName(st.name);
        if (!isSafeRelativeEntryPath(rawName)) {
            result.errorMessage = "Rejected unsafe ZIP entry path (Zip Slip protection): " + std::string(rawName);
            return result;
        }

        if (options.rejectSymlinks && isSymlinkEntry(archive.get(), i)) {
            result.errorMessage = "Rejected symbolic link entry inside ZIP archive: " + std::string(rawName);
            return result;
        }

        const std::string normName = normalizeEntryPath(rawName);
        const bool isDir = !normName.empty() && normName.back() == '/';

        // Check declared sizes & compression ratio against zip bombs
        if (!isDir && (st.valid & ZIP_STAT_SIZE) != 0) {
            if (st.size > options.maxSingleEntryBytes) {
                result.errorMessage = "ZIP entry exceeds single-file size limit: " + normName;
                return result;
            }
            if (totalExtracted + st.size > options.maxTotalUnpackedBytes) {
                result.errorMessage = "ZIP archive exceeds total unpacked size limit";
                return result;
            }
            if ((st.valid & ZIP_STAT_COMP_SIZE) != 0 && st.size >= 1024ULL * 1024ULL) {
                const uint64_t comp = st.comp_size > 0 ? st.comp_size : 1ULL;
                const double ratio = static_cast<double>(st.size) / static_cast<double>(comp);
                if (ratio > options.maxCompressionRatio) {
                    result.errorMessage = "Rejected suspicious ZIP compression ratio (zip bomb protection): " + normName;
                    return result;
                }
            }
        }

        const fs::path targetPath =
                destDir / fs::path(std::u8string(reinterpret_cast<const char8_t*>(normName.data()), normName.size()));
        const fs::path canonicalTarget = fs::weakly_canonical(targetPath, ec);
        if (ec) {
            result.errorMessage = "Failed to resolve target path: " + ec.message();
            return result;
        }
        // Ensure canonicalTarget is strictly inside canonicalRoot
        auto rootIt = canonicalRoot.begin();
        auto targetIt = canonicalTarget.begin();
        for (; rootIt != canonicalRoot.end(); ++rootIt, ++targetIt) {
            if (targetIt == canonicalTarget.end() || *rootIt != *targetIt) {
                result.errorMessage = "Rejected target path escaping extraction root: " + normName;
                return result;
            }
        }

        if (isDir) {
            fs::create_directories(targetPath, ec);
            if (ec) {
                result.errorMessage = "Failed to create extracted directory: " + ec.message();
                return result;
            }
            continue;
        }

        fs::create_directories(targetPath.parent_path(), ec);
        if (ec) {
            result.errorMessage = "Failed to create parent directory for entry: " + ec.message();
            return result;
        }

        ZipFilePtr zf(zip_fopen_index(archive.get(), i, 0));
        if (!zf) {
            result.errorMessage = "Failed to open ZIP entry for reading: " + normName;
            return result;
        }

        std::ofstream ofs(targetPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            result.errorMessage = "Failed to create output file: " + normName;
            return result;
        }

        uint64_t entryWritten = 0;
        for (;;) {
            const zip_int64_t n = zip_fread(zf.get(), ioBuf.data(), ioBuf.size());
            if (n < 0) {
                result.errorMessage = "Corrupted ZIP entry data while reading: " + normName;
                return result;
            }
            if (n == 0) {
                break;
            }
            const auto chunk = static_cast<uint64_t>(n);
            entryWritten += chunk;
            totalExtracted += chunk;
            if (entryWritten > options.maxSingleEntryBytes || totalExtracted > options.maxTotalUnpackedBytes) {
                result.errorMessage = "Actual unpacked size exceeded security limit (zip bomb protection)";
                return result;
            }
            ofs.write(ioBuf.data(), static_cast<std::streamsize>(n));
            if (!ofs.good()) {
                result.errorMessage = "Disk write failed while extracting: " + normName;
                return result;
            }
        }
        ofs.close();

#ifndef _WIN32
        if (isExecutableEntry(archive.get(), i, normName)) {
            std::error_code permEc;
            fs::permissions(targetPath,
                            fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec |
                                    fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                                    fs::perms::others_exec,
                            fs::perm_options::replace, permEc);
        }
#else
        (void)isExecutableEntry(archive.get(), i, normName);
#endif
        ++fileCount;
    }

    result.ok = true;
    result.extractedBytes = totalExtracted;
    result.extractedFiles = fileCount;
    return result;
}

std::optional<std::string> ZipArchiveExtractor::readEntryText(const fs::path& archivePath, std::string_view entryName,
                                                              size_t maxBytes) {
    if (!isSafeRelativeEntryPath(entryName)) {
        return std::nullopt;
    }
    int errCode = 0;
    const auto u8Archive = archivePath.u8string();
    const std::string archivePathStr(reinterpret_cast<const char*>(u8Archive.data()), u8Archive.size());
    ZipPtr archive(zip_open(archivePathStr.c_str(), ZIP_RDONLY, &errCode));
    if (!archive) {
        return std::nullopt;
    }

    const std::string normTarget = normalizeEntryPath(entryName);
    const zip_int64_t idx = zip_name_locate(archive.get(), normTarget.c_str(), 0);
    if (idx < 0) {
        return std::nullopt;
    }

    struct zip_stat st{};
    if (zip_stat_index(archive.get(), static_cast<zip_uint64_t>(idx), 0, &st) != 0) {
        return std::nullopt;
    }
    if ((st.valid & ZIP_STAT_SIZE) != 0 && st.size > maxBytes) {
        return std::nullopt;
    }

    ZipFilePtr zf(zip_fopen_index(archive.get(), static_cast<zip_uint64_t>(idx), 0));
    if (!zf) {
        return std::nullopt;
    }

    std::string content;
    std::array<char, 16384> buf{};
    for (;;) {
        const zip_int64_t n = zip_fread(zf.get(), buf.data(), buf.size());
        if (n < 0) {
            return std::nullopt;
        }
        if (n == 0) {
            break;
        }
        if (content.size() + static_cast<size_t>(n) > maxBytes) {
            return std::nullopt;
        }
        content.append(buf.data(), static_cast<size_t>(n));
    }
    return content;
}

}  // namespace srb::util

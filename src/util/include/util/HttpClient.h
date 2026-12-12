/*
 * Sersif Board
 *
 * Cross-platform HTTP/HTTPS streaming client (WinHTTP on Windows, libcurl or curl
 * fallback on Linux/macOS) with progress reporting, cancellation, and live SHA-256.
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "filesystem.h"

namespace srb::net {

using ProgressCallback = std::function<void(uint64_t downloadedBytes, uint64_t totalBytes)>;

struct HttpRequestOptions {
    uint64_t maxBytes = 256ULL * 1024ULL * 1024ULL;  // 256 MiB default cap for file downloads
    int connectTimeoutMs = 8000;
    int readTimeoutMs = 30000;
    std::string acceptHeader = "application/json, application/octet-stream, */*";
    ProgressCallback onProgress;
    std::atomic<bool>* cancelToken = nullptr;
    bool computeSha256 = true;
    bool allowFileUrl = false;  // Enable for local/offline test registries only
};

struct HttpStringResult {
    bool ok = false;
    int statusCode = 0;
    std::string body;
    std::string errorMessage;
};

struct HttpDownloadResult {
    bool ok = false;
    bool canceled = false;
    int statusCode = 0;
    uint64_t bytesWritten = 0;
    std::string sha256Hex;
    std::string errorMessage;
};

[[nodiscard]] bool isLocalPathOrFileUrl(std::string_view urlOrPath) noexcept;
[[nodiscard]] std::string localPathToFileUrl(const fs::path& p);

class HttpClient {
public:
    [[nodiscard]] static HttpStringResult getString(std::string_view url, const HttpRequestOptions& options = {});

    [[nodiscard]] static HttpDownloadResult downloadToFile(std::string_view url, const fs::path& destPath,
                                                           const HttpRequestOptions& options = {});
};

}  // namespace srb::net

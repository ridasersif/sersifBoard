#include "util/HttpClient.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <system_error>

#include <glib.h>

#include "config.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#ifdef HAVE_LIBCURL
#include <curl/curl.h>
#else
#include <gio/gio.h>
#endif
#endif

namespace srb::net {

namespace {

bool startsWithAsciiCaseInsensitive(std::string_view s, std::string_view prefix) noexcept {
    if (s.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        const auto a = static_cast<unsigned char>(s[i]);
        const auto b = static_cast<unsigned char>(prefix[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

bool isFileScheme(std::string_view url) noexcept { return startsWithAsciiCaseInsensitive(url, "file://"); }

bool isHttpScheme(std::string_view url) noexcept {
    return startsWithAsciiCaseInsensitive(url, "https://") || startsWithAsciiCaseInsensitive(url, "http://");
}

bool isDriveLetterPath(std::string_view s) noexcept {
    return s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) != 0 && s[1] == ':';
}

fs::path parseFileUrl(std::string_view url) {
    // Strip "file://"
    std::string raw(url.substr(7));
    if (startsWithAsciiCaseInsensitive(raw, "localhost/")) {
        raw.erase(0, 9);
    }
    const bool hadLeadingSlash = !raw.empty() && raw[0] == '/';
    // Handle file:///C:/... on Windows vs file:///tmp/... on Unix
#ifdef _WIN32
    if (raw.size() >= 3 && raw[0] == '/' && isDriveLetterPath(std::string_view(raw).substr(1))) {
        raw.erase(0, 1);
    }
#endif
    // Basic percent-decoding for %20 etc.
    std::string decoded;
    decoded.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '%' && i + 2 < raw.size()) {
            auto hexVal = [](char c) -> int {
                if (c >= '0' && c <= '9') {
                    return c - '0';
                }
                if (c >= 'a' && c <= 'f') {
                    return c - 'a' + 10;
                }
                if (c >= 'A' && c <= 'F') {
                    return c - 'A' + 10;
                }
                return -1;
            };
            const int hi = hexVal(raw[i + 1]);
            const int lo = hexVal(raw[i + 2]);
            if (hi >= 0 && lo >= 0) {
                decoded.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        decoded.push_back(raw[i]);
    }
#ifdef _WIN32
    if (!hadLeadingSlash && !isDriveLetterPath(decoded) && !decoded.empty()) {
        decoded.insert(0, "//");
    }
#else
    (void)hadLeadingSlash;
#endif
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(decoded.data()), decoded.size()));
}

fs::path resolveLocalSourcePath(std::string_view urlOrPath) {
    if (isFileScheme(urlOrPath)) {
        return parseFileUrl(urlOrPath);
    }
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(urlOrPath.data()), urlOrPath.size()));
}

HttpStringResult readLocalFileToString(std::string_view url, const HttpRequestOptions& options) {
    HttpStringResult res;
    const fs::path src = resolveLocalSourcePath(url);
    std::ifstream ifs(src, std::ios::binary);
    if (!ifs.is_open()) {
        res.errorMessage = "Local file not found";
        return res;
    }
    std::array<char, 32768> buf{};
    while (ifs.good()) {
        if (options.cancelToken && options.cancelToken->load()) {
            res.errorMessage = "Canceled";
            return res;
        }
        ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto got = ifs.gcount();
        if (got > 0) {
            if (res.body.size() + static_cast<size_t>(got) > options.maxBytes) {
                res.errorMessage = "Response size exceeded limit";
                return res;
            }
            res.body.append(buf.data(), static_cast<size_t>(got));
        }
    }
    res.ok = true;
    res.statusCode = 200;
    return res;
}

HttpDownloadResult copyLocalFileWithHash(std::string_view url, const fs::path& destPath,
                                         const HttpRequestOptions& options) {
    HttpDownloadResult res;
    const fs::path src = resolveLocalSourcePath(url);
    std::error_code ec;
    const uint64_t totalBytes = fs::exists(src, ec) ? fs::file_size(src, ec) : 0ULL;

    std::ifstream ifs(src, std::ios::binary);
    if (!ifs.is_open()) {
        res.errorMessage = "Local file not found";
        return res;
    }
    if (!destPath.parent_path().empty()) {
        fs::create_directories(destPath.parent_path(), ec);
    }
    std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        res.errorMessage = "Failed to open destination file";
        return res;
    }

    GChecksum* cs = options.computeSha256 ? g_checksum_new(G_CHECKSUM_SHA256) : nullptr;
    std::array<char, 65536> buf{};
    uint64_t written = 0;

    while (ifs.good()) {
        if (options.cancelToken && options.cancelToken->load()) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.canceled = true;
            res.errorMessage = "Download canceled";
            return res;
        }
        ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto got = ifs.gcount();
        if (got > 0) {
            if (written + static_cast<uint64_t>(got) > options.maxBytes) {
                if (cs) {
                    g_checksum_free(cs);
                }
                ofs.close();
                fs::remove(destPath, ec);
                res.errorMessage = "File size exceeded limit";
                return res;
            }
            ofs.write(buf.data(), got);
            if (cs) {
                g_checksum_update(cs, reinterpret_cast<const guchar*>(buf.data()), static_cast<gssize>(got));
            }
            written += static_cast<uint64_t>(got);
            if (options.onProgress) {
                options.onProgress(written, totalBytes);
            }
        }
    }
    ofs.close();
    if (cs) {
        res.sha256Hex = g_checksum_get_string(cs);
        g_checksum_free(cs);
    }
    res.ok = true;
    res.statusCode = 200;
    res.bytesWritten = written;
    return res;
}

#ifdef _WIN32

struct WinHttpHandle {
    HINTERNET h{nullptr};
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET handle): h(handle) {}
    ~WinHttpHandle() {
        if (h) {
            WinHttpCloseHandle(h);
        }
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    WinHttpHandle(WinHttpHandle&& other) noexcept: h(other.h) { other.h = nullptr; }
    WinHttpHandle& operator=(WinHttpHandle&& other) noexcept {
        if (this != &other) {
            if (h) {
                WinHttpCloseHandle(h);
            }
            h = other.h;
            other.h = nullptr;
        }
        return *this;
    }
    explicit operator bool() const { return h != nullptr; }
    operator HINTERNET() const { return h; }
};

std::wstring utf8ToWide(std::string_view sv) {
    if (sv.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), out.data(), needed);
    return out;
}

bool openWinHttpRequest(std::string_view url, const HttpRequestOptions& options, WinHttpHandle& session,
                        WinHttpHandle& connect, WinHttpHandle& request, int& statusCode, uint64_t& contentLength,
                        std::string& errorOut) {
    const std::wstring wideUrl = utf8ToWide(url);
    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.dwSchemeLength = static_cast<DWORD>(-1);
    urlComp.dwHostNameLength = static_cast<DWORD>(-1);
    urlComp.dwUrlPathLength = static_cast<DWORD>(-1);
    urlComp.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &urlComp)) {
        errorOut = "Invalid URL";
        return false;
    }
    if (urlComp.nScheme != INTERNET_SCHEME_HTTPS && urlComp.nScheme != INTERNET_SCHEME_HTTP) {
        errorOut = "Unsupported URL scheme";
        return false;
    }

    const std::wstring host(urlComp.lpszHostName, urlComp.dwHostNameLength);
    std::wstring path(urlComp.lpszUrlPath, urlComp.dwUrlPathLength);
    if (urlComp.dwExtraInfoLength > 0 && urlComp.lpszExtraInfo != nullptr) {
        path.append(urlComp.lpszExtraInfo, urlComp.dwExtraInfoLength);
    }
    if (path.empty()) {
        path = L"/";
    }

    const std::wstring ua = utf8ToWide(std::string("SersifBoard/") + PROJECT_VERSION);
    session = WinHttpHandle(WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                        WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        errorOut = "WinHttpOpen failed (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    WinHttpSetTimeouts(session, options.connectTimeoutMs, options.connectTimeoutMs, options.readTimeoutMs,
                       options.readTimeoutMs);

    connect = WinHttpHandle(WinHttpConnect(session, host.c_str(), urlComp.nPort, 0));
    if (!connect) {
        errorOut = "WinHttpConnect failed (" + std::to_string(GetLastError()) + ")";
        return false;
    }

    const DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    request = WinHttpHandle(WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!request) {
        errorOut = "WinHttpOpenRequest failed (" + std::to_string(GetLastError()) + ")";
        return false;
    }

    const std::wstring headers = utf8ToWide("Accept: " + options.acceptHeader + "\r\n");
    if (!WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        errorOut = "Network error (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (!WinHttpReceiveResponse(request, nullptr)) {
        errorOut = "Network receive error (" + std::to_string(GetLastError()) + ")";
        return false;
    }

    DWORD code = 0;
    DWORD codeSize = sizeof(code);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &code, &codeSize, WINHTTP_NO_HEADER_INDEX)) {
        errorOut = "Failed to read HTTP status";
        return false;
    }
    statusCode = static_cast<int>(code);

    wchar_t lenBuf[32] = {};
    DWORD lenBufSize = sizeof(lenBuf);
    contentLength = 0;
    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lenBufSize,
                            WINHTTP_NO_HEADER_INDEX)) {
        contentLength = std::wcstoull(lenBuf, nullptr, 10);
    }

    if (statusCode != 200) {
        errorOut = "HTTP " + std::to_string(statusCode);
        return false;
    }
    return true;
}

#elif defined(HAVE_LIBCURL)

struct CurlStreamCtx {
    std::string* outStr = nullptr;
    std::ofstream* outFile = nullptr;
    GChecksum* checksum = nullptr;
    const HttpRequestOptions* options = nullptr;
    uint64_t written = 0;
    uint64_t totalExpected = 0;
    bool overflow = false;
    bool canceled = false;
};

size_t curlStreamWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<CurlStreamCtx*>(userdata);
    if (ctx->options->cancelToken && ctx->options->cancelToken->load()) {
        ctx->canceled = true;
        return 0;
    }
    const uint64_t total = static_cast<uint64_t>(size) * static_cast<uint64_t>(nmemb);
    if (ctx->written + total > ctx->options->maxBytes) {
        ctx->overflow = true;
        return 0;
    }
    if (ctx->outStr) {
        ctx->outStr->append(ptr, static_cast<size_t>(total));
    }
    if (ctx->outFile) {
        ctx->outFile->write(ptr, static_cast<std::streamsize>(total));
        if (!ctx->outFile->good()) {
            return 0;
        }
    }
    if (ctx->checksum && total > 0) {
        g_checksum_update(ctx->checksum, reinterpret_cast<const guchar*>(ptr), static_cast<gssize>(total));
    }
    ctx->written += total;
    if (ctx->options->onProgress) {
        ctx->options->onProgress(ctx->written, ctx->totalExpected);
    }
    return static_cast<size_t>(total);
}

int curlProgressCb(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<CurlStreamCtx*>(clientp);
    if (dltotal > 0) {
        ctx->totalExpected = static_cast<uint64_t>(dltotal);
    }
    if (ctx->options->cancelToken && ctx->options->cancelToken->load()) {
        ctx->canceled = true;
        return 1;
    }
    if (ctx->options->onProgress && dlnow > 0) {
        ctx->options->onProgress(static_cast<uint64_t>(dlnow), ctx->totalExpected);
    }
    return 0;
}

#endif

}  // namespace

bool isLocalPathOrFileUrl(std::string_view urlOrPath) noexcept {
    if (urlOrPath.empty()) {
        return false;
    }
    if (isFileScheme(urlOrPath)) {
        return true;
    }
    if (isHttpScheme(urlOrPath)) {
        return false;
    }
    if (urlOrPath[0] == '/' || urlOrPath[0] == '\\') {
        return true;
    }
    if (isDriveLetterPath(urlOrPath)) {
        return true;
    }
    return false;
}

std::string localPathToFileUrl(const fs::path& p) {
    std::error_code ec;
    fs::path norm = p.lexically_normal();
    if (!norm.is_absolute()) {
        fs::path abs = fs::absolute(norm, ec);
        if (!ec && !abs.empty()) {
            norm = abs.lexically_normal();
        }
    }
    const auto u8 = norm.generic_u8string();
    std::string raw(reinterpret_cast<const char*>(u8.data()), u8.size());
    while (raw.size() > 2 && raw.compare(raw.size() - 2, 2, "/.") == 0) {
        raw.resize(raw.size() - 2);
    }
    while (raw.size() > 1 && raw.back() == '/') {
        if (raw.size() == 3 && isDriveLetterPath(raw)) {
            break;
        }
        raw.pop_back();
    }

    static constexpr char HEX[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(raw.size() + 16);
    for (unsigned char c: raw) {
        if (c <= 0x20 || c == 0x7F || c == '%' || c == '#' || c == '?' || c == '[' || c == ']') {
            encoded.push_back('%');
            encoded.push_back(HEX[(c >> 4) & 0x0F]);
            encoded.push_back(HEX[c & 0x0F]);
        } else {
            encoded.push_back(static_cast<char>(c));
        }
    }

    if (encoded.size() >= 2 && encoded[0] == '/' && encoded[1] == '/') {
        return "file:" + encoded;
    }
    if (!encoded.empty() && encoded[0] == '/') {
        return "file://" + encoded;
    }
    return "file:///" + encoded;
}

HttpStringResult HttpClient::getString(std::string_view url, const HttpRequestOptions& options) {
    HttpStringResult res;
    if (isLocalPathOrFileUrl(url)) {
        if (!options.allowFileUrl) {
            res.errorMessage = "Unsupported URL scheme";
            return res;
        }
        return readLocalFileToString(url, options);
    }
    if (!isHttpScheme(url)) {
        res.errorMessage = "Unsupported URL scheme";
        return res;
    }

#ifdef _WIN32
    WinHttpHandle session, connect, request;
    uint64_t totalExpected = 0;
    if (!openWinHttpRequest(url, options, session, connect, request, res.statusCode, totalExpected, res.errorMessage)) {
        return res;
    }

    std::string body;
    for (;;) {
        if (options.cancelToken && options.cancelToken->load()) {
            res.errorMessage = "Canceled";
            return res;
        }
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            res.errorMessage = "Read query error (" + std::to_string(GetLastError()) + ")";
            return res;
        }
        if (available == 0) {
            break;
        }
        if (body.size() + static_cast<size_t>(available) > options.maxBytes) {
            res.errorMessage = "Response size exceeded limit";
            return res;
        }
        const size_t offset = body.size();
        body.resize(offset + static_cast<size_t>(available));
        DWORD readBytes = 0;
        if (!WinHttpReadData(request, body.data() + offset, available, &readBytes)) {
            res.errorMessage = "Read data error (" + std::to_string(GetLastError()) + ")";
            return res;
        }
        body.resize(offset + static_cast<size_t>(readBytes));
        if (options.onProgress) {
            options.onProgress(body.size(), totalExpected);
        }
    }
    res.ok = true;
    res.body = std::move(body);
    return res;

#elif defined(HAVE_LIBCURL)
    CURL* curl = curl_easy_init();
    if (!curl) {
        res.errorMessage = "curl_easy_init failed";
        return res;
    }
    CurlStreamCtx ctx;
    ctx.outStr = &res.body;
    ctx.options = &options;

    const std::string urlStr(url);
    const std::string ua = std::string("SersifBoard/") + PROJECT_VERSION;
    const std::string accept = "Accept: " + options.acceptHeader;
    struct curl_slist* headers = curl_slist_append(nullptr, accept.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, urlStr.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(options.connectTimeoutMs));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(options.readTimeoutMs));
    curl_easy_setopt(curl, CURLOPT_USERAGENT, ua.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlStreamWrite);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressCb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);

    const CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    res.statusCode = static_cast<int>(code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (ctx.canceled) {
        res.errorMessage = "Canceled";
        return res;
    }
    if (ctx.overflow) {
        res.errorMessage = "Response size exceeded limit";
        return res;
    }
    if (rc != CURLE_OK) {
        res.errorMessage = curl_easy_strerror(rc);
        return res;
    }
    if (res.statusCode != 200) {
        res.errorMessage = "HTTP " + std::to_string(res.statusCode);
        return res;
    }
    res.ok = true;
    return res;

#else
    // Fallback to curl CLI on POSIX without libcurl
    const fs::path tmpPath = fs::temp_directory_path() / ("sersif_http_" + std::to_string(g_get_monotonic_time()));
    HttpRequestOptions dlOpts = options;
    dlOpts.computeSha256 = false;
    const auto dl = downloadToFile(url, tmpPath, dlOpts);
    res.statusCode = dl.statusCode;
    if (!dl.ok) {
        res.errorMessage = dl.errorMessage;
        std::error_code ec;
        fs::remove(tmpPath, ec);
        return res;
    }
    std::ifstream ifs(tmpPath, std::ios::binary);
    res.body.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();
    std::error_code ec;
    fs::remove(tmpPath, ec);
    res.ok = true;
    return res;
#endif
}

HttpDownloadResult HttpClient::downloadToFile(std::string_view url, const fs::path& destPath,
                                              const HttpRequestOptions& options) {
    HttpDownloadResult res;
    if (isLocalPathOrFileUrl(url)) {
        if (!options.allowFileUrl) {
            res.errorMessage = "Unsupported URL scheme";
            return res;
        }
        return copyLocalFileWithHash(url, destPath, options);
    }
    if (!isHttpScheme(url)) {
        res.errorMessage = "Unsupported URL scheme";
        return res;
    }

    std::error_code ec;
    if (!destPath.parent_path().empty()) {
        fs::create_directories(destPath.parent_path(), ec);
    }

#ifdef _WIN32
    WinHttpHandle session, connect, request;
    uint64_t totalExpected = 0;
    if (!openWinHttpRequest(url, options, session, connect, request, res.statusCode, totalExpected, res.errorMessage)) {
        return res;
    }
    if (totalExpected > 0 && totalExpected > options.maxBytes) {
        res.errorMessage = "File size exceeded limit";
        return res;
    }

    std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        res.errorMessage = "Failed to open destination file";
        return res;
    }

    GChecksum* cs = options.computeSha256 ? g_checksum_new(G_CHECKSUM_SHA256) : nullptr;
    std::array<char, 65536> buf{};
    uint64_t written = 0;

    for (;;) {
        if (options.cancelToken && options.cancelToken->load()) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.canceled = true;
            res.errorMessage = "Download canceled";
            return res;
        }
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.errorMessage = "Read query error (" + std::to_string(GetLastError()) + ")";
            return res;
        }
        if (available == 0) {
            break;
        }
        DWORD toRead = std::min<DWORD>(available, static_cast<DWORD>(buf.size()));
        DWORD readBytes = 0;
        if (!WinHttpReadData(request, buf.data(), toRead, &readBytes)) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.errorMessage = "Read data error (" + std::to_string(GetLastError()) + ")";
            return res;
        }
        if (readBytes == 0) {
            break;
        }
        if (written + static_cast<uint64_t>(readBytes) > options.maxBytes) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.errorMessage = "File size exceeded limit";
            return res;
        }
        ofs.write(buf.data(), static_cast<std::streamsize>(readBytes));
        if (!ofs.good()) {
            if (cs) {
                g_checksum_free(cs);
            }
            ofs.close();
            fs::remove(destPath, ec);
            res.errorMessage = "Disk write failed";
            return res;
        }
        if (cs) {
            g_checksum_update(cs, reinterpret_cast<const guchar*>(buf.data()), static_cast<gssize>(readBytes));
        }
        written += static_cast<uint64_t>(readBytes);
        if (options.onProgress) {
            options.onProgress(written, totalExpected);
        }
    }
    ofs.close();
    if (cs) {
        res.sha256Hex = g_checksum_get_string(cs);
        g_checksum_free(cs);
    }
    res.ok = true;
    res.bytesWritten = written;
    return res;

#elif defined(HAVE_LIBCURL)
    std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        res.errorMessage = "Failed to open destination file";
        return res;
    }
    CURL* curl = curl_easy_init();
    if (!curl) {
        ofs.close();
        fs::remove(destPath, ec);
        res.errorMessage = "curl_easy_init failed";
        return res;
    }

    GChecksum* cs = options.computeSha256 ? g_checksum_new(G_CHECKSUM_SHA256) : nullptr;
    CurlStreamCtx ctx;
    ctx.outFile = &ofs;
    ctx.checksum = cs;
    ctx.options = &options;

    const std::string urlStr(url);
    const std::string ua = std::string("SersifBoard/") + PROJECT_VERSION;
    curl_easy_setopt(curl, CURLOPT_URL, urlStr.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(options.connectTimeoutMs));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(options.readTimeoutMs));
    curl_easy_setopt(curl, CURLOPT_USERAGENT, ua.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlStreamWrite);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressCb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);

    const CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    res.statusCode = static_cast<int>(code);
    curl_easy_cleanup(curl);
    ofs.close();

    if (ctx.canceled || ctx.overflow || rc != CURLE_OK || res.statusCode != 200) {
        if (cs) {
            g_checksum_free(cs);
        }
        fs::remove(destPath, ec);
        res.canceled = ctx.canceled;
        if (ctx.canceled) {
            res.errorMessage = "Download canceled";
        } else if (ctx.overflow) {
            res.errorMessage = "File size exceeded limit";
        } else if (rc != CURLE_OK) {
            res.errorMessage = curl_easy_strerror(rc);
        } else {
            res.errorMessage = "HTTP " + std::to_string(res.statusCode);
        }
        return res;
    }
    if (cs) {
        res.sha256Hex = g_checksum_get_string(cs);
        g_checksum_free(cs);
    }
    res.ok = true;
    res.bytesWritten = ctx.written;
    return res;

#else
    gchar* curlProg = g_find_program_in_path("curl");
    if (!curlProg) {
        res.errorMessage = "curl executable not found";
        return res;
    }
    const auto u8Dest = destPath.u8string();
    const std::string destStr(reinterpret_cast<const char*>(u8Dest.data()), u8Dest.size());
    const std::string urlStr(url);
    GError* err = nullptr;
    GSubprocess* proc = g_subprocess_new(G_SUBPROCESS_FLAGS_STDERR_PIPE, &err, curlProg, "-fsSL", "-o", destStr.c_str(),
                                         "--", urlStr.c_str(), nullptr);
    g_free(curlProg);
    if (!proc) {
        res.errorMessage = err ? err->message : "Failed to spawn curl";
        if (err) {
            g_error_free(err);
        }
        return res;
    }
    const gboolean ok = g_subprocess_wait_check(proc, nullptr, &err);
    g_object_unref(proc);
    if (!ok) {
        res.errorMessage = err ? err->message : "curl download failed";
        if (err) {
            g_error_free(err);
        }
        fs::remove(destPath, ec);
        return res;
    }
    res.statusCode = 200;
    res.bytesWritten = fs::exists(destPath, ec) ? fs::file_size(destPath, ec) : 0ULL;
    if (options.computeSha256) {
        GChecksum* cs = g_checksum_new(G_CHECKSUM_SHA256);
        std::ifstream ifs(destPath, std::ios::binary);
        std::array<char, 65536> buf{};
        while (ifs.good()) {
            ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            const auto got = ifs.gcount();
            if (got > 0) {
                g_checksum_update(cs, reinterpret_cast<const guchar*>(buf.data()), static_cast<gssize>(got));
            }
        }
        res.sha256Hex = g_checksum_get_string(cs);
        g_checksum_free(cs);
    }
    res.ok = true;
    return res;
#endif
}

}  // namespace srb::net

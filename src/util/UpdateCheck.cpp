#include "util/UpdateCheck.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <system_error>
#include <vector>

#include "config.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#ifdef HAVE_LIBCURL
#include <curl/curl.h>
#else
#include <gio/gio.h>
#include <glib.h>
#endif
#endif

namespace srb::update {

namespace {

constexpr size_t MAX_RESPONSE_BYTES = 512U * 1024U;

std::string_view trimAsciiWhitespace(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool isAllAsciiDigits(std::string_view sv) {
    if (sv.empty()) {
        return false;
    }
    for (char ch: sv) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

bool parseNonNegativeInt(std::string_view sv, int& out) {
    if (!isAllAsciiDigits(sv)) {
        return false;
    }
    int value = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    if (ec != std::errc{} || ptr != sv.data() + sv.size() || value < 0) {
        return false;
    }
    out = value;
    return true;
}

std::vector<std::string_view> splitDots(std::string_view sv) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (start <= sv.size()) {
        const size_t dot = sv.find('.', start);
        if (dot == std::string_view::npos) {
            parts.push_back(sv.substr(start));
            break;
        }
        parts.push_back(sv.substr(start, dot - start));
        start = dot + 1;
    }
    return parts;
}

int compareNumericStrings(std::string_view a, std::string_view b) {
    while (a.size() > 1 && a.front() == '0') {
        a.remove_prefix(1);
    }
    while (b.size() > 1 && b.front() == '0') {
        b.remove_prefix(1);
    }
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    if (a == b) {
        return 0;
    }
    return a < b ? -1 : 1;
}

std::string normalizeDisplayVersion(std::string_view tag) {
    tag = trimAsciiWhitespace(tag);
    if (tag.size() >= 2 && (tag.front() == 'v' || tag.front() == 'V') &&
        std::isdigit(static_cast<unsigned char>(tag[1]))) {
        tag.remove_prefix(1);
    }
    return std::string(tag);
}

void appendCodePointUtf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

class JsonCursor {
public:
    explicit JsonCursor(std::string_view input): data(input) {}

    void skipWhitespace() {
        while (pos < data.size()) {
            const char c = data[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos;
            } else {
                break;
            }
        }
    }

    bool eof() const { return pos >= data.size(); }

    char peek() const { return pos < data.size() ? data[pos] : '\0'; }

    bool consume(char expected) {
        skipWhitespace();
        if (pos < data.size() && data[pos] == expected) {
            ++pos;
            return true;
        }
        return false;
    }

    bool parseString(std::string& out) {
        skipWhitespace();
        if (pos >= data.size() || data[pos] != '"') {
            return false;
        }
        ++pos;
        out.clear();

        while (pos < data.size()) {
            const char c = data[pos++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20U) {
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos >= data.size()) {
                return false;
            }
            const char esc = data[pos++];
            switch (esc) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4(cp)) {
                        return false;
                    }
                    if (cp >= 0xD800U && cp <= 0xDBFFU) {
                        if (pos + 6 <= data.size() && data[pos] == '\\' && data[pos + 1] == 'u') {
                            pos += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low) || low < 0xDC00U || low > 0xDFFFU) {
                                return false;
                            }
                            cp = 0x10000U + (((cp - 0xD800U) << 10U) | (low - 0xDC00U));
                        } else {
                            return false;
                        }
                    } else if (cp >= 0xDC00U && cp <= 0xDFFFU) {
                        return false;
                    }
                    appendCodePointUtf8(cp, out);
                    break;
                }
                default:
                    return false;
            }
        }
        return false;
    }

    bool parseBool(bool& out) {
        skipWhitespace();
        if (data.substr(pos, 4) == "true" && !isIdentCont(pos + 4)) {
            pos += 4;
            out = true;
            return true;
        }
        if (data.substr(pos, 5) == "false" && !isIdentCont(pos + 5)) {
            pos += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool parseNull() {
        skipWhitespace();
        if (data.substr(pos, 4) == "null" && !isIdentCont(pos + 4)) {
            pos += 4;
            return true;
        }
        return false;
    }

    bool skipValue(int depth = 0) {
        if (depth > 64) {
            return false;
        }
        skipWhitespace();
        if (pos >= data.size()) {
            return false;
        }
        const char c = data[pos];
        if (c == '"') {
            std::string dummy;
            return parseString(dummy);
        }
        if (c == '{') {
            ++pos;
            skipWhitespace();
            if (peek() == '}') {
                ++pos;
                return true;
            }
            while (true) {
                std::string key;
                if (!parseString(key)) {
                    return false;
                }
                if (!consume(':')) {
                    return false;
                }
                if (!skipValue(depth + 1)) {
                    return false;
                }
                skipWhitespace();
                if (peek() == ',') {
                    ++pos;
                    continue;
                }
                if (peek() == '}') {
                    ++pos;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            ++pos;
            skipWhitespace();
            if (peek() == ']') {
                ++pos;
                return true;
            }
            while (true) {
                if (!skipValue(depth + 1)) {
                    return false;
                }
                skipWhitespace();
                if (peek() == ',') {
                    ++pos;
                    continue;
                }
                if (peek() == ']') {
                    ++pos;
                    return true;
                }
                return false;
            }
        }
        if (c == 't' || c == 'f') {
            bool b = false;
            return parseBool(b);
        }
        if (c == 'n') {
            return parseNull();
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return skipNumber();
        }
        return false;
    }

private:
    bool isIdentCont(size_t idx) const {
        if (idx >= data.size()) {
            return false;
        }
        const auto uc = static_cast<unsigned char>(data[idx]);
        return std::isalnum(uc) != 0 || uc == '_';
    }

    bool parseHex4(uint32_t& out) {
        if (pos + 4 > data.size()) {
            return false;
        }
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = data[pos++];
            val <<= 4U;
            if (c >= '0' && c <= '9') {
                val |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                val |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                val |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }
        out = val;
        return true;
    }

    bool skipNumber() {
        if (pos < data.size() && data[pos] == '-') {
            ++pos;
        }
        if (pos >= data.size() || !std::isdigit(static_cast<unsigned char>(data[pos]))) {
            return false;
        }
        if (data[pos] == '0') {
            ++pos;
        } else {
            while (pos < data.size() && std::isdigit(static_cast<unsigned char>(data[pos]))) {
                ++pos;
            }
        }
        if (pos < data.size() && data[pos] == '.') {
            ++pos;
            if (pos >= data.size() || !std::isdigit(static_cast<unsigned char>(data[pos]))) {
                return false;
            }
            while (pos < data.size() && std::isdigit(static_cast<unsigned char>(data[pos]))) {
                ++pos;
            }
        }
        if (pos < data.size() && (data[pos] == 'e' || data[pos] == 'E')) {
            ++pos;
            if (pos < data.size() && (data[pos] == '+' || data[pos] == '-')) {
                ++pos;
            }
            if (pos >= data.size() || !std::isdigit(static_cast<unsigned char>(data[pos]))) {
                return false;
            }
            while (pos < data.size() && std::isdigit(static_cast<unsigned char>(data[pos]))) {
                ++pos;
            }
        }
        return true;
    }

    std::string_view data;
    size_t pos{0};
};

struct HttpFetchResult {
    bool ok{false};
    std::string body;
    std::string errorMessage;
};

#ifdef _WIN32
struct WinHttpHandle {
    HINTERNET handle{nullptr};
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET h): handle(h) {}
    ~WinHttpHandle() {
        if (handle) {
            WinHttpCloseHandle(handle);
        }
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    operator HINTERNET() const { return handle; }
    explicit operator bool() const { return handle != nullptr; }
};

std::wstring utf8ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

HttpFetchResult fetchHttpGet(std::string_view apiUrl) {
    HttpFetchResult res;
    const std::wstring wideUrl = utf8ToWide(apiUrl);
    if (wideUrl.empty()) {
        res.errorMessage = "Invalid request URL";
        return res;
    }

    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.dwSchemeLength = static_cast<DWORD>(-1);
    urlComp.dwHostNameLength = static_cast<DWORD>(-1);
    urlComp.dwUrlPathLength = static_cast<DWORD>(-1);
    urlComp.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &urlComp)) {
        res.errorMessage = "Failed to parse URL";
        return res;
    }
    if (urlComp.nScheme != INTERNET_SCHEME_HTTPS && urlComp.nScheme != INTERNET_SCHEME_HTTP) {
        res.errorMessage = "Unsupported URL scheme";
        return res;
    }

    const std::wstring host(urlComp.lpszHostName, urlComp.dwHostNameLength);
    std::wstring path(urlComp.lpszUrlPath, urlComp.dwUrlPathLength);
    if (urlComp.dwExtraInfoLength > 0 && urlComp.lpszExtraInfo != nullptr) {
        path.append(urlComp.lpszExtraInfo, urlComp.dwExtraInfoLength);
    }
    if (path.empty()) {
        path = L"/";
    }

    const std::wstring userAgent = utf8ToWide(std::string("SersifBoard/") + PROJECT_VERSION);
    WinHttpHandle session(WinHttpOpen(userAgent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                      WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        res.errorMessage = "WinHttpOpen failed (" + std::to_string(GetLastError()) + ")";
        return res;
    }

    WinHttpSetTimeouts(session, 5000, 5000, 10000, 10000);

    WinHttpHandle connect(WinHttpConnect(session, host.c_str(), urlComp.nPort, 0));
    if (!connect) {
        res.errorMessage = "WinHttpConnect failed (" + std::to_string(GetLastError()) + ")";
        return res;
    }

    const DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle request(WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!request) {
        res.errorMessage = "WinHttpOpenRequest failed (" + std::to_string(GetLastError()) + ")";
        return res;
    }

    constexpr wchar_t HEADERS[] = L"Accept: application/vnd.github+json\r\n";
    if (!WinHttpSendRequest(request, HEADERS, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        res.errorMessage = "Network error (" + std::to_string(GetLastError()) + ")";
        return res;
    }

    if (!WinHttpReceiveResponse(request, nullptr)) {
        res.errorMessage = "Network receive error (" + std::to_string(GetLastError()) + ")";
        return res;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
        res.errorMessage = "Failed to read HTTP status";
        return res;
    }

    if (statusCode != 200) {
        res.errorMessage = "HTTP " + std::to_string(statusCode);
        return res;
    }

    std::string body;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            res.errorMessage = "Read query error (" + std::to_string(GetLastError()) + ")";
            return res;
        }
        if (available == 0) {
            break;
        }
        if (body.size() + static_cast<size_t>(available) > MAX_RESPONSE_BYTES) {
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
    }

    res.ok = true;
    res.body = std::move(body);
    return res;
}

#elif defined(HAVE_LIBCURL)

struct CurlBuffer {
    std::string data;
    bool overflow{false};
};

size_t curlWriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* buf = static_cast<CurlBuffer*>(userdata);
    const size_t total = size * nmemb;
    if (buf->data.size() + total > MAX_RESPONSE_BYTES) {
        buf->overflow = true;
        return 0;
    }
    buf->data.append(ptr, total);
    return total;
}

HttpFetchResult fetchHttpGet(std::string_view apiUrl) {
    HttpFetchResult res;
    if (apiUrl.rfind("https://", 0) != 0 && apiUrl.rfind("http://", 0) != 0) {
        res.errorMessage = "Unsupported URL scheme";
        return res;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.errorMessage = "curl_easy_init failed";
        return res;
    }

    CurlBuffer buf;
    const std::string urlStr(apiUrl);
    const std::string ua = std::string("SersifBoard/") + PROJECT_VERSION;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/vnd.github+json");

    curl_easy_setopt(curl, CURLOPT_URL, urlStr.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, ua.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);

    const CURLcode rc = curl_easy_perform(curl);
    long statusCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (buf.overflow) {
        res.errorMessage = "Response size exceeded limit";
        return res;
    }
    if (rc != CURLE_OK) {
        res.errorMessage = curl_easy_strerror(rc);
        return res;
    }
    if (statusCode != 200) {
        res.errorMessage = "HTTP " + std::to_string(statusCode);
        return res;
    }

    res.ok = true;
    res.body = std::move(buf.data);
    return res;
}

#else

HttpFetchResult fetchHttpGet(std::string_view apiUrl) {
    HttpFetchResult res;
    if (apiUrl.rfind("https://", 0) != 0 && apiUrl.rfind("http://", 0) != 0) {
        res.errorMessage = "Unsupported URL scheme";
        return res;
    }

    gchar* curlProg = g_find_program_in_path("curl");
    if (!curlProg) {
        res.errorMessage = "curl executable not found";
        return res;
    }

    const std::string uaHeader = std::string("User-Agent: SersifBoard/") + PROJECT_VERSION;
    const std::string urlStr(apiUrl);

    GError* err = nullptr;
    GSubprocess* proc = g_subprocess_new(
            static_cast<GSubprocessFlags>(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE), &err,
            curlProg, "-sS", "-L", "--connect-timeout", "5", "--max-time", "10", "-w", "\n%{http_code}", "-H",
            "Accept: application/vnd.github+json", "-H", uaHeader.c_str(), "--", urlStr.c_str(), nullptr);
    g_free(curlProg);

    if (!proc) {
        res.errorMessage = err ? err->message : "Failed to spawn curl";
        if (err) {
            g_error_free(err);
        }
        return res;
    }

    gchar* stdoutBuf = nullptr;
    gchar* stderrBuf = nullptr;
    const gboolean ok = g_subprocess_communicate_utf8(proc, nullptr, nullptr, &stdoutBuf, &stderrBuf, &err);
    const bool exitedOk = ok && g_subprocess_get_successful(proc);

    if (!exitedOk) {
        if (err) {
            res.errorMessage = err->message;
            g_error_free(err);
        } else if (stderrBuf && stderrBuf[0] != '\0') {
            res.errorMessage = std::string(trimAsciiWhitespace(stderrBuf));
        } else {
            res.errorMessage = "curl request failed";
        }
        g_free(stdoutBuf);
        g_free(stderrBuf);
        g_object_unref(proc);
        return res;
    }

    std::string outStr = stdoutBuf ? std::string(stdoutBuf) : std::string();
    g_free(stdoutBuf);
    g_free(stderrBuf);
    g_object_unref(proc);

    const size_t nlPos = outStr.rfind('\n');
    if (nlPos == std::string::npos) {
        res.errorMessage = "Missing HTTP status";
        return res;
    }
    const std::string_view codeView = trimAsciiWhitespace(std::string_view(outStr).substr(nlPos + 1));
    int statusCode = 0;
    if (!parseNonNegativeInt(codeView, statusCode)) {
        res.errorMessage = "Invalid HTTP status";
        return res;
    }
    if (statusCode != 200) {
        res.errorMessage = "HTTP " + std::to_string(statusCode);
        return res;
    }
    outStr.resize(nlPos);
    if (outStr.size() > MAX_RESPONSE_BYTES) {
        res.errorMessage = "Response size exceeded limit";
        return res;
    }

    res.ok = true;
    res.body = std::move(outStr);
    return res;
}

#endif

}  // namespace

SemanticVersion parseVersion(std::string_view raw) {
    SemanticVersion ver;
    std::string_view s = trimAsciiWhitespace(raw);
    if (s.empty()) {
        return ver;
    }

    if (s.front() == 'v' || s.front() == 'V') {
        s.remove_prefix(1);
    }
    if (s.empty()) {
        return ver;
    }

    if (const size_t plusPos = s.find('+'); plusPos != std::string_view::npos) {
        const std::string_view meta = s.substr(plusPos + 1);
        if (meta.empty()) {
            return ver;
        }
        ver.buildMeta = std::string(meta);
        s = s.substr(0, plusPos);
    }

    const size_t tildePos = s.find('~');
    const size_t dashPos = s.find('-');
    const size_t sepPos = std::min(tildePos, dashPos);
    if (sepPos != std::string_view::npos) {
        const std::string_view pre = s.substr(sepPos + 1);
        if (pre.empty()) {
            return ver;
        }
        ver.prerelease = std::string(pre);
        s = s.substr(0, sepPos);
    }

    const auto parts = splitDots(s);
    if (parts.size() < 2 || parts.size() > 3) {
        return ver;
    }

    if (!parseNonNegativeInt(parts[0], ver.major) || !parseNonNegativeInt(parts[1], ver.minor)) {
        return SemanticVersion{};
    }
    if (parts.size() == 3) {
        if (!parseNonNegativeInt(parts[2], ver.patch)) {
            return SemanticVersion{};
        }
    } else {
        ver.patch = 0;
    }

    ver.valid = true;
    return ver;
}

int compareVersions(const SemanticVersion& a, const SemanticVersion& b) {
    if (a.major != b.major) {
        return a.major < b.major ? -1 : 1;
    }
    if (a.minor != b.minor) {
        return a.minor < b.minor ? -1 : 1;
    }
    if (a.patch != b.patch) {
        return a.patch < b.patch ? -1 : 1;
    }

    if (a.prerelease.empty() && b.prerelease.empty()) {
        return 0;
    }
    if (a.prerelease.empty()) {
        return 1;
    }
    if (b.prerelease.empty()) {
        return -1;
    }

    const auto segsA = splitDots(a.prerelease);
    const auto segsB = splitDots(b.prerelease);
    const size_t shared = std::min(segsA.size(), segsB.size());

    for (size_t i = 0; i < shared; ++i) {
        const std::string_view sa = segsA[i];
        const std::string_view sb = segsB[i];
        if (sa == sb) {
            continue;
        }
        if (isAllAsciiDigits(sa) && isAllAsciiDigits(sb)) {
            const int cmp = compareNumericStrings(sa, sb);
            if (cmp != 0) {
                return cmp;
            }
        } else {
            return sa < sb ? -1 : 1;
        }
    }

    if (segsA.size() != segsB.size()) {
        return segsA.size() < segsB.size() ? -1 : 1;
    }
    return 0;
}

bool isNewerVersion(std::string_view currentRaw, std::string_view candidateRaw) {
    const SemanticVersion current = parseVersion(currentRaw);
    const SemanticVersion candidate = parseVersion(candidateRaw);
    if (!current.valid || !candidate.valid) {
        return false;
    }
    return compareVersions(candidate, current) > 0;
}

std::string sanitizeReleaseUrl(std::string_view url) {
    url = trimAsciiWhitespace(url);
    if (url.size() >= GITHUB_REPO_HTML_PREFIX.size() &&
        url.substr(0, GITHUB_REPO_HTML_PREFIX.size()) == GITHUB_REPO_HTML_PREFIX) {
        for (char c: url) {
            if (std::isspace(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) < 0x20U) {
                return std::string(GITHUB_RELEASES_PAGE_URL);
            }
        }
        return std::string(url);
    }
    return std::string(GITHUB_RELEASES_PAGE_URL);
}

std::optional<GitHubReleaseInfo> parseGitHubLatestReleaseJson(std::string_view json) {
    JsonCursor cursor(json);
    if (!cursor.consume('{')) {
        return std::nullopt;
    }

    GitHubReleaseInfo info;
    cursor.skipWhitespace();
    if (cursor.peek() == '}') {
        return std::nullopt;
    }

    while (true) {
        std::string key;
        if (!cursor.parseString(key)) {
            return std::nullopt;
        }
        if (!cursor.consume(':')) {
            return std::nullopt;
        }

        if (key == "tag_name") {
            cursor.skipWhitespace();
            if (cursor.peek() == 'n') {
                if (!cursor.parseNull()) {
                    return std::nullopt;
                }
                info.tagName.clear();
            } else if (!cursor.parseString(info.tagName)) {
                return std::nullopt;
            }
        } else if (key == "name") {
            cursor.skipWhitespace();
            if (cursor.peek() == 'n') {
                if (!cursor.parseNull()) {
                    return std::nullopt;
                }
                info.releaseName.clear();
            } else if (!cursor.parseString(info.releaseName)) {
                return std::nullopt;
            }
        } else if (key == "html_url") {
            cursor.skipWhitespace();
            if (cursor.peek() == 'n') {
                if (!cursor.parseNull()) {
                    return std::nullopt;
                }
                info.htmlUrl.clear();
            } else if (!cursor.parseString(info.htmlUrl)) {
                return std::nullopt;
            }
        } else if (key == "draft") {
            if (!cursor.parseBool(info.draft)) {
                return std::nullopt;
            }
        } else if (key == "prerelease") {
            if (!cursor.parseBool(info.prerelease)) {
                return std::nullopt;
            }
        } else {
            if (!cursor.skipValue(1)) {
                return std::nullopt;
            }
        }

        cursor.skipWhitespace();
        if (cursor.peek() == ',') {
            cursor.consume(',');
            continue;
        }
        if (cursor.peek() == '}') {
            cursor.consume('}');
            break;
        }
        return std::nullopt;
    }

    cursor.skipWhitespace();
    if (!cursor.eof()) {
        return std::nullopt;
    }

    if (trimAsciiWhitespace(info.tagName).empty()) {
        return std::nullopt;
    }
    info.htmlUrl = sanitizeReleaseUrl(info.htmlUrl);
    return info;
}

UpdateCheckResult evaluateReleaseResponse(std::string_view currentVersion, std::string_view json) {
    UpdateCheckResult res;
    res.currentVersion = std::string(trimAsciiWhitespace(currentVersion));
    res.releaseUrl = std::string(GITHUB_RELEASES_PAGE_URL);

    auto parsed = parseGitHubLatestReleaseJson(json);
    if (!parsed) {
        res.status = UpdateStatus::NetworkOrParseError;
        res.errorMessage = "Invalid release metadata";
        return res;
    }

    res.latestVersion = normalizeDisplayVersion(parsed->tagName);
    res.releaseUrl = parsed->htmlUrl;
    res.releaseName = parsed->releaseName.empty() ? parsed->tagName : parsed->releaseName;

    if (parsed->draft || parsed->prerelease) {
        res.status = UpdateStatus::SkippedPrereleaseOrDraft;
        return res;
    }

    const auto candidateVer = parseVersion(parsed->tagName);
    if (!candidateVer.valid) {
        res.status = UpdateStatus::NetworkOrParseError;
        res.errorMessage = "Unrecognized release version tag";
        return res;
    }

    const auto currentVer = parseVersion(res.currentVersion);
    if (!candidateVer.prerelease.empty() && currentVer.valid && currentVer.prerelease.empty()) {
        res.status = UpdateStatus::SkippedPrereleaseOrDraft;
        return res;
    }

    if (isNewerVersion(res.currentVersion, parsed->tagName)) {
        res.status = UpdateStatus::UpdateAvailable;
    } else {
        res.status = UpdateStatus::UpToDate;
    }
    return res;
}

UpdateCheckResult fetchLatestReleaseResult(std::string_view currentVersion, std::string_view apiUrl) {
    const HttpFetchResult http = fetchHttpGet(apiUrl);
    if (!http.ok) {
        UpdateCheckResult res;
        res.status = UpdateStatus::NetworkOrParseError;
        res.currentVersion = std::string(trimAsciiWhitespace(currentVersion));
        res.releaseUrl = std::string(GITHUB_RELEASES_PAGE_URL);
        res.errorMessage = http.errorMessage;
        return res;
    }
    return evaluateReleaseResponse(currentVersion, http.body);
}

}  // namespace srb::update

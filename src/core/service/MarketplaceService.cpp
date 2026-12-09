#include "MarketplaceService.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>
#include <utility>

#include <curl/curl.h>
#include <glib.h>
#include <json/json.h>
#include <zip.h>

#ifdef _WIN32
#include <windows.h>
#endif

namespace sersif::service {
namespace {

struct HttpDownload {
    bool ok = false;
    long statusCode = 0;
    std::string body;
    std::string error;
};

size_t curlWriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    const size_t total = size * nmemb;
    auto* out = static_cast<std::string*>(userp);
    out->append(static_cast<const char*>(contents), total);
    return total;
}

bool isHttpUrl(const std::string& s) {
    return s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0;
}

std::string resolveRelativeUrl(const std::string& baseUrl, const std::string& rel) {
    if (rel.empty() || isHttpUrl(rel) || rel.rfind("file://", 0) == 0) {
        return rel;
    }
    if (isHttpUrl(baseUrl)) {
        size_t slash = baseUrl.find_last_of('/');
        if (slash != std::string::npos) {
            return baseUrl.substr(0, slash + 1) + rel;
        }
        return baseUrl + "/" + rel;
    }
    std::error_code ec;
    fs::path basePath = fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(baseUrl.data()), baseUrl.size()));
    fs::path dir = fs::is_directory(basePath, ec) ? basePath : basePath.parent_path();
    fs::path combined = (dir / fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(rel.data()), rel.size())))
                                .lexically_normal();
    auto u8 = combined.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::string findLocalMarketplaceFallback() {
    std::vector<fs::path> probeRoots;
    std::error_code ec;

#ifdef _WIN32
    wchar_t exeBuf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        fs::path exeDir = fs::path(std::wstring(exeBuf, n)).parent_path();
        fs::path cur = exeDir;
        for (int i = 0; i < 5 && !cur.empty(); ++i) {
            probeRoots.push_back(cur / "sersif-marketplace" / "catalog.json");
            cur = cur.parent_path();
        }
    }
#endif
    fs::path cwd = fs::current_path(ec);
    for (int i = 0; i < 4 && !cwd.empty(); ++i) {
        probeRoots.push_back(cwd / "sersif-marketplace" / "catalog.json");
        cwd = cwd.parent_path();
    }
    if (const char* home = g_get_home_dir()) {
        fs::path hp(std::u8string_view(reinterpret_cast<const char8_t*>(home), std::char_traits<char>::length(home)));
        probeRoots.push_back(hp / "Desktop" / "project" / "sersif-marketplace" / "catalog.json");
    }

    for (const auto& candidate: probeRoots) {
        if (fs::is_regular_file(candidate, ec)) {
            auto u8 = candidate.lexically_normal().u8string();
            return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
        }
    }
    return {};
}

bool isLocalhostUrl(const std::string& url) {
    return url.empty() || url.find("127.0.0.1") != std::string::npos || url.find("localhost") != std::string::npos;
}

HttpDownload fetchBytes(const std::string& urlOrPath) {
    HttpDownload res;
    if (urlOrPath.empty()) {
        res.error = "URL vide";
        return res;
    }

    // Direct local filesystem fallback when user points to a local folder or catalog.json path
    if (!isHttpUrl(urlOrPath) && urlOrPath.rfind("file://", 0) != 0) {
        fs::path p(std::u8string_view(reinterpret_cast<const char8_t*>(urlOrPath.data()), urlOrPath.size()));
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            p /= "catalog.json";
        }
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) {
            res.error = "Fichier local introuvable : " + urlOrPath;
            return res;
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        res.body = oss.str();
        res.ok = true;
        res.statusCode = 200;
        return res;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.error = "Initialisation libcurl impossible";
        return res;
    }

    curl_easy_setopt(curl, CURLOPT_URL, urlOrPath.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "SersifBoard-Marketplace/1.0");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode code = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &res.statusCode);
    if (code != CURLE_OK) {
        res.error = curl_easy_strerror(code);
    } else if (isHttpUrl(urlOrPath) && (res.statusCode < 200 || res.statusCode >= 300)) {
        res.error = "HTTP " + std::to_string(res.statusCode);
    } else {
        res.ok = true;
    }
    curl_easy_cleanup(curl);
    return res;
}

bool isSafeRelativeArchivePath(const std::string& entryName, fs::path& relOut) {
    if (entryName.empty() || entryName[0] == '/' || entryName[0] == '\\') {
        return false;
    }
    if (entryName.size() >= 2 && entryName[1] == ':') {
        return false;
    }
    fs::path p(std::u8string_view(reinterpret_cast<const char8_t*>(entryName.data()), entryName.size()));
    p = p.lexically_normal();
    for (const auto& part: p) {
        if (part == "..") {
            return false;
        }
    }
    relOut = p;
    return !relOut.empty();
}

bool extractZipBuffer(const std::string& zipBytes, const fs::path& destDir, std::string& errOut) {
    if (zipBytes.empty()) {
        errOut = "Archive .zip vide";
        return false;
    }

    zip_error_t zerr{};
    zip_error_init(&zerr);
    zip_source_t* src = zip_source_buffer_create(zipBytes.data(), static_cast<zip_uint64_t>(zipBytes.size()), 0, &zerr);
    if (!src) {
        errOut = zip_error_strerror(&zerr);
        zip_error_fini(&zerr);
        return false;
    }

    zip_t* za = zip_open_from_source(src, ZIP_RDONLY, &zerr);
    if (!za) {
        errOut = zip_error_strerror(&zerr);
        zip_source_free(src);
        zip_error_fini(&zerr);
        return false;
    }
    zip_error_fini(&zerr);

    std::error_code ec;
    fs::remove_all(destDir, ec);
    fs::create_directories(destDir, ec);
    if (ec) {
        errOut = "Impossible de créer le dossier d'installation : " + ec.message();
        zip_close(za);
        return false;
    }

    const zip_int64_t numEntries = zip_get_num_entries(za, 0);
    for (zip_int64_t i = 0; i < numEntries; ++i) {
        zip_stat_t st{};
        if (zip_stat_index(za, static_cast<zip_uint64_t>(i), 0, &st) != 0 || !(st.valid & ZIP_STAT_NAME)) {
            continue;
        }

        std::string rawName = st.name;
        if (rawName.empty()) {
            continue;
        }
        const bool isDir = rawName.back() == '/' || rawName.back() == '\\';
        while (!rawName.empty() && (rawName.back() == '/' || rawName.back() == '\\')) {
            rawName.pop_back();
        }
        if (rawName.empty()) {
            continue;
        }

        fs::path relPath;
        if (!isSafeRelativeArchivePath(rawName, relPath)) {
            errOut = "Chemin non sécurisé dans l'archive : " + std::string(st.name);
            zip_close(za);
            return false;
        }

        fs::path outPath = destDir / relPath;
        if (isDir) {
            fs::create_directories(outPath, ec);
            continue;
        }

        fs::create_directories(outPath.parent_path(), ec);
        zip_file_t* zf = zip_fopen_index(za, static_cast<zip_uint64_t>(i), 0);
        if (!zf) {
            errOut = "Impossible de lire le fichier dans l'archive : " + rawName;
            zip_close(za);
            return false;
        }

        std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            zip_fclose(zf);
            zip_close(za);
            errOut = "Impossible d'écrire : " + rawName;
            return false;
        }

        char buf[8192];
        zip_int64_t n = 0;
        while ((n = zip_fread(zf, buf, sizeof(buf))) > 0) {
            ofs.write(buf, static_cast<std::streamsize>(n));
        }
        ofs.close();
        zip_fclose(zf);
        if (n < 0) {
            zip_close(za);
            errOut = "Erreur de décompression sur : " + rawName;
            return false;
        }
    }

    zip_close(za);
    return true;
}

}  // namespace

struct MarketplaceService::Impl {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::function<void()>> queue;
    bool started = false;
    bool stopRequested = false;
    std::thread worker;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);

    void ensureStarted() {
        if (started) {
            return;
        }
        curl_global_init(CURL_GLOBAL_DEFAULT);
        started = true;
        worker = std::thread([this]() {
            while (true) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    cv.wait(lock, [this]() { return stopRequested || !queue.empty(); });
                    if (stopRequested) {
                        return;
                    }
                    task = std::move(queue.front());
                    queue.pop_front();
                }
                if (task) {
                    task();
                }
            }
        });
    }
};

MarketplaceService::MarketplaceService(): impl(std::make_unique<Impl>()) {}

MarketplaceService::~MarketplaceService() {
    if (this->impl) {
        this->impl->alive->store(false);
        std::thread toJoin;
        {
            std::lock_guard<std::mutex> lock(this->impl->mutex);
            this->impl->stopRequested = true;
            this->impl->queue.clear();
            toJoin = std::move(this->impl->worker);
        }
        this->impl->cv.notify_all();
        if (toJoin.joinable()) {
            toJoin.join();
        }
    }
}

void MarketplaceService::dispatchToMainLoop(std::function<void()> fn) {
    struct IdlePayload {
        std::weak_ptr<std::atomic<bool>> alive;
        std::function<void()> fn;
    };
    auto* payload = new IdlePayload{this->impl->alive, std::move(fn)};
    g_idle_add(
            [](gpointer data) -> gboolean {
                auto* p = static_cast<IdlePayload*>(data);
                if (auto flag = p->alive.lock()) {
                    if (flag->load() && p->fn) {
                        p->fn();
                    }
                }
                delete p;
                return G_SOURCE_REMOVE;
            },
            payload);
}

void MarketplaceService::enqueueTask(std::function<void()> task) {
    std::lock_guard<std::mutex> lock(this->impl->mutex);
    if (this->impl->stopRequested) {
        return;
    }
    this->impl->ensureStarted();
    this->impl->queue.push_back(std::move(task));
    this->impl->cv.notify_one();
}

void MarketplaceService::fetchCatalogAsync(std::string catalogUrl, fs::path iconCacheDir, CatalogCallback cb) {
    enqueueTask([this, catalogUrl = std::move(catalogUrl), iconCacheDir = std::move(iconCacheDir),
                 cb = std::move(cb)]() mutable {
        MarketplaceCatalogResult out;

        std::string resolvedCatalog = catalogUrl;
        if (isHttpUrl(resolvedCatalog) && resolvedCatalog.find(".json") == std::string::npos) {
            if (resolvedCatalog.back() != '/') {
                resolvedCatalog.push_back('/');
            }
            resolvedCatalog += "catalog.json";
        }

        HttpDownload dl = fetchBytes(resolvedCatalog);
        if (!dl.ok && isLocalhostUrl(catalogUrl)) {
            std::string localFallback = findLocalMarketplaceFallback();
            if (!localFallback.empty()) {
                HttpDownload localDl = fetchBytes(localFallback);
                if (localDl.ok) {
                    dl = std::move(localDl);
                    resolvedCatalog = std::move(localFallback);
                }
            }
        }
        if (!dl.ok) {
            out.errorMessage = "Impossible de joindre le Marketplace (" + dl.error + ")";
            if (cb) {
                dispatchToMainLoop([cb = std::move(cb), out = std::move(out)]() mutable { cb(std::move(out)); });
            }
            return;
        }

        Json::CharReaderBuilder rb;
        Json::Value root;
        std::string errs;
        std::istringstream iss(dl.body);
        if (!Json::parseFromStream(rb, iss, &root, &errs) || !root.isObject()) {
            out.errorMessage = "Catalogue JSON invalide : " + errs;
            if (cb) {
                dispatchToMainLoop([cb = std::move(cb), out = std::move(out)]() mutable { cb(std::move(out)); });
            }
            return;
        }

        out.marketplaceTitle = root.get("marketplace", "Sersif Marketplace").asString();
        const Json::Value& arr = root["extensions"];
        if (arr.isArray()) {
            std::error_code ec;
            if (!iconCacheDir.empty()) {
                fs::create_directories(iconCacheDir, ec);
            }

            for (const Json::Value& item: arr) {
                if (!item.isObject()) {
                    continue;
                }
                MarketplaceExtension ext;
                ext.id = item.get("id", "").asString();
                ext.name = item.get("name", ext.id).asString();
                ext.version = item.get("version", "1.0.0").asString();
                ext.category = item.get("category", "Autre").asString();
                ext.author = item.get("author", "Sersif Académie").asString();
                ext.description = item.get("description", "").asString();
                ext.overview = item.get("overview", "").asString();
                ext.usage = item.get("usage", "").asString();
                const Json::Value& feats = item["features"];
                if (feats.isArray()) {
                    for (const auto& f: feats) {
                        ext.features.push_back(f.asString());
                    }
                }
                ext.downloads = item.get("downloads", 0).asInt();
                ext.rating = item.get("rating", 0.0).asDouble();
                ext.sizeBytes = item.get("sizeBytes", 0).asUInt64();
                ext.sha256 = item.get("sha256", "").asString();
                ext.packageUrl = resolveRelativeUrl(resolvedCatalog, item.get("packageUrl", "").asString());
                ext.iconUrl = resolveRelativeUrl(resolvedCatalog, item.get("icon", "").asString());
                ext.previewImageUrl = resolveRelativeUrl(resolvedCatalog, item.get("previewImage", "").asString());
                ext.readmeUrl = resolveRelativeUrl(resolvedCatalog, item.get("readmeUrl", "").asString());

                const Json::Value& tags = item["tags"];
                if (tags.isArray()) {
                    for (const auto& t: tags) {
                        ext.tags.push_back(t.asString());
                    }
                }

                // Cache icon & preview image locally in background if provided
                if (!ext.iconUrl.empty() && !iconCacheDir.empty() && !ext.id.empty()) {
                    fs::path iconPath = iconCacheDir / (ext.id + ".svg");
                    HttpDownload icoDl = fetchBytes(ext.iconUrl);
                    if (icoDl.ok && !icoDl.body.empty()) {
                        std::ofstream ofs(iconPath, std::ios::binary | std::ios::trunc);
                        if (ofs) {
                            ofs.write(icoDl.body.data(), static_cast<std::streamsize>(icoDl.body.size()));
                            auto u8 = iconPath.u8string();
                            ext.localIconPath.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
                        }
                    }
                }

                if (!ext.previewImageUrl.empty() && !iconCacheDir.empty() && !ext.id.empty()) {
                    fs::path prevPath = iconCacheDir / (ext.id + "-preview.svg");
                    HttpDownload prevDl = fetchBytes(ext.previewImageUrl);
                    if (prevDl.ok && !prevDl.body.empty()) {
                        std::ofstream ofs(prevPath, std::ios::binary | std::ios::trunc);
                        if (ofs) {
                            ofs.write(prevDl.body.data(), static_cast<std::streamsize>(prevDl.body.size()));
                            auto u8 = prevPath.u8string();
                            ext.localPreviewPath.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
                        }
                    }
                }

                if (!ext.readmeUrl.empty()) {
                    HttpDownload mdDl = fetchBytes(ext.readmeUrl);
                    if (mdDl.ok && !mdDl.body.empty()) {
                        ext.readmeMarkdown = std::move(mdDl.body);
                    }
                }

                if (!ext.id.empty() && !ext.packageUrl.empty()) {
                    out.extensions.push_back(std::move(ext));
                }
            }
        }

        out.ok = true;
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), out = std::move(out)]() mutable { cb(std::move(out)); });
        }
    });
}

void MarketplaceService::installExtensionAsync(MarketplaceExtension ext, fs::path targetPluginDir, InstallCallback cb) {
    enqueueTask([this, ext = std::move(ext), targetPluginDir = std::move(targetPluginDir),
                 cb = std::move(cb)]() mutable {
        MarketplaceInstallResult res;
        res.extensionId = ext.id;
        res.installedDir = targetPluginDir;

        HttpDownload dl = fetchBytes(ext.packageUrl);
        if (!dl.ok) {
            res.errorMessage = "Téléchargement échoué (" + dl.error + ")";
            if (cb) {
                dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
            }
            return;
        }

        std::string err;
        if (!extractZipBuffer(dl.body, targetPluginDir, err)) {
            res.errorMessage = err;
            if (cb) {
                dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
            }
            return;
        }

        res.ok = true;
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

}  // namespace sersif::service

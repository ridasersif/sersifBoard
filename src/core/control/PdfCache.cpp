#include "PdfCache.h"

#include <algorithm>  // for max, clamp, remove_if
#include <cmath>      // for ceil, abs
#include <cstdio>     // for size_t
#include <memory>     // for shared_ptr, make_unique
#include <string>     // for string
#include <utility>    // for move

#include <glib.h>  // for g_warning

#include "control/settings/Settings.h"  // for Settings
#include "pdf/base/SrbPdfDocument.h"    // for SrbPdfDocument
#include "util/Assert.h"                // for srb_assert
#include "util/i18n.h"                  // for _
#include "util/safe_casts.h"            // for as_unsigned, ceil_cast

class PdfCacheEntry {
public:
    PdfCacheEntry(size_t pdfPageNo, double renderedZoom, double deviceScaleX, double deviceScaleY, bool fromPrefetch,
                  int deviceWidth, int deviceHeight, srb::util::CairoSurfaceSPtr surface, size_t memoryBytes):
            pdfPageNo(pdfPageNo),
            renderedZoom(renderedZoom),
            deviceScaleX(deviceScaleX),
            deviceScaleY(deviceScaleY),
            fromPrefetch(fromPrefetch),
            deviceWidth(deviceWidth),
            deviceHeight(deviceHeight),
            surface(std::move(surface)),
            memoryBytes(memoryBytes) {}

    ~PdfCacheEntry() = default;

    size_t pdfPageNo = 0;
    double renderedZoom = 1.0;
    double deviceScaleX = 1.0;
    double deviceScaleY = 1.0;
    bool fromPrefetch = false;
    int deviceWidth = 0;
    int deviceHeight = 0;
    srb::util::CairoSurfaceSPtr surface;
    size_t memoryBytes = 0;
};

namespace {

double getPercentZoomChange(double oldZoom, double newZoom) {
    const double averagedZoom = (oldZoom + newZoom) / 2.0;
    if (averagedZoom <= 0.0) {
        return 0.0;
    }
    return std::abs(oldZoom - newZoom) * 100.0 / averagedZoom;
}

bool scaleMatches(double aX, double aY, double bX, double bY) {
    return std::abs(aX - bX) <= 1e-3 && std::abs(aY - bY) <= 1e-3;
}

void paintSurfaceTo(cairo_t* targetCr, cairo_surface_t* srcSurf, double renderedZoom, int deviceW, int deviceH) {
    if (!targetCr || !srcSurf || renderedZoom <= 0.0) {
        return;
    }
    srb::util::CairoSaveGuard guard(targetCr);
    cairo_scale(targetCr, 1.0 / renderedZoom, 1.0 / renderedZoom);
    double cx1 = 0.0;
    double cy1 = 0.0;
    double cx2 = 0.0;
    double cy2 = 0.0;
    cairo_clip_extents(targetCr, &cx1, &cy1, &cx2, &cy2);
    if (cx1 < 0.0 || cy1 < 0.0 || cx2 > static_cast<double>(deviceW) || cy2 > static_cast<double>(deviceH)) {
        cairo_rectangle(targetCr, 0.0, 0.0, static_cast<double>(deviceW), static_cast<double>(deviceH));
        cairo_clip(targetCr);
    }

    cairo_set_source_surface(targetCr, srcSurf, 0.0, 0.0);

    cairo_matrix_t ctm;
    cairo_get_matrix(targetCr, &ctm);
    if (std::abs(ctm.xx - 1.0) < 1e-6 && std::abs(ctm.yy - 1.0) < 1e-6 && std::abs(ctm.xy) < 1e-6 &&
        std::abs(ctm.yx) < 1e-6) {
        double sx = 1.0;
        double sy = 1.0;
        double tx = 1.0;
        double ty = 1.0;
        cairo_surface_get_device_scale(srcSurf, &sx, &sy);
        cairo_surface_get_device_scale(cairo_get_target(targetCr), &tx, &ty);
        if (std::abs(sx - tx) < 1e-6 && std::abs(sy - ty) < 1e-6) {
            cairo_pattern_set_filter(cairo_get_source(targetCr), CAIRO_FILTER_NEAREST);
        }
    }
    cairo_paint(targetCr);
}

PdfRenderPool::Priority toPoolPriority(int priority) {
    if (priority <= 0) {
        return PdfRenderPool::Priority::Urgent;
    }
    if (priority == 1) {
        return PdfRenderPool::Priority::High;
    }
    return PdfRenderPool::Priority::Low;
}

}  // namespace

PdfCache::PdfCache(const SrbPdfDocument& doc, Settings* settings):
        pdfDocument(doc), pool(std::make_unique<PdfRenderPool>(doc)) {
    updateSettings(settings);
}

PdfCache::~PdfCache() {
    if (pool) {
        pool->shutdown();
        pool.reset();
    }
}

void PdfCache::setRefreshThreshold(double threshold) {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    this->zoomRefreshThreshold = threshold;
}

void PdfCache::setMaxSizeUnlocked(size_t newSize) {
    this->maxSize = newSize;
    while (this->data.size() > this->maxSize) {
        this->currentMemoryBytes -= this->data.back()->memoryBytes;
        this->data.pop_back();
    }
}

void PdfCache::setMaxSize(size_t newSize) {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    setMaxSizeUnlocked(newSize);
}

void PdfCache::setMaxMemoryBytes(size_t maxBytes) {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    this->maxMemoryBytes = maxBytes;
    while (!this->data.empty() && this->currentMemoryBytes > this->maxMemoryBytes) {
        this->currentMemoryBytes -= this->data.back()->memoryBytes;
        this->data.pop_back();
    }
}

size_t PdfCache::getMaxMemoryBytes() const {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    return this->maxMemoryBytes;
}

size_t PdfCache::getCurrentMemoryBytes() const {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    return this->currentMemoryBytes;
}

size_t PdfCache::getEntryCount() const {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    return this->data.size();
}

void PdfCache::clear() {
    {
        std::lock_guard<std::mutex> lock(this->renderMutex);
        this->data.clear();
        this->currentMemoryBytes = 0;
        ++this->cacheGeneration;
    }
    if (pool) {
        pool->invalidateGeneration();
    }
}

void PdfCache::setMinRenderZoom(double minZoom) {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    this->minRenderZoom = std::max(0.05, minZoom);
    if (this->maxRenderZoom < this->minRenderZoom) {
        this->maxRenderZoom = this->minRenderZoom;
    }
}

void PdfCache::setMaxRenderZoom(double maxZoom) {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    this->maxRenderZoom = std::max(0.05, maxZoom);
    if (this->minRenderZoom > this->maxRenderZoom) {
        this->minRenderZoom = this->maxRenderZoom;
    }
}

void PdfCache::updateSettings(Settings* settings) {
    if (settings) {
        std::lock_guard<std::mutex> lock(this->renderMutex);
        setMaxSizeUnlocked(as_unsigned(settings->getPdfPageCacheSize()));
        this->zoomRefreshThreshold = settings->getPDFPageRerenderThreshold();
    }
}

void PdfCache::evictAllExcept(const std::unordered_set<size_t>& retainedPdfPages) {
    if (pool) {
        pool->cancelOutsidePages(retainedPdfPages);
    }

    std::lock_guard<std::mutex> lock(this->renderMutex);

    for (auto& entry: this->data) {
        srb_assert(entry);
        if (retainedPdfPages.find(entry->pdfPageNo) == retainedPdfPages.end()) {
            this->currentMemoryBytes -= entry->memoryBytes;
            entry.reset();
        }
    }

    this->data.erase(std::remove(this->data.begin(), this->data.end(), nullptr), this->data.end());
}

void PdfCache::setAutoPrefetchEnabled(bool enabled) {
    this->autoPrefetchEnabled.store(enabled, std::memory_order_release);
}

bool PdfCache::isAutoPrefetchEnabled() const {
    return this->autoPrefetchEnabled.load(std::memory_order_acquire);
}

void PdfCache::prefetchPage(size_t pdfPageNo, double zoom, int priority, double scaleX, double scaleY) {
    prefetchPageInternal(pdfPageNo, zoom, scaleX, scaleY, priority);
}

void PdfCache::prefetchPageInternal(size_t pdfPageNo, double zoom, double scaleX, double scaleY, int priority) {
    if (!pool) {
        return;
    }
    {
        std::lock_guard<std::mutex> docLock(this->docMutex);
        if (!pdfDocument.isLoaded() || pdfPageNo >= pdfDocument.getPageCount()) {
            return;
        }
    }

    const double safeScaleX = scaleX > 0.0 ? scaleX : 1.0;
    const double safeScaleY = scaleY > 0.0 ? scaleY : 1.0;

    double targetZoom = 1.0;
    uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(this->renderMutex);
        if (this->maxSize == 0 || this->maxMemoryBytes == 0) {
            return;
        }
        targetZoom = std::clamp(zoom, this->minRenderZoom, this->maxRenderZoom);
        if (const PdfCacheEntry* entry = lookup(pdfPageNo)) {
            if (getPercentZoomChange(entry->renderedZoom, targetZoom) <= this->zoomRefreshThreshold &&
                scaleMatches(entry->deviceScaleX, entry->deviceScaleY, safeScaleX, safeScaleY)) {
                return;
            }
        }
        gen = this->cacheGeneration;
    }

    pool->submit(pdfPageNo, targetZoom, safeScaleX, safeScaleY, toPoolPriority(priority),
                 [this, gen](const PdfRenderPool::RenderedPageResult& result) {
                     insertRenderedResult(result, gen, true);
                 });
}

void PdfCache::scheduleNeighborsPrefetch(size_t pdfPageNo, double zoom, double scaleX, double scaleY) {
    size_t pageCount = 0;
    {
        std::lock_guard<std::mutex> docLock(this->docMutex);
        if (!pdfDocument.isLoaded()) {
            return;
        }
        pageCount = pdfDocument.getPageCount();
    }
    if (pdfPageNo > 0 && pdfPageNo - 1 < pageCount) {
        prefetchPageInternal(pdfPageNo - 1, zoom, scaleX, scaleY, 1);
    }
    if (pdfPageNo + 1 < pageCount) {
        prefetchPageInternal(pdfPageNo + 1, zoom, scaleX, scaleY, 1);
    }
    if (pdfPageNo + 2 < pageCount) {
        prefetchPageInternal(pdfPageNo + 2, zoom, scaleX, scaleY, 2);
    }
}

void PdfCache::cancelPendingPrefetches(const std::unordered_set<size_t>& keepPages) {
    if (pool) {
        pool->cancelOutsidePages(keepPages);
    }
}

void PdfCache::waitForPoolIdle() {
    if (pool) {
        pool->waitForIdle();
    }
}

bool PdfCache::isPageCached(size_t pdfPageNo, double zoom, double scaleX, double scaleY) const {
    std::lock_guard<std::mutex> lock(this->renderMutex);
    const double targetZoom = std::clamp(zoom, this->minRenderZoom, this->maxRenderZoom);
    const PdfCacheEntry* entry = lookup(pdfPageNo);
    if (!entry || getPercentZoomChange(entry->renderedZoom, targetZoom) > this->zoomRefreshThreshold) {
        return false;
    }
    if (scaleX > 0.0 && scaleY > 0.0) {
        return scaleMatches(entry->deviceScaleX, entry->deviceScaleY, scaleX, scaleY);
    }
    return true;
}

size_t PdfCache::getPoolWorkerCount() const { return pool ? pool->getWorkerCount() : 0; }

auto PdfCache::lookup(size_t pdfPageNo) const -> const PdfCacheEntry* {
    for (const auto& e: this->data) {
        if (e->pdfPageNo == pdfPageNo) {
            return e.get();
        }
    }
    return nullptr;
}

auto PdfCache::lookupAndPromote(size_t pdfPageNo) -> PdfCacheEntry* {
    for (auto it = this->data.begin(); it != this->data.end(); ++it) {
        if ((*it)->pdfPageNo == pdfPageNo) {
            if (it != this->data.begin()) {
                auto entry = std::move(*it);
                this->data.erase(it);
                this->data.push_front(std::move(entry));
                return this->data.front().get();
            }
            return it->get();
        }
    }
    return nullptr;
}

auto PdfCache::cacheUnlocked(size_t pdfPageNo, double renderedZoom, double deviceScaleX, double deviceScaleY,
                             bool fromPrefetch, int deviceWidth, int deviceHeight, srb::util::CairoSurfaceSPtr surface,
                             size_t memoryBytes) -> const PdfCacheEntry* {
    srb_assert(this->maxSize > 0);
    srb_assert(surface);

    auto existingIt = std::find_if(this->data.begin(), this->data.end(),
                                   [pdfPageNo](const auto& entry) { return entry->pdfPageNo == pdfPageNo; });
    if (existingIt != this->data.end()) {
        this->currentMemoryBytes -= (*existingIt)->memoryBytes;
        this->data.erase(existingIt);
    }

    while (!this->data.empty() &&
           (this->data.size() >= this->maxSize || this->currentMemoryBytes + memoryBytes > this->maxMemoryBytes)) {
        this->currentMemoryBytes -= this->data.back()->memoryBytes;
        this->data.pop_back();
    }

    this->data.emplace_front(std::make_unique<PdfCacheEntry>(pdfPageNo, renderedZoom, deviceScaleX, deviceScaleY,
                                                             fromPrefetch, deviceWidth, deviceHeight,
                                                             std::move(surface), memoryBytes));
    this->currentMemoryBytes += memoryBytes;

    return this->data.front().get();
}

void PdfCache::insertRenderedResult(const PdfRenderPool::RenderedPageResult& result, uint64_t expectedCacheGen,
                                    bool fromPrefetch) {
    if (!result.success || !result.surface) {
        return;
    }

    std::lock_guard<std::mutex> lock(this->renderMutex);
    if (expectedCacheGen != this->cacheGeneration) {
        return;
    }

    if (this->maxSize == 0 || this->maxMemoryBytes == 0 || result.memoryBytes > this->maxMemoryBytes) {
        auto existingIt = std::find_if(this->data.begin(), this->data.end(),
                                       [&result](const auto& entry) { return entry->pdfPageNo == result.pdfPageNo; });
        if (existingIt != this->data.end()) {
            this->currentMemoryBytes -= (*existingIt)->memoryBytes;
            this->data.erase(existingIt);
        }
        return;
    }

    if (PdfCacheEntry* existing = const_cast<PdfCacheEntry*>(lookup(result.pdfPageNo))) {
        const bool zoomOk =
                getPercentZoomChange(existing->renderedZoom, result.targetZoom) <= this->zoomRefreshThreshold;
        const bool scaleOk = scaleMatches(existing->deviceScaleX, existing->deviceScaleY, result.deviceScaleX,
                                          result.deviceScaleY);
        const bool downgradeScale = (result.deviceScaleX + 1e-3 < existing->deviceScaleX) ||
                                    (result.deviceScaleY + 1e-3 < existing->deviceScaleY);
        if (zoomOk && (scaleOk || (fromPrefetch && (!existing->fromPrefetch || downgradeScale)))) {
            if (!fromPrefetch && scaleOk) {
                existing->fromPrefetch = false;
            }
            return;
        }
    }

    cacheUnlocked(result.pdfPageNo, result.targetZoom, result.deviceScaleX, result.deviceScaleY, fromPrefetch,
                  result.deviceWidth, result.deviceHeight, result.surface, result.memoryBytes);
}

void PdfCache::render(cairo_t* cr, size_t pdfPageNo, double zoom, double pageWidth, double pageHeight) {
    cairo_surface_t* targetSurf = cairo_get_target(cr);
    const bool isImageTarget =
            (targetSurf != nullptr && cairo_surface_get_type(targetSurf) == CAIRO_SURFACE_TYPE_IMAGE);

    if (!isImageTarget) {
        bool rendered = false;
        {
            std::lock_guard<std::mutex> docLock(this->docMutex);
            if (pdfDocument.isLoaded() && pdfPageNo < pdfDocument.getPageCount()) {
                if (auto popplerPage = pdfDocument.getPage(pdfPageNo)) {
                    popplerPage->render(cr);
                    rendered = true;
                }
            }
        }
        if (!rendered) {
            g_warning("PdfCache::render Could not get the pdf page %zu from the document", pdfPageNo);
            renderMissingPdfPage(cr, pageWidth, pageHeight);
        }
        return;
    }

    double scaleX = 1.0;
    double scaleY = 1.0;
    cairo_surface_get_device_scale(targetSurf, &scaleX, &scaleY);
    if (scaleX <= 0.0) {
        scaleX = 1.0;
    }
    if (scaleY <= 0.0) {
        scaleY = 1.0;
    }

    double targetZoom = 1.0;
    uint64_t gen = 0;
    srb::util::CairoSurfaceSPtr hitSurface;
    double hitZoom = 1.0;
    int hitDevW = 0;
    int hitDevH = 0;
    bool shouldScheduleAutoPrefetch = false;

    {
        std::lock_guard<std::mutex> lock(this->renderMutex);
        targetZoom = std::clamp(zoom, this->minRenderZoom, this->maxRenderZoom);
        gen = this->cacheGeneration;
        shouldScheduleAutoPrefetch =
                this->autoPrefetchEnabled.load(std::memory_order_acquire) && this->maxSize > 1 && this->maxMemoryBytes > 0;

        if (const PdfCacheEntry* entry = lookup(pdfPageNo)) {
            const bool zoomOk = getPercentZoomChange(entry->renderedZoom, targetZoom) <= this->zoomRefreshThreshold;
            const bool scaleOk = !entry->fromPrefetch || scaleMatches(entry->deviceScaleX, entry->deviceScaleY, scaleX, scaleY);
            if (zoomOk && scaleOk) {
                PdfCacheEntry* promoted = lookupAndPromote(pdfPageNo);
                hitSurface = promoted->surface;
                hitZoom = promoted->renderedZoom;
                hitDevW = promoted->deviceWidth;
                hitDevH = promoted->deviceHeight;
            }
        }
    }

    if (hitSurface) {
        paintSurfaceTo(cr, hitSurface.get(), hitZoom, hitDevW, hitDevH);
        if (shouldScheduleAutoPrefetch) {
            scheduleNeighborsPrefetch(pdfPageNo, zoom, scaleX, scaleY);
        }
        return;
    }

    {
        std::lock_guard<std::mutex> docLock(this->docMutex);
        if (!pdfDocument.isLoaded() || pdfPageNo >= pdfDocument.getPageCount()) {
            g_warning("PdfCache::render Could not get the pdf page %zu from the document", pdfPageNo);
            renderMissingPdfPage(cr, pageWidth, pageHeight);
            return;
        }
    }

    PdfRenderPool::RenderedPageResult result;
    if (pool) {
        auto future = pool->submit(
                pdfPageNo, targetZoom, scaleX, scaleY, PdfRenderPool::Priority::Urgent,
                [this, gen](const PdfRenderPool::RenderedPageResult& res) { insertRenderedResult(res, gen, false); });
        result = future.get();
    }

    if (result.success && result.surface) {
        insertRenderedResult(result, gen, false);
        paintSurfaceTo(cr, result.surface.get(), result.targetZoom, result.deviceWidth, result.deviceHeight);
        if (shouldScheduleAutoPrefetch) {
            scheduleNeighborsPrefetch(pdfPageNo, zoom, scaleX, scaleY);
        }
        return;
    }

    // Fallback if task was cancelled mid-flight (e.g., concurrent clear/evict) or pool unavailable
    PdfRenderPool::RenderedPageResult fallbackResult;
    {
        std::lock_guard<std::mutex> docLock(this->docMutex);
        if (!pdfDocument.isLoaded() || pdfPageNo >= pdfDocument.getPageCount()) {
            g_warning("PdfCache::render Could not get the pdf page %zu from the document", pdfPageNo);
            renderMissingPdfPage(cr, pageWidth, pageHeight);
            return;
        }

        auto popplerPage = pdfDocument.getPage(pdfPageNo);
        if (!popplerPage) {
            g_warning("PdfCache::render Could not get the pdf page %zu from the document", pdfPageNo);
            renderMissingPdfPage(cr, pageWidth, pageHeight);
            return;
        }

        const double pageW = popplerPage->getWidth();
        const double pageH = popplerPage->getHeight();
        const int devW = std::max(1, ceil_cast<int>(pageW * targetZoom));
        const int devH = std::max(1, ceil_cast<int>(pageH * targetZoom));
        const int physW = std::max(1, ceil_cast<int>(static_cast<double>(devW) * scaleX));
        const int physH = std::max(1, ceil_cast<int>(static_cast<double>(devH) * scaleY));

        srb::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, physW, physH), srb::util::adopt);
        if (!surf || cairo_surface_status(surf.get()) != CAIRO_STATUS_SUCCESS) {
            renderMissingPdfPage(cr, pageWidth, pageHeight);
            return;
        }
        cairo_surface_set_device_scale(surf.get(), scaleX, scaleY);
        {
            srb::util::CairoSPtr bufCr(cairo_create(surf.get()), srb::util::adopt);
            cairo_scale(bufCr.get(), targetZoom, targetZoom);
            popplerPage->render(bufCr.get());
        }
        cairo_surface_flush(surf.get());

        const int stride = cairo_image_surface_get_stride(surf.get());
        const int height = cairo_image_surface_get_height(surf.get());
        const size_t entryBytes = (stride > 0 && height > 0)
                                          ? static_cast<size_t>(stride) * static_cast<size_t>(height)
                                          : static_cast<size_t>(physW) * static_cast<size_t>(physH) * 4ULL;

        fallbackResult.success = true;
        fallbackResult.generation = gen;
        fallbackResult.pdfPageNo = pdfPageNo;
        fallbackResult.targetZoom = targetZoom;
        fallbackResult.pageWidth = pageW;
        fallbackResult.pageHeight = pageH;
        fallbackResult.deviceScaleX = scaleX;
        fallbackResult.deviceScaleY = scaleY;
        fallbackResult.deviceWidth = devW;
        fallbackResult.deviceHeight = devH;
        fallbackResult.surface = std::move(surf);
        fallbackResult.memoryBytes = entryBytes;
    }

    insertRenderedResult(fallbackResult, gen, false);
    paintSurfaceTo(cr, fallbackResult.surface.get(), fallbackResult.targetZoom, fallbackResult.deviceWidth,
                   fallbackResult.deviceHeight);
    if (shouldScheduleAutoPrefetch) {
        scheduleNeighborsPrefetch(pdfPageNo, zoom, scaleX, scaleY);
    }
}

void PdfCache::renderMissingPdfPage(cairo_t* cr, double pageWidth, double pageHeight) {
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 26);

    cairo_set_source_rgb(cr, 0.8, 0.8, 0.8);

    cairo_text_extents_t extents = {0};
    std::string strMissing = _("PDF background missing");

    cairo_text_extents(cr, strMissing.c_str(), &extents);
    cairo_move_to(cr, pageWidth / 2 - extents.width / 2, pageHeight / 2 - extents.height / 2);
    cairo_text_path(cr, strMissing.c_str());
}

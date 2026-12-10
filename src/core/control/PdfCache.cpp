#include "PdfCache.h"

#include <algorithm>  // for max, clamp, remove_if
#include <cmath>      // for ceil, abs
#include <cstdio>     // for size_t
#include <memory>     // for shared_ptr, __shared_ptr_access
#include <string>     // for string
#include <utility>    // for move

#include <glib.h>  // for g_warning

#include "control/settings/Settings.h"  // for Settings
#include "pdf/base/SrbPdfDocument.h"    // for SrbPdfDocument
#include "util/Assert.h"                // for srb_assert
#include "util/Range.h"                 // for Range
#include "util/i18n.h"                  // for _
#include "util/safe_casts.h"            // for as_unsigned
#include "view/Mask.h"                  // for Mask

class PdfCacheEntry {
public:
    /**
     *   Cache [img], the result of rendering [popplerPage] with
     * the given [zoom].
     *  A change in the document's zoom causes a change in the
     * quality of the PDF backgrounds (zoomed in => need a higher
     * quality rendering).
     *
     * @param popplerPage
     * @param buffer is the result of rendering popplerPage
     * @param memoryBytes tracked size in bytes of the Cairo surface
     */
    PdfCacheEntry(SrbPdfPageSPtr popplerPage, srb::view::Mask&& buffer, size_t memoryBytes):
            popplerPage(std::move(popplerPage)),
            buffer(std::forward<srb::view::Mask>(buffer)),
            memoryBytes(memoryBytes) {}

    ~PdfCacheEntry() = default;

    SrbPdfPageSPtr popplerPage;
    srb::view::Mask buffer;
    size_t memoryBytes = 0;
};

static double getPercentZoomChange(double oldZoom, double newZoom) {
    double averagedZoom = (oldZoom + newZoom) / 2.0;
    if (averagedZoom <= 0.0) {
        return 0.0;
    }
    return std::abs(oldZoom - newZoom) * 100.0 / averagedZoom;
}

static size_t computeMaskMemoryBytes(srb::view::Mask& mask, double targetZoom, double pageWidth, double pageHeight) {
    if (cairo_t* maskCr = mask.get()) {
        if (cairo_surface_t* surf = cairo_get_target(maskCr)) {
            if (cairo_surface_get_type(surf) == CAIRO_SURFACE_TYPE_IMAGE) {
                const int stride = cairo_image_surface_get_stride(surf);
                const int height = cairo_image_surface_get_height(surf);
                if (stride > 0 && height > 0) {
                    return static_cast<size_t>(stride) * static_cast<size_t>(height);
                }
            }
        }
    }
    const double w = std::max(1.0, pageWidth * targetZoom);
    const double h = std::max(1.0, pageHeight * targetZoom);
    return static_cast<size_t>(std::ceil(w)) * static_cast<size_t>(std::ceil(h)) * 4ULL;
}

PdfCache::PdfCache(const SrbPdfDocument& doc, Settings* settings): pdfDocument(doc) { updateSettings(settings); }

PdfCache::~PdfCache() = default;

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
    std::lock_guard<std::mutex> lock(this->renderMutex);
    this->data.clear();
    this->currentMemoryBytes = 0;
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
    std::lock_guard<std::mutex> lock(this->renderMutex);

    for (auto& entry: this->data) {
        srb_assert(entry);
        srb_assert(entry->popplerPage);

        const size_t pdfPageNo = static_cast<size_t>(entry->popplerPage->getPageId());
        if (retainedPdfPages.find(pdfPageNo) == retainedPdfPages.end()) {
            this->currentMemoryBytes -= entry->memoryBytes;
            entry.reset();
        }
    }

    this->data.erase(std::remove(this->data.begin(), this->data.end(), nullptr), this->data.end());
}

auto PdfCache::lookup(size_t pdfPageNo) const -> const PdfCacheEntry* {
    for (auto& e: this->data) {
        if (static_cast<size_t>(e->popplerPage->getPageId()) == pdfPageNo) {
            return e.get();
        }
    }

    return nullptr;
}

auto PdfCache::lookupAndPromote(size_t pdfPageNo) -> PdfCacheEntry* {
    for (auto it = this->data.begin(); it != this->data.end(); ++it) {
        if (static_cast<size_t>((*it)->popplerPage->getPageId()) == pdfPageNo) {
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

auto PdfCache::cache(SrbPdfPageSPtr popplerPage, srb::view::Mask&& buffer, size_t memoryBytes)
        -> const PdfCacheEntry* {
    srb_assert(this->maxSize > 0);
    srb_assert(popplerPage);
    const auto pageId = popplerPage->getPageId();

    auto existingIt = std::find_if(this->data.begin(), this->data.end(),
                                   [pageId](const auto& entry) { return entry->popplerPage->getPageId() == pageId; });
    if (existingIt != this->data.end()) {
        this->currentMemoryBytes -= (*existingIt)->memoryBytes;
        this->data.erase(existingIt);
    }

    while (!this->data.empty() &&
           (this->data.size() >= this->maxSize || this->currentMemoryBytes + memoryBytes > this->maxMemoryBytes)) {
        this->currentMemoryBytes -= this->data.back()->memoryBytes;
        this->data.pop_back();
    }

    this->data.emplace_front(std::make_unique<PdfCacheEntry>(std::move(popplerPage),
                                                             std::forward<srb::view::Mask>(buffer), memoryBytes));
    this->currentMemoryBytes += memoryBytes;

    return this->data.front().get();
}

void PdfCache::render(cairo_t* cr, size_t pdfPageNo, double zoom, double pageWidth, double pageHeight) {
    std::lock_guard<std::mutex> lock(this->renderMutex);

    const double targetZoom = std::clamp(zoom, this->minRenderZoom, this->maxRenderZoom);
    const PdfCacheEntry* cacheResult = lookup(pdfPageNo);

    bool needsRefresh = cacheResult == nullptr;

    if (!needsRefresh) {
        // If we do have a cached result, is its rendering quality
        // acceptable for our clamped targetZoom?
        needsRefresh = (getPercentZoomChange(cacheResult->buffer.getZoom(), targetZoom) > this->zoomRefreshThreshold);
    }

    if (needsRefresh) {
        auto popplerPage = cacheResult ? cacheResult->popplerPage : pdfDocument.getPage(pdfPageNo);

        if (!popplerPage) {
            g_warning("PdfCache::render Could not get the pdf page %zu from the document", pdfPageNo);
            renderMissingPdfPage(cr, pageWidth, pageHeight);
            return;
        }

        srb::view::Mask buffer(cairo_get_target(cr), Range(0, 0, popplerPage->getWidth(), popplerPage->getHeight()),
                               targetZoom, CAIRO_CONTENT_COLOR_ALPHA);
        popplerPage->render(buffer.get());
        if (cairo_t* bufCr = buffer.get()) {
            cairo_surface_flush(cairo_get_target(bufCr));
        }

        const size_t entryBytes =
                computeMaskMemoryBytes(buffer, targetZoom, popplerPage->getWidth(), popplerPage->getHeight());

        if (this->maxSize == 0 || this->maxMemoryBytes == 0 || entryBytes > this->maxMemoryBytes) {
            // Remove any stale entry for this page without evicting other valid pages
            auto existingIt =
                    std::find_if(this->data.begin(), this->data.end(), [pdfPageNo](const auto& entry) {
                        return static_cast<size_t>(entry->popplerPage->getPageId()) == pdfPageNo;
                    });
            if (existingIt != this->data.end()) {
                this->currentMemoryBytes -= (*existingIt)->memoryBytes;
                this->data.erase(existingIt);
            }
            buffer.paintTo(cr);
            return;
        }

        cacheResult = cache(popplerPage, std::move(buffer), entryBytes);
    } else {
        cacheResult = lookupAndPromote(pdfPageNo);
    }

    cacheResult->buffer.paintTo(cr);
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

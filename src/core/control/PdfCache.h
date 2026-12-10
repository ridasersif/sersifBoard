/*
 * Sersif Board
 *
 * Caches PDF backgrounds for faster repaint
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <deque>    // for deque
#include <mutex>    // for mutex
#include <unordered_set>

#include <cairo.h>  // for cairo_t, cairo_surface_t

#include "pdf/base/SrbPdfDocument.h"  // for SrbPdfDocument
#include "pdf/base/SrbPdfPage.h"      // for SrbPdfPageSPtr

namespace srb::view {
class Mask;
};

class PdfCacheEntry;
class Settings;

class PdfCache {
public:
    PdfCache(const SrbPdfDocument& doc, Settings* settings);
    virtual ~PdfCache();

private:
    PdfCache(const PdfCache& cache);
    void operator=(const PdfCache& cache);

public:
    /**
     * @brief Render the page with number pdfPageNo of the pdf document to the cairo context
     * @param cr the cairo context
     * @param pdfPageNo The page number (in the pdf document)
     * @param zoom The current zoom level
     * @param pageWidth/pageHeight Sersif Board page dimensions
     */
    void render(cairo_t* cr, size_t pdfPageNo, double zoom, double pageWidth, double pageHeight);

public:
    /**
     * @brief Set the maximum tolerable zoom difference, as a percentage.
     *
     * @param threshold is the minimum percent-difference between the zoom value at
     *  which the cached version of the page was rendered and the current zoom,
     *  for which the page will be re-cached while zooming.
     */
    void setRefreshThreshold(double percentDifference);

    void setMaxSize(size_t newSize);

    void setMaxMemoryBytes(size_t maxBytes);
    size_t getMaxMemoryBytes() const;
    size_t getCurrentMemoryBytes() const;
    size_t getEntryCount() const;
    void clear();

    void setMinRenderZoom(double minZoom);
    void setMaxRenderZoom(double maxZoom);

    void updateSettings(Settings* settings);

    /**
     * @brief Remove cached renderings for PDF pages that are not retained.
     */
    void evictAllExcept(const std::unordered_set<size_t>& retainedPdfPages);

    /**
     * @brief Renders an error background, for when the pdf page cannot be rendered
     */
    static void renderMissingPdfPage(cairo_t* cr, double pageWidth, double pageHeight);

private:
    /**
     * @brief Look up for a cache entry for the page with number pdfPgeNo in the PDF.
     */
    const PdfCacheEntry* lookup(size_t pdfPageNo) const;
    PdfCacheEntry* lookupAndPromote(size_t pdfPageNo);
    void setMaxSizeUnlocked(size_t newSize);
    /**
     * @brief Push a cache entry
     */
    const PdfCacheEntry* cache(SrbPdfPageSPtr popplerPage, srb::view::Mask&& buffer, size_t memoryBytes);

private:
    SrbPdfDocument pdfDocument;

    mutable std::mutex renderMutex;

    std::deque<std::unique_ptr<PdfCacheEntry>> data;
    decltype(data)::size_type maxSize = 0;
    size_t maxMemoryBytes = 128ULL * 1024ULL * 1024ULL;
    size_t currentMemoryBytes = 0;

    double zoomRefreshThreshold = 5.0;
    double minRenderZoom = 1.0;
    double maxRenderZoom = 4.0;
};

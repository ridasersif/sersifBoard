/*
 * Sersif Board
 *
 * Unit tests for PdfCache: LRU eviction, byte budget enforcement,
 * min/max render zoom clamping, HiDPI stride*height accounting,
 * clear(), and evictAllExcept().
 *
 * @license GNU GPLv2 or later
 */

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>

#include <cairo-pdf.h>
#include <cairo.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/PdfCache.h"
#include "control/settings/Settings.h"
#include "pdf/base/SrbPdfDocument.h"
#include "util/PathUtil.h"
#include "util/raii/CairoWrappers.h"

namespace {

constexpr double TEST_PAGE_W = 200.0;
constexpr double TEST_PAGE_H = 280.0;

SrbPdfDocument makeInMemoryPdf(size_t pageCount, double widthPt = TEST_PAGE_W, double heightPt = TEST_PAGE_H) {
    auto pdfData = std::make_unique<std::string>();
    cairo_status_t writeStatus = CAIRO_STATUS_SUCCESS;

    {
        cairo_surface_t* pdfSurf = cairo_pdf_surface_create_for_stream(
                [](void* closure, const unsigned char* data, unsigned int length) -> cairo_status_t {
                    auto* out = static_cast<std::string*>(closure);
                    out->append(reinterpret_cast<const char*>(data), length);
                    return CAIRO_STATUS_SUCCESS;
                },
                pdfData.get(), widthPt, heightPt);
        EXPECT_NE(pdfSurf, nullptr);
        cairo_t* cr = cairo_create(pdfSurf);
        for (size_t i = 0; i < pageCount; ++i) {
            cairo_set_source_rgb(cr, 0.95, 0.96, 0.98);
            cairo_paint(cr);
            cairo_set_source_rgb(cr, 0.1 + 0.15 * static_cast<double>(i % 5), 0.25, 0.6);
            cairo_rectangle(cr, 20.0, 20.0, widthPt - 40.0, heightPt - 40.0);
            cairo_fill(cr);
            cairo_show_page(cr);
        }
        writeStatus = cairo_surface_status(pdfSurf);
        cairo_destroy(cr);
        cairo_surface_finish(pdfSurf);
        cairo_surface_destroy(pdfSurf);
    }
    EXPECT_EQ(writeStatus, CAIRO_STATUS_SUCCESS);
    EXPECT_FALSE(pdfData->empty());

    SrbPdfDocument doc;
    GError* err = nullptr;
    const bool loaded = doc.load(std::move(pdfData), "", &err);
    if (err) {
        ADD_FAILURE() << "Failed to load generated PDF: " << err->message;
        g_error_free(err);
    }
    EXPECT_TRUE(loaded);
    EXPECT_TRUE(doc.isLoaded());
    EXPECT_EQ(doc.getPageCount(), pageCount);
    return doc;
}

struct TargetSurface {
    srb::util::CairoSurfaceSPtr surf;
    srb::util::CairoSPtr cr;

    explicit TargetSurface(int pixelW = 400, int pixelH = 560, double deviceScale = 1.0):
            surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixelW, pixelH), srb::util::adopt),
            cr(cairo_create(surf.get()), srb::util::adopt) {
        if (deviceScale != 1.0) {
            cairo_surface_set_device_scale(surf.get(), deviceScale, deviceScale);
        }
    }
};

}  // namespace

TEST(PdfCacheTest, lruEvictionAndMruPromotion) {
    SrbPdfDocument doc = makeInMemoryPdf(5);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_cache_lru_settings.xml");
    PdfCache cache(doc, &settings);

    cache.setMaxSize(3);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);

    TargetSurface target;
    cache.render(target.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    cache.render(target.cr.get(), 1, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    cache.render(target.cr.get(), 2, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 3U);

    // Hit page 0 so it moves to MRU front; order becomes [0, 2, 1]
    cache.render(target.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 3U);

    // Insert page 3; LRU page 1 must be evicted -> [3, 0, 2]
    cache.render(target.cr.get(), 3, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 3U);

    // Confirm {0, 2, 3} are all retained and page 1 is gone
    cache.evictAllExcept({0, 2, 3});
    EXPECT_EQ(cache.getEntryCount(), 3U);

    // Insert page 4 -> LRU page 2 is evicted -> [4, 3, 0]
    cache.render(target.cr.get(), 4, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 3U);

    cache.evictAllExcept({2});
    EXPECT_EQ(cache.getEntryCount(), 0U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), 0U);
}

TEST(PdfCacheTest, maxMemoryBytesEnforcementAndOversizedReject) {
    SrbPdfDocument doc = makeInMemoryPdf(5);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_cache_mem_settings.xml");
    PdfCache cache(doc, &settings);

    cache.setMaxSize(10);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);

    TargetSurface target;
    cache.render(target.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 1U);
    const size_t singlePageBytes = cache.getCurrentMemoryBytes();
    ASSERT_GT(singlePageBytes, 0U);

    // Cap budget to ~1.5x singlePageBytes so at most 1 entry fits
    const size_t tightCap = singlePageBytes + singlePageBytes / 2;
    cache.setMaxMemoryBytes(tightCap);
    EXPECT_EQ(cache.getMaxMemoryBytes(), tightCap);

    for (size_t pageNo = 1; pageNo < 5; ++pageNo) {
        cache.render(target.cr.get(), pageNo, 1.0, TEST_PAGE_W, TEST_PAGE_H);
        EXPECT_LE(cache.getCurrentMemoryBytes(), cache.getMaxMemoryBytes());
        EXPECT_EQ(cache.getEntryCount(), 1U);
    }

    // Budget smaller than a single surface: must still render cleanly without pinning
    cache.setMaxMemoryBytes(1024);
    EXPECT_EQ(cache.getEntryCount(), 0U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), 0U);

    cache.render(target.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    EXPECT_EQ(cache.getEntryCount(), 0U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), 0U);
}

TEST(PdfCacheTest, minAndMaxRenderZoomClampingAvoidsRedundantRerenders) {
    SrbPdfDocument doc = makeInMemoryPdf(4);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_cache_zoom_settings.xml");
    PdfCache cache(doc, &settings);

    cache.setMaxSize(6);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);
    cache.setRefreshThreshold(0.0);
    cache.setMinRenderZoom(1.0);
    cache.setMaxRenderZoom(2.0);

    TargetSurface target1x(600, 800, 1.0);
    TargetSurface target2x(1200, 1600, 2.0);

    // Render page 0 at zoom 3.5 -> clamped to targetZoom = 2.0
    cache.render(target1x.cr.get(), 0, 3.5, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 1U);
    const size_t bytesAfterPage0 = cache.getCurrentMemoryBytes();

    // Render page 1 at exact maxRenderZoom 2.0 -> should occupy identical byte size
    cache.render(target1x.cr.get(), 1, 2.0, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_EQ(cache.getEntryCount(), 2U);
    const size_t bytesAfterPage1 = cache.getCurrentMemoryBytes();
    EXPECT_EQ(bytesAfterPage1 - bytesAfterPage0, bytesAfterPage0);

    // Re-render page 0 at zoom 6.0 on a 2x HiDPI target:
    // Because targetZoom clamps to 2.0 (matching cached 2.0), Poppler must NOT re-render;
    // otherwise the 2x target would replace the cached surface and quadruple page 0's bytes.
    cache.render(target2x.cr.get(), 0, 6.0, TEST_PAGE_W, TEST_PAGE_H);
    EXPECT_EQ(cache.getEntryCount(), 2U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), bytesAfterPage1);

    // Test minRenderZoom clamping (e.g. SidebarPreviewBase uses 0.25 .. 0.5)
    cache.clear();
    EXPECT_EQ(cache.getEntryCount(), 0U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), 0U);

    cache.setMinRenderZoom(0.25);
    cache.setMaxRenderZoom(0.5);
    cache.render(target1x.cr.get(), 2, 0.05, TEST_PAGE_W, TEST_PAGE_H);
    const size_t bytesAtClampedMin = cache.getCurrentMemoryBytes();
    cache.render(target1x.cr.get(), 3, 0.25, TEST_PAGE_W, TEST_PAGE_H);
    const size_t bytesAtExactMin = cache.getCurrentMemoryBytes() - bytesAtClampedMin;
    EXPECT_GT(bytesAtClampedMin, 0U);
    EXPECT_EQ(bytesAtClampedMin, bytesAtExactMin);
}

TEST(PdfCacheTest, hiDpiStrideByteAccountingClearAndVectorTarget) {
    SrbPdfDocument doc = makeInMemoryPdf(3);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_cache_hidpi_settings.xml");
    PdfCache cache(doc, &settings);

    cache.setMaxSize(6);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);

    TargetSurface target1x(400, 560, 1.0);
    TargetSurface target2x(800, 1120, 2.0);

    cache.render(target1x.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    const size_t bytes1x = cache.getCurrentMemoryBytes();
    ASSERT_GT(bytes1x, 0U);

    cache.clear();
    EXPECT_EQ(cache.getEntryCount(), 0U);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), 0U);

    cache.render(target2x.cr.get(), 0, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    const size_t bytes2x = cache.getCurrentMemoryBytes();
    // 2x HiDPI device_scale must account for 4x physical pixel bytes (stride * height)
    EXPECT_GE(bytes2x, bytes1x * 3);

    // Ensure rendering onto a PDF vector surface does not crash or touch image-only getters
    std::string pdfOut;
    cairo_surface_t* pdfTarget = cairo_pdf_surface_create_for_stream(
            [](void* closure, const unsigned char* data, unsigned int length) -> cairo_status_t {
                static_cast<std::string*>(closure)->append(reinterpret_cast<const char*>(data), length);
                return CAIRO_STATUS_SUCCESS;
            },
            &pdfOut, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_NE(pdfTarget, nullptr);
    cairo_t* pdfCr = cairo_create(pdfTarget);
    EXPECT_NO_THROW(cache.render(pdfCr, 1, 1.0, TEST_PAGE_W, TEST_PAGE_H));
    cairo_destroy(pdfCr);
    cairo_surface_finish(pdfTarget);
    cairo_surface_destroy(pdfTarget);
    EXPECT_FALSE(pdfOut.empty());
}

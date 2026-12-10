/*
 * Sersif Board
 *
 * Unit tests for PdfRenderPool and multi-threaded PdfCache integration.
 *
 * @license GNU GPLv2 or later
 */

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include <cairo-pdf.h>
#include <cairo.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/PdfCache.h"
#include "control/PdfRenderPool.h"
#include "control/settings/Settings.h"
#include "filesystem.h"
#include "pdf/base/SrbPdfDocument.h"
#include "pdf/base/SrbPdfPage.h"
#include "util/PathUtil.h"
#include "util/raii/CairoWrappers.h"

namespace {

constexpr double TEST_PAGE_W = 200.0;
constexpr double TEST_PAGE_H = 280.0;

std::string buildPdfBytes(size_t pageCount, double widthPt = TEST_PAGE_W, double heightPt = TEST_PAGE_H) {
    std::string pdfData;
    cairo_status_t writeStatus = CAIRO_STATUS_SUCCESS;

    {
        cairo_surface_t* pdfSurf = cairo_pdf_surface_create_for_stream(
                [](void* closure, const unsigned char* data, unsigned int length) -> cairo_status_t {
                    auto* out = static_cast<std::string*>(closure);
                    out->append(reinterpret_cast<const char*>(data), length);
                    return CAIRO_STATUS_SUCCESS;
                },
                &pdfData, widthPt, heightPt);
        EXPECT_NE(pdfSurf, nullptr);
        cairo_t* cr = cairo_create(pdfSurf);
        for (size_t i = 0; i < pageCount; ++i) {
            cairo_set_source_rgb(cr, 0.96, 0.97, 0.99);
            cairo_paint(cr);
            const double r = 0.10 + 0.16 * static_cast<double>(i % 5);
            const double g = 0.20 + 0.12 * static_cast<double>((i / 5) % 4);
            const double b = 0.55;
            cairo_set_source_rgb(cr, r, g, b);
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
    EXPECT_FALSE(pdfData.empty());
    return pdfData;
}

SrbPdfDocument makeInMemoryPdf(size_t pageCount, double widthPt = TEST_PAGE_W, double heightPt = TEST_PAGE_H) {
    auto pdfData = std::make_unique<std::string>(buildPdfBytes(pageCount, widthPt, heightPt));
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

bool surfaceHasNonWhitePixel(cairo_surface_t* surf) {
    if (!surf || cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE) {
        return false;
    }
    cairo_surface_flush(surf);
    const int width = cairo_image_surface_get_width(surf);
    const int height = cairo_image_surface_get_height(surf);
    const int stride = cairo_image_surface_get_stride(surf);
    const unsigned char* data = cairo_image_surface_get_data(surf);
    if (!data || width <= 0 || height <= 0 || stride <= 0) {
        return false;
    }

    for (int y = 0; y < height; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(data + static_cast<size_t>(y) * static_cast<size_t>(stride));
        for (int x = 0; x < width; ++x) {
            const uint32_t px = row[x];
            const uint32_t rgb = px & 0x00FFFFFFU;
            if (px != 0U && rgb != 0x00FFFFFFU && rgb != 0x00F5F7FCU) {
                return true;
            }
        }
    }
    return false;
}

struct TargetSurface {
    srb::util::CairoSurfaceSPtr surf;
    srb::util::CairoSPtr cr;

    explicit TargetSurface(int pixelW = 240, int pixelH = 320, double deviceScale = 1.0):
            surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixelW, pixelH), srb::util::adopt),
            cr(cairo_create(surf.get()), srb::util::adopt) {
        if (deviceScale != 1.0) {
            cairo_surface_set_device_scale(surf.get(), deviceScale, deviceScale);
        }
        cairo_set_source_rgb(cr.get(), 1.0, 1.0, 1.0);
        cairo_paint(cr.get());
    }
};

}  // namespace

TEST(PdfRenderPoolTest, MultiPageParallelRenderPopulatesCacheWithoutDeadlock) {
    constexpr size_t PAGE_COUNT = 45;
    SrbPdfDocument doc = makeInMemoryPdf(PAGE_COUNT);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_render_pool_parallel_settings.xml");
    PdfCache cache(doc, &settings);

    constexpr size_t MAX_ENTRIES = 16;
    constexpr size_t MAX_BYTES = 8ULL * 1024ULL * 1024ULL;
    cache.setMaxSize(MAX_ENTRIES);
    cache.setMaxMemoryBytes(MAX_BYTES);
    cache.setAutoPrefetchEnabled(true);
    EXPECT_TRUE(cache.isAutoPrefetchEnabled());
    EXPECT_GE(cache.getPoolWorkerCount(), 2U);

    // Queue background prefetches across a wide range of pages
    for (size_t p = 0; p < 24; ++p) {
        cache.prefetchPage(p, 1.0, (p % 2 == 0) ? 1 : 2);
    }

    // Simultaneously render pages from multiple threads without deadlock
    constexpr size_t THREAD_COUNT = 4;
    std::vector<std::thread> threads;
    std::atomic<size_t> verifiedRenders{0};
    threads.reserve(THREAD_COUNT);

    for (size_t t = 0; t < THREAD_COUNT; ++t) {
        threads.emplace_back([&, t]() {
            TargetSurface target;
            for (size_t p = t; p < PAGE_COUNT; p += THREAD_COUNT * 2) {
                cairo_save(target.cr.get());
                cairo_set_source_rgb(target.cr.get(), 1.0, 1.0, 1.0);
                cairo_paint(target.cr.get());
                cairo_restore(target.cr.get());

                cache.render(target.cr.get(), p, 1.0, TEST_PAGE_W, TEST_PAGE_H);
                if (surfaceHasNonWhitePixel(target.surf.get())) {
                    verifiedRenders.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }

    for (auto& th: threads) {
        th.join();
    }

    cache.waitForPoolIdle();

    EXPECT_EQ(verifiedRenders.load(), 24U);
    EXPECT_LE(cache.getEntryCount(), MAX_ENTRIES);
    EXPECT_LE(cache.getCurrentMemoryBytes(), MAX_BYTES);
    EXPECT_GT(cache.getCurrentMemoryBytes(), 0U);
}

TEST(PdfRenderPoolTest, CancelOutsidePagesDropsStalePrefetches) {
    constexpr size_t PAGE_COUNT = 32;
    SrbPdfDocument doc = makeInMemoryPdf(PAGE_COUNT);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_render_pool_cancel_settings.xml");
    PdfCache cache(doc, &settings);

    cache.setMaxSize(40);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);

    // Enqueue prefetch tasks for pages 0..30, then immediately keep only {28, 29, 30}
    for (size_t p = 0; p <= 30; ++p) {
        cache.prefetchPage(p, 1.0, 2);
    }
    cache.cancelPendingPrefetches({28, 29, 30});
    cache.waitForPoolIdle();

    EXPECT_TRUE(cache.isPageCached(28, 1.0));
    EXPECT_TRUE(cache.isPageCached(29, 1.0));
    EXPECT_TRUE(cache.isPageCached(30, 1.0));

    // At most the few workers already actively executing when cancel was called could have finished
    // before cancellation; the queued out-of-window pages must have been dropped.
    EXPECT_LT(cache.getEntryCount(), 12U);

    TargetSurface target;
    cache.render(target.cr.get(), 29, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    EXPECT_TRUE(surfaceHasNonWhitePixel(target.surf.get()));
}

TEST(PdfRenderPoolTest, IndependentWorkerDocumentClonesRenderConcurrently) {
    constexpr size_t PAGE_COUNT = 24;
    constexpr size_t WORKER_COUNT = 4;
    SrbPdfDocument sourceDoc = makeInMemoryPdf(PAGE_COUNT);

    std::vector<std::thread> threads;
    std::atomic<size_t> successCount{0};
    threads.reserve(WORKER_COUNT);

    for (size_t w = 0; w < WORKER_COUNT; ++w) {
        threads.emplace_back([&, w]() {
            SrbPdfDocument workerDoc = sourceDoc.cloneForWorker();
            if (!workerDoc.isLoaded() || workerDoc.getPageCount() != PAGE_COUNT) {
                return;
            }

            for (size_t p = w; p < PAGE_COUNT; p += WORKER_COUNT) {
                SrbPdfPageSPtr page = workerDoc.getPage(p);
                if (!page) {
                    return;
                }
                TargetSurface target(static_cast<int>(TEST_PAGE_W), static_cast<int>(TEST_PAGE_H));
                page->render(target.cr.get());
                if (!surfaceHasNonWhitePixel(target.surf.get())) {
                    return;
                }
                successCount.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto& th: threads) {
        th.join();
    }

    EXPECT_EQ(successCount.load(), PAGE_COUNT);
}

TEST(PdfRenderPoolTest, LargePdf350PagesRapidPagingZoomTierAndClearRace) {
    constexpr size_t PAGE_COUNT = 350;
    SrbPdfDocument doc = makeInMemoryPdf(PAGE_COUNT);
    Settings settings(Util::getTmpDirSubfolder() / "pdf_render_pool_350p_settings.xml");

    constexpr size_t MAX_ENTRIES = 12;
    constexpr size_t MAX_BYTES = 12ULL * 1024ULL * 1024ULL;
    const double zoomTiers[] = {0.5, 1.5, 3.0, 1.0};

    {
        PdfCache cache(doc, &settings);
        cache.setMaxSize(MAX_ENTRIES);
        cache.setMaxMemoryBytes(MAX_BYTES);
        cache.setMinRenderZoom(0.5);
        cache.setMaxRenderZoom(3.0);
        cache.setAutoPrefetchEnabled(true);

        std::atomic<bool> stopMutator{false};
        std::thread mutator([&]() {
            size_t step = 0;
            while (!stopMutator.load(std::memory_order_acquire)) {
                if (step % 5 == 0) {
                    cache.clear();
                } else {
                    const size_t base = (step * 17) % (PAGE_COUNT - 5);
                    cache.evictAllExcept({base, base + 1, base + 2});
                }
                ++step;
                std::this_thread::yield();
            }
        });

        TargetSurface target(640, 900);
        for (size_t z = 0; z < 4; ++z) {
            const double zoom = zoomTiers[z];
            for (size_t p = z * 7; p < PAGE_COUNT; p += 19) {
                cache.render(target.cr.get(), p, zoom, TEST_PAGE_W, TEST_PAGE_H);
                EXPECT_TRUE(surfaceHasNonWhitePixel(target.surf.get()));
                EXPECT_LE(cache.getCurrentMemoryBytes(), MAX_BYTES);
                EXPECT_LE(cache.getEntryCount(), MAX_ENTRIES);
            }
        }

        stopMutator.store(true, std::memory_order_release);
        mutator.join();

        EXPECT_LE(cache.getCurrentMemoryBytes(), MAX_BYTES);
        EXPECT_LE(cache.getEntryCount(), MAX_ENTRIES);

        // Enqueue in-flight tasks right before ~PdfCache() to verify clean teardown without deadlock
        for (size_t p = 300; p < 340; ++p) {
            cache.prefetchPage(p, 1.5, 2);
        }
    }
}

TEST(PdfRenderPoolTest, FileBackedPdfCloneVectorBypassAndBoundsSafety) {
    constexpr size_t PAGE_COUNT = 8;
    const fs::path tempPdf = Util::getTmpDirSubfolder() / "pdf_render_pool_file_backed_test.pdf";
    struct TempFileGuard {
        fs::path path;
        ~TempFileGuard() {
            std::error_code ec;
            fs::remove(path, ec);
        }
    } tempGuard{tempPdf};

    {
        std::error_code ec;
        fs::create_directories(tempPdf.parent_path(), ec);
        const std::string pdfBytes = buildPdfBytes(PAGE_COUNT);
        std::ofstream out(tempPdf, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.is_open());
        out.write(pdfBytes.data(), static_cast<std::streamsize>(pdfBytes.size()));
        ASSERT_TRUE(out.good());
    }

    SrbPdfDocument fileDoc;
    GError* err = nullptr;
    ASSERT_TRUE(fileDoc.load(tempPdf, "", &err));
    if (err) {
        g_error_free(err);
    }
    ASSERT_TRUE(fileDoc.isLoaded());
    ASSERT_EQ(fileDoc.getPageCount(), PAGE_COUNT);

    // 1. File-backed cloneForWorker() concurrent renders
    std::vector<std::thread> cloneThreads;
    std::atomic<size_t> cloneRendered{0};
    for (size_t t = 0; t < 4; ++t) {
        cloneThreads.emplace_back([&, t]() {
            SrbPdfDocument workerDoc = fileDoc.cloneForWorker();
            ASSERT_TRUE(workerDoc.isLoaded());
            ASSERT_EQ(workerDoc.getPageCount(), PAGE_COUNT);
            for (size_t p = t; p < PAGE_COUNT; p += 4) {
                SrbPdfPageSPtr page = workerDoc.getPage(p);
                ASSERT_NE(page, nullptr);
                TargetSurface surf(static_cast<int>(TEST_PAGE_W), static_cast<int>(TEST_PAGE_H));
                page->render(surf.cr.get());
                if (surfaceHasNonWhitePixel(surf.surf.get())) {
                    cloneRendered.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }
    for (auto& th: cloneThreads) {
        th.join();
    }
    EXPECT_EQ(cloneRendered.load(), PAGE_COUNT);

    // 2. Vector target bypass with autoPrefetchEnabled = true & out-of-bounds safety
    Settings settings(Util::getTmpDirSubfolder() / "pdf_render_pool_file_settings.xml");
    PdfCache cache(fileDoc, &settings);
    cache.setMaxSize(16);
    cache.setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);
    cache.setAutoPrefetchEnabled(true);

    std::string vectorPdfOut;
    cairo_surface_t* pdfTarget = cairo_pdf_surface_create_for_stream(
            [](void* closure, const unsigned char* data, unsigned int length) -> cairo_status_t {
                static_cast<std::string*>(closure)->append(reinterpret_cast<const char*>(data), length);
                return CAIRO_STATUS_SUCCESS;
            },
            &vectorPdfOut, TEST_PAGE_W, TEST_PAGE_H);
    ASSERT_NE(pdfTarget, nullptr);
    cairo_t* pdfCr = cairo_create(pdfTarget);
    EXPECT_NO_THROW(cache.render(pdfCr, 0, 1.0, TEST_PAGE_W, TEST_PAGE_H));
    EXPECT_NO_THROW(cache.render(pdfCr, PAGE_COUNT + 5, 1.0, TEST_PAGE_W, TEST_PAGE_H));
    cairo_destroy(pdfCr);
    cairo_surface_finish(pdfTarget);
    cairo_surface_destroy(pdfTarget);
    EXPECT_FALSE(vectorPdfOut.empty());
    cache.waitForPoolIdle();
    EXPECT_EQ(cache.getEntryCount(), 0U);

    // Out-of-bounds raster render & prefetch safety
    TargetSurface oobTarget;
    EXPECT_NO_THROW(cache.prefetchPage(PAGE_COUNT, 1.0, 1));
    EXPECT_NO_THROW(cache.prefetchPage(999, 1.0, 1));
    EXPECT_NO_THROW(cache.render(oobTarget.cr.get(), PAGE_COUNT, 1.0, TEST_PAGE_W, TEST_PAGE_H));
    cache.waitForPoolIdle();
    EXPECT_EQ(cache.getEntryCount(), 0U);

    // 3. HiDPI 2.0 prefetch matching 2x render & 1.0 prefetch upgrading on 2x render
    cache.setAutoPrefetchEnabled(false);
    cache.prefetchPage(2, 1.0, 1, 2.0, 2.0);
    cache.waitForPoolIdle();
    EXPECT_TRUE(cache.isPageCached(2, 1.0, 2.0, 2.0));
    const size_t bytesAfter2xPrefetch = cache.getCurrentMemoryBytes();
    ASSERT_GT(bytesAfter2xPrefetch, 0U);

    TargetSurface target2x(800, 1120, 2.0);
    cache.render(target2x.cr.get(), 2, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    EXPECT_EQ(cache.getCurrentMemoryBytes(), bytesAfter2xPrefetch);
    EXPECT_TRUE(surfaceHasNonWhitePixel(target2x.surf.get()));

    cache.prefetchPage(3, 1.0, 1, 1.0, 1.0);
    cache.waitForPoolIdle();
    EXPECT_TRUE(cache.isPageCached(3, 1.0, 1.0, 1.0));
    const size_t bytesBeforeUpgrade = cache.getCurrentMemoryBytes();
    const size_t entryBytes1x = bytesBeforeUpgrade - bytesAfter2xPrefetch;

    cache.render(target2x.cr.get(), 3, 1.0, TEST_PAGE_W, TEST_PAGE_H);
    const size_t entryBytes2x = cache.getCurrentMemoryBytes() - bytesAfter2xPrefetch;
    EXPECT_GE(entryBytes2x, entryBytes1x * 3);
    EXPECT_TRUE(cache.isPageCached(3, 1.0, 2.0, 2.0));
    EXPECT_TRUE(surfaceHasNonWhitePixel(target2x.surf.get()));
}

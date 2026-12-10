/*
 * Sersif Board
 *
 * Multi-threaded PDF rendering pool using per-worker independent Poppler documents
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "pdf/base/SrbPdfDocument.h"
#include "util/raii/CairoWrappers.h"

class PdfRenderPool {
public:
    enum class Priority : int {
        Urgent = 0,
        High = 1,
        Low = 2,
    };

    struct RenderedPageResult {
        bool success = false;
        bool cancelled = false;
        uint64_t generation = 0;
        size_t pdfPageNo = 0;
        double targetZoom = 1.0;
        double pageWidth = 0.0;
        double pageHeight = 0.0;
        double deviceScaleX = 1.0;
        double deviceScaleY = 1.0;
        int deviceWidth = 0;
        int deviceHeight = 0;
        srb::util::CairoSurfaceSPtr surface;
        size_t memoryBytes = 0;
    };

    using CompletionCallback = std::function<void(const RenderedPageResult&)>;

    static size_t defaultWorkerCount();

    explicit PdfRenderPool(const SrbPdfDocument& doc, size_t workerCount = 0);
    ~PdfRenderPool();

    PdfRenderPool(const PdfRenderPool&) = delete;
    PdfRenderPool& operator=(const PdfRenderPool&) = delete;
    PdfRenderPool(PdfRenderPool&&) = delete;
    PdfRenderPool& operator=(PdfRenderPool&&) = delete;

    void setDocument(const SrbPdfDocument& doc);

    std::shared_future<RenderedPageResult> submit(size_t pdfPageNo, double targetZoom, double deviceScaleX,
                                                  double deviceScaleY, Priority priority,
                                                  CompletionCallback onComplete = {});

    uint64_t invalidateGeneration();
    void cancelOutsidePages(const std::unordered_set<size_t>& keepPages);
    void waitForIdle();
    void shutdown();

    uint64_t getCurrentGeneration() const;
    size_t getWorkerCount() const;

private:
    struct TaskKey {
        uint64_t generation = 0;
        size_t pdfPageNo = 0;
        int64_t zoomMilli = 1000;
        int64_t scaleMilliX = 1000;
        int64_t scaleMilliY = 1000;

        bool operator==(const TaskKey& other) const = default;
    };

    struct TaskKeyHash {
        size_t operator()(const TaskKey& k) const noexcept;
    };

    struct RenderTask {
        TaskKey key;
        uint64_t seqId = 0;
        size_t pdfPageNo = 0;
        double targetZoom = 1.0;
        double deviceScaleX = 1.0;
        double deviceScaleY = 1.0;
        Priority priority = Priority::High;
        bool inFlight = false;
        std::atomic<bool> cancelled{false};
        std::atomic<bool> promiseFulfilled{false};
        std::vector<CompletionCallback> onCompletes;
        std::promise<RenderedPageResult> promise;
        std::shared_future<RenderedPageResult> future;
    };

    void workerLoop();
    static void fulfillCancelled(const std::shared_ptr<RenderTask>& task);

private:
    SrbPdfDocument sourceDoc;
    size_t workerCount = 2;

    mutable std::mutex queueMutex;
    std::condition_variable queueCv;
    std::condition_variable idleCv;

    std::atomic<uint64_t> generation{1};
    uint64_t docGeneration{1};
    uint64_t nextSeqId{1};
    size_t activeWorkers{0};
    bool stopped{false};

    std::vector<std::shared_ptr<RenderTask>> queuedTasks;
    std::unordered_map<TaskKey, std::shared_ptr<RenderTask>, TaskKeyHash> activeTasks;
    std::vector<std::thread> workers;
};

#include "PdfRenderPool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <cairo.h>

#include "pdf/base/SrbPdfPage.h"
#include "util/safe_casts.h"

namespace {

int64_t toMilli(double value) { return static_cast<int64_t>(std::llround(value * 1000.0)); }

}  // namespace

size_t PdfRenderPool::defaultWorkerCount() {
    const unsigned hw = std::thread::hardware_concurrency();
    return static_cast<size_t>(std::clamp(hw == 0 ? 2u : hw, 2u, 4u));
}

size_t PdfRenderPool::TaskKeyHash::operator()(const TaskKey& k) const noexcept {
    size_t h = std::hash<uint64_t>{}(k.generation);
    auto mix = [&h](size_t v) { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6U) + (h >> 2U); };
    mix(std::hash<size_t>{}(k.pdfPageNo));
    mix(std::hash<int64_t>{}(k.zoomMilli));
    mix(std::hash<int64_t>{}(k.scaleMilliX));
    mix(std::hash<int64_t>{}(k.scaleMilliY));
    return h;
}

PdfRenderPool::PdfRenderPool(const SrbPdfDocument& doc, size_t count):
        sourceDoc(doc), workerCount(count == 0 ? defaultWorkerCount() : count) {
    workers.reserve(this->workerCount);
    for (size_t i = 0; i < this->workerCount; ++i) {
        workers.emplace_back(&PdfRenderPool::workerLoop, this);
    }
}

PdfRenderPool::~PdfRenderPool() { shutdown(); }

void PdfRenderPool::setDocument(const SrbPdfDocument& doc) {
    std::vector<std::shared_ptr<RenderTask>> cancelledTasks;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        sourceDoc = doc;
        ++docGeneration;
        generation.fetch_add(1, std::memory_order_acq_rel);

        for (auto& task: queuedTasks) {
            task->cancelled.store(true, std::memory_order_release);
            cancelledTasks.push_back(std::move(task));
        }
        queuedTasks.clear();
        for (auto& [key, task]: activeTasks) {
            task->cancelled.store(true, std::memory_order_release);
        }
        activeTasks.clear();
    }

    for (auto& task: cancelledTasks) {
        fulfillCancelled(task);
    }
    idleCv.notify_all();
}

std::shared_future<PdfRenderPool::RenderedPageResult> PdfRenderPool::submit(size_t pdfPageNo, double targetZoom,
                                                                          double deviceScaleX, double deviceScaleY,
                                                                          Priority priority,
                                                                          CompletionCallback onComplete) {
    const double safeScaleX = deviceScaleX > 0.0 ? deviceScaleX : 1.0;
    const double safeScaleY = deviceScaleY > 0.0 ? deviceScaleY : 1.0;
    const double safeZoom = std::max(0.05, targetZoom);

    std::shared_ptr<RenderTask> task;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        if (stopped) {
            auto failed = std::make_shared<RenderTask>();
            failed->pdfPageNo = pdfPageNo;
            failed->targetZoom = safeZoom;
            failed->future = failed->promise.get_future().share();
            fulfillCancelled(failed);
            return failed->future;
        }

        const uint64_t currentGen = generation.load(std::memory_order_acquire);
        const TaskKey key{currentGen, pdfPageNo, toMilli(safeZoom), toMilli(safeScaleX), toMilli(safeScaleY)};

        if (auto it = activeTasks.find(key); it != activeTasks.end() && !it->second->cancelled.load(std::memory_order_acquire)) {
            auto& existing = it->second;
            if (!existing->inFlight) {
                if (static_cast<int>(priority) < static_cast<int>(existing->priority)) {
                    existing->priority = priority;
                }
            }
            if (onComplete) {
                existing->onCompletes.push_back(std::move(onComplete));
            }
            return existing->future;
        }

        task = std::make_shared<RenderTask>();
        task->key = key;
        task->seqId = nextSeqId++;
        task->pdfPageNo = pdfPageNo;
        task->targetZoom = safeZoom;
        task->deviceScaleX = safeScaleX;
        task->deviceScaleY = safeScaleY;
        task->priority = priority;
        if (onComplete) {
            task->onCompletes.push_back(std::move(onComplete));
        }
        task->future = task->promise.get_future().share();

        queuedTasks.push_back(task);
        activeTasks.insert_or_assign(key, task);
    }

    queueCv.notify_one();
    return task->future;
}

uint64_t PdfRenderPool::invalidateGeneration() {
    uint64_t newGen = 0;
    std::vector<std::shared_ptr<RenderTask>> cancelledTasks;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        newGen = generation.fetch_add(1, std::memory_order_acq_rel) + 1;

        for (auto& task: queuedTasks) {
            task->cancelled.store(true, std::memory_order_release);
            cancelledTasks.push_back(std::move(task));
        }
        queuedTasks.clear();
        for (auto& [key, task]: activeTasks) {
            task->cancelled.store(true, std::memory_order_release);
        }
        activeTasks.clear();
    }

    for (auto& task: cancelledTasks) {
        fulfillCancelled(task);
    }
    idleCv.notify_all();
    return newGen;
}

void PdfRenderPool::cancelOutsidePages(const std::unordered_set<size_t>& keepPages) {
    std::vector<std::shared_ptr<RenderTask>> cancelledTasks;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        auto keepIt = queuedTasks.begin();
        for (auto it = queuedTasks.begin(); it != queuedTasks.end(); ++it) {
            if (keepPages.find((*it)->pdfPageNo) == keepPages.end()) {
                (*it)->cancelled.store(true, std::memory_order_release);
                cancelledTasks.push_back(std::move(*it));
            } else {
                if (keepIt != it) {
                    *keepIt = std::move(*it);
                }
                ++keepIt;
            }
        }
        queuedTasks.erase(keepIt, queuedTasks.end());

        for (auto it = activeTasks.begin(); it != activeTasks.end();) {
            if (keepPages.find(it->second->pdfPageNo) == keepPages.end()) {
                it->second->cancelled.store(true, std::memory_order_release);
                it = activeTasks.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (auto& task: cancelledTasks) {
        fulfillCancelled(task);
    }
    idleCv.notify_all();
}

void PdfRenderPool::waitForIdle() {
    std::unique_lock<std::mutex> lock(queueMutex);
    idleCv.wait(lock, [this]() { return queuedTasks.empty() && activeWorkers == 0; });
}

void PdfRenderPool::shutdown() {
    std::vector<std::shared_ptr<RenderTask>> cancelledTasks;
    std::vector<std::thread> threadsToJoin;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        if (stopped && workers.empty()) {
            return;
        }
        stopped = true;
        generation.fetch_add(1, std::memory_order_acq_rel);

        for (auto& task: queuedTasks) {
            task->cancelled.store(true, std::memory_order_release);
            cancelledTasks.push_back(std::move(task));
        }
        queuedTasks.clear();
        for (auto& [key, task]: activeTasks) {
            task->cancelled.store(true, std::memory_order_release);
        }
        activeTasks.clear();
        threadsToJoin.swap(workers);
    }

    for (auto& task: cancelledTasks) {
        fulfillCancelled(task);
    }

    queueCv.notify_all();
    idleCv.notify_all();

    for (auto& t: threadsToJoin) {
        if (t.joinable()) {
            t.join();
        }
    }
}

uint64_t PdfRenderPool::getCurrentGeneration() const { return generation.load(std::memory_order_acquire); }

size_t PdfRenderPool::getWorkerCount() const { return workerCount; }

void PdfRenderPool::fulfillCancelled(const std::shared_ptr<RenderTask>& task) {
    if (!task) {
        return;
    }
    if (!task->promiseFulfilled.exchange(true, std::memory_order_acq_rel)) {
        RenderedPageResult res;
        res.success = false;
        res.cancelled = true;
        res.generation = task->key.generation;
        res.pdfPageNo = task->pdfPageNo;
        res.targetZoom = task->targetZoom;
        res.deviceScaleX = task->deviceScaleX;
        res.deviceScaleY = task->deviceScaleY;
        task->promise.set_value(std::move(res));
    }
}

void PdfRenderPool::workerLoop() {
    uint64_t localDocGen = 0;
    SrbPdfDocument workerDoc;

    while (true) {
        std::shared_ptr<RenderTask> task;
        SrbPdfDocument docToClone;
        uint64_t targetDocGen = 0;
        bool needReclone = false;

        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueCv.wait(lock, [this]() { return stopped || !queuedTasks.empty(); });
            if (stopped && queuedTasks.empty()) {
                return;
            }

            auto bestIt = std::min_element(queuedTasks.begin(), queuedTasks.end(),
                                           [](const std::shared_ptr<RenderTask>& a, const std::shared_ptr<RenderTask>& b) {
                                               const int pa = static_cast<int>(a->priority);
                                               const int pb = static_cast<int>(b->priority);
                                               if (pa != pb) {
                                                   return pa < pb;
                                               }
                                               return a->seqId < b->seqId;
                                           });

            task = std::move(*bestIt);
            queuedTasks.erase(bestIt);
            task->inFlight = true;
            ++activeWorkers;

            if (docGeneration != localDocGen && !task->cancelled.load(std::memory_order_acquire)) {
                docToClone = sourceDoc;
                targetDocGen = docGeneration;
                needReclone = true;
            }
        }

        if (needReclone) {
            workerDoc = docToClone.cloneForWorker();
            localDocGen = targetDocGen;
        }

        RenderedPageResult result;
        result.generation = task->key.generation;
        result.pdfPageNo = task->pdfPageNo;
        result.targetZoom = task->targetZoom;
        result.deviceScaleX = task->deviceScaleX;
        result.deviceScaleY = task->deviceScaleY;

        const bool isCancelled =
                task->cancelled.load(std::memory_order_acquire) ||
                task->key.generation != generation.load(std::memory_order_acquire);

        if (isCancelled) {
            result.cancelled = true;
            result.success = false;
        } else if (workerDoc.isLoaded() && task->pdfPageNo < workerDoc.getPageCount()) {
            if (SrbPdfPageSPtr page = workerDoc.getPage(task->pdfPageNo)) {
                if (!task->cancelled.load(std::memory_order_acquire) &&
                    task->key.generation == generation.load(std::memory_order_acquire)) {
                    const double pageW = page->getWidth();
                    const double pageH = page->getHeight();
                    if (pageW > 0.0 && pageH > 0.0) {
                        const int devW = std::max(1, ceil_cast<int>(pageW * task->targetZoom));
                        const int devH = std::max(1, ceil_cast<int>(pageH * task->targetZoom));
                        const int physW = std::max(1, ceil_cast<int>(static_cast<double>(devW) * task->deviceScaleX));
                        const int physH = std::max(1, ceil_cast<int>(static_cast<double>(devH) * task->deviceScaleY));

                        srb::util::CairoSurfaceSPtr surf(
                                cairo_image_surface_create(CAIRO_FORMAT_ARGB32, physW, physH), srb::util::adopt);
                        if (surf && cairo_surface_status(surf.get()) == CAIRO_STATUS_SUCCESS) {
                            cairo_surface_set_device_scale(surf.get(), task->deviceScaleX, task->deviceScaleY);
                            srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);
                            cairo_scale(cr.get(), task->targetZoom, task->targetZoom);
                            page->render(cr.get());
                            cr.reset();
                            cairo_surface_flush(surf.get());

                            const int stride = cairo_image_surface_get_stride(surf.get());
                            const int height = cairo_image_surface_get_height(surf.get());
                            if (stride > 0 && height > 0) {
                                result.memoryBytes = static_cast<size_t>(stride) * static_cast<size_t>(height);
                                result.pageWidth = pageW;
                                result.pageHeight = pageH;
                                result.deviceWidth = devW;
                                result.deviceHeight = devH;
                                result.surface = std::move(surf);
                                result.success = true;
                            }
                        }
                    }
                } else {
                    result.cancelled = true;
                    result.success = false;
                }
            }
        }

        std::vector<CompletionCallback> callbacksToRun;
        bool shouldRunCallbacks = false;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            if (auto it = activeTasks.find(task->key); it != activeTasks.end() && it->second == task) {
                activeTasks.erase(it);
            }
            if (result.success && !task->cancelled.load(std::memory_order_acquire) &&
                task->key.generation == generation.load(std::memory_order_acquire)) {
                callbacksToRun.swap(task->onCompletes);
                shouldRunCallbacks = true;
            }
        }

        if (shouldRunCallbacks) {
            for (const auto& cb: callbacksToRun) {
                if (cb) {
                    cb(result);
                }
            }
        }

        if (!task->promiseFulfilled.exchange(true, std::memory_order_acq_rel)) {
            task->promise.set_value(std::move(result));
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex);
            --activeWorkers;
            if (queuedTasks.empty() && activeWorkers == 0) {
                idleCv.notify_all();
            }
        }
    }
}

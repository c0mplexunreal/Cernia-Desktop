#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace cernia::media {

class RowWorkerPool {
public:
    static RowWorkerPool& instance() {
        static RowWorkerPool pool;
        return pool;
    }

    int totalThreads() const { return totalThreads_; }

    template <typename Fn>
    void run(int totalRows, Fn&& fn, int minRowsPerChunk) {
        if (totalRows <= 0) return;
        const int minChunk = std::max(1, minRowsPerChunk);
        if (totalRows < minChunk * 2) {
            fn(0, totalRows);
            return;
        }

        using FnType = std::remove_reference_t<Fn>;
        std::lock_guard<std::mutex> dispatchLock(dispatchMutex_);

        int slices = std::min(totalThreads_, std::max(2, totalRows / minChunk));
        slices = std::min(slices, totalRows);
        if (slices <= 1) {
            fn(0, totalRows);
            return;
        }

        FnType* fnPtr = &fn;
        Job localJob;
        localJob.ctx = static_cast<void*>(fnPtr);
        localJob.invoke = [](void* ctx, int start, int end) {
            (*static_cast<FnType*>(ctx))(start, end);
        };
        localJob.totalRows = totalRows;
        localJob.slices = slices;

        remaining_.store(slices, std::memory_order_release);
        nextSlice_.store(1, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> jobLock(jobMutex_);
            job_ = localJob;
            ++generation_;
        }
        startCv_.notify_all();

        localJob.invoke(localJob.ctx, rangeStart(totalRows, 0, slices), rangeEnd(totalRows, 0, slices));
        finishSlice();

        std::unique_lock<std::mutex> doneLock(doneMutex_);
        doneCv_.wait(doneLock, [&]() {
            return remaining_.load(std::memory_order_acquire) == 0;
        });
    }

private:
    struct Job {
        void* ctx = nullptr;
        void (*invoke)(void*, int, int) = nullptr;
        int totalRows = 0;
        int slices = 0;
    };

    static int rangeStart(int totalRows, int index, int slices) {
        return static_cast<int>((static_cast<int64_t>(totalRows) * index) / slices);
    }

    static int rangeEnd(int totalRows, int index, int slices) {
        return static_cast<int>((static_cast<int64_t>(totalRows) * (index + 1)) / slices);
    }

    RowWorkerPool() {
        const unsigned raw = std::thread::hardware_concurrency();
        const int hw = raw == 0 ? 2 : static_cast<int>(raw);
        totalThreads_ = std::clamp(hw, 2, 8);
        const int workerCount = totalThreads_ - 1;
        workers_.reserve(static_cast<size_t>(workerCount));
        for (int i = 0; i < workerCount; ++i) {
            workers_.emplace_back([this]() { workerLoop(); });
        }
    }

    ~RowWorkerPool() {
        {
            std::lock_guard<std::mutex> lock(jobMutex_);
            stop_ = true;
            ++generation_;
        }
        startCv_.notify_all();
        for (std::thread& worker : workers_) {
            if (worker.joinable()) worker.join();
        }
    }

    RowWorkerPool(const RowWorkerPool&) = delete;
    RowWorkerPool& operator=(const RowWorkerPool&) = delete;

    void finishSlice() {
        if (remaining_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            std::lock_guard<std::mutex> lock(doneMutex_);
            doneCv_.notify_one();
        }
    }

    void workerLoop() {
        uint64_t seenGeneration = 0;
        while (true) {
            Job job;
            int slice = -1;
            {
                std::unique_lock<std::mutex> lock(jobMutex_);
                startCv_.wait(lock, [&]() {
                    return stop_ || generation_ != seenGeneration;
                });
                if (stop_) return;
                seenGeneration = generation_;
                job = job_;
                slice = nextSlice_.fetch_add(1, std::memory_order_acq_rel);
            }
            if (slice >= job.slices) continue;
            job.invoke(
                job.ctx,
                rangeStart(job.totalRows, slice, job.slices),
                rangeEnd(job.totalRows, slice, job.slices));
            finishSlice();
        }
    }

    int totalThreads_ = 2;
    std::vector<std::thread> workers_;
    std::mutex dispatchMutex_;
    std::mutex jobMutex_;
    std::mutex doneMutex_;
    std::condition_variable startCv_;
    std::condition_variable doneCv_;
    std::atomic<int> remaining_{0};
    std::atomic<int> nextSlice_{0};
    uint64_t generation_ = 0;
    bool stop_ = false;
    Job job_;
};

template <typename Fn>
inline void parallelForRows(int totalRows, Fn&& fn, int minRowsPerChunk = 32) {
    RowWorkerPool::instance().run(totalRows, std::forward<Fn>(fn), minRowsPerChunk);
}

}

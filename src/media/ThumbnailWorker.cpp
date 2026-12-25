#include "media/ThumbnailWorker.h"

#include <algorithm>

namespace cernia::media {
namespace {

double estimateLuma(const DecodedFrame& frame) {
    if (!frame.rgba || frame.width <= 0 || frame.height <= 0) {
        return 0.0;
    }
    const uint8_t* data = frame.rgba->data();
    const int stepX = std::max(1, frame.width / 16);
    const int stepY = std::max(1, frame.height / 16);
    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < frame.height; y += stepY) {
        for (int x = 0; x < frame.width; x += stepX) {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(frame.width) + static_cast<size_t>(x)) * 4;
            const double r = data[idx];
            const double g = data[idx + 1];
            const double b = data[idx + 2];
            sum += 0.299 * r + 0.587 * g + 0.114 * b;
            ++count;
        }
    }
    return count > 0 ? sum / static_cast<double>(count) : 0.0;
}

}

bool generateThumbnailSync(
    const std::string& utf8Path,
    int64_t durationMs,
    int maxEdge,
    DecodedFrame& outFrame,
    std::string& errorOut) {
    const int64_t firstMs = durationMs >= 1000 ? 750 : std::max<int64_t>(0, durationMs / 10);
    DecodedFrame first;
    if (!decodeSingleFrameSync(utf8Path, firstMs, first, errorOut, maxEdge)) {
        if (!decodeSingleFrameSync(utf8Path, 0, outFrame, errorOut, maxEdge)) {
            return false;
        }
        return true;
    }

    if (estimateLuma(first) >= 14.0 || durationMs < 1500) {
        outFrame = std::move(first);
        return true;
    }

    const int64_t fallbackMs = std::min<int64_t>(3000, durationMs / 4);
    DecodedFrame second;
    std::string err2;
    if (decodeSingleFrameSync(utf8Path, fallbackMs, second, err2, maxEdge) &&
        estimateLuma(second) > estimateLuma(first)) {
        outFrame = std::move(second);
        return true;
    }
    outFrame = std::move(first);
    return true;
}

ThumbnailWorker::ThumbnailWorker(ReadyCallback onReady)
    : onReady_(std::move(onReady))
    , worker_(&ThumbnailWorker::workerLoop, this) {}

ThumbnailWorker::~ThumbnailWorker() {
    stop();
}

void ThumbnailWorker::enqueue(const std::string& utf8Path, int64_t durationMs) {
    if (utf8Path.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        queue_.push_back(Job{utf8Path, durationMs});
    }
    cv_.notify_one();
}

void ThumbnailWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        queue_.clear();
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void ThumbnailWorker::workerLoop() {
    while (true) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || !queue_.empty(); });
            if (stopping_) break;
            job = std::move(queue_.front());
            queue_.pop_front();
        }

        DecodedFrame frame;
        std::string err;
        if (generateThumbnailSync(job.utf8Path, job.durationMs, 160, frame, err) && onReady_) {
            onReady_(job.utf8Path, std::move(frame));
        }
    }
}

}


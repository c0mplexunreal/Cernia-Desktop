#pragma once

#include "media/FrameDecoder.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace cernia::media {

bool generateThumbnailSync(
    const std::string& utf8Path,
    int64_t durationMs,
    int maxEdge,
    DecodedFrame& outFrame,
    std::string& errorOut);

class ThumbnailWorker {
public:
    using ReadyCallback = std::function<void(const std::string& utf8Path, DecodedFrame&& frame)>;

    explicit ThumbnailWorker(ReadyCallback onReady);
    ~ThumbnailWorker();

    ThumbnailWorker(const ThumbnailWorker&) = delete;
    ThumbnailWorker& operator=(const ThumbnailWorker&) = delete;

    void enqueue(const std::string& utf8Path, int64_t durationMs);
    void stop();

private:
    struct Job {
        std::string utf8Path;
        int64_t durationMs = 0;
    };

    void workerLoop();

    ReadyCallback onReady_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Job> queue_;
    bool stopping_ = false;
    std::thread worker_;
};

}


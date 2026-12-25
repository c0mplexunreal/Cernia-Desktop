#pragma once

#include "media/FrameDecoder.h"

#include <QString>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cernia::media {

struct FilmstripRequest {
    QString key;
    std::string utf8Path;
    int64_t sourceMs = 0;
};

bool decodeFilmstripTileSync(
    const std::string& utf8Path,
    int64_t targetMs,
    int tileW,
    int tileH,
    DecodedFrame& outFrame,
    std::string& errorOut);

class FilmstripWorker {
public:
    using TileReadyCallback = std::function<void(const QString& key, DecodedFrame&& frame)>;

    explicit FilmstripWorker(TileReadyCallback onReady);
    ~FilmstripWorker();

    FilmstripWorker(const FilmstripWorker&) = delete;
    FilmstripWorker& operator=(const FilmstripWorker&) = delete;

    void replacePendingBatch(uint64_t generation, std::vector<FilmstripRequest> requests);
    void cancelAll();
    void stop();

private:
    void workerLoop();

    TileReadyCallback onReady_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<FilmstripRequest> pending_;
    std::atomic<uint64_t> activeGen_{0};
    bool hasWork_ = false;
    bool stopping_ = false;
    std::thread worker_;
};

}


#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cernia::media {

constexpr int kWaveformPeakStepMs = 20; // 50 peaks per second

bool extractWaveformPeaksSync(
    const std::string& utf8Path,
    std::vector<float>& peaksOut,
    std::string& errorOut,
    int stepMs = kWaveformPeakStepMs);

class WaveformWorker {
public:
    using ReadyCallback = std::function<void(int sourceId, std::vector<float>&& peaks)>;

    explicit WaveformWorker(ReadyCallback onReady);
    ~WaveformWorker();

    WaveformWorker(const WaveformWorker&) = delete;
    WaveformWorker& operator=(const WaveformWorker&) = delete;

    void enqueue(int sourceId, const std::string& utf8Path);
    void clearPending();
    void stop();

private:
    struct Job {
        int sourceId = 0;
        std::string utf8Path;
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

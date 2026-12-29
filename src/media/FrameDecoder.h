#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace cernia::media {

struct DecodedFrame {
    int width = 0;
    int height = 0;
    int64_t ptsMs = 0;
    int64_t timelinePtsMs = 0;
    uint64_t generation = 0;
    uint64_t frameId = 0;
    bool hwDecoded = false;
    std::string sourcePath;
    std::shared_ptr<std::vector<uint8_t>> rgba;
};

struct DecoderSegment {
    int64_t timelineStartMs = 0;
    int64_t timelineEndMs = 0;
    std::string utf8Path;
    int64_t sourceInMs = 0;
    double speed = 1.0;
};

class FrameDecoder {
public:
    using FrameCallback = std::function<void(DecodedFrame&&)>;
    using ErrorCallback = std::function<void(const std::string&, uint64_t)>;

    explicit FrameDecoder(
        FrameCallback onScrubFrame,
        ErrorCallback onError = {},
        std::shared_ptr<std::atomic<uint64_t>> sharedFrameIdCounter = {});
    ~FrameDecoder();

    FrameDecoder(const FrameDecoder&) = delete;
    FrameDecoder& operator=(const FrameDecoder&) = delete;

    uint64_t requestScrubFrame(const std::string& utf8Path, int64_t targetMs);
    uint64_t startPlayback(std::vector<DecoderSegment> segments, int64_t startTimelineMs);
    void pausePlayback();
    bool popDuePlaybackFrame(uint64_t playbackGen, int64_t currentTimelineMs, DecodedFrame& outFrame, bool& reachedEof);

    void clear();
    void stop();
    void setMaxPreviewEdge(int maxEdge);

private:
    enum class Mode {
        Idle,
        Scrub,
        Playback,
    };

    struct ScrubRequest {
        std::string path;
        int64_t targetMs = 0;
        uint64_t generation = 0;
        bool clearOnly = false;
    };

    struct PlaybackJob {
        std::vector<DecoderSegment> segments;
        int64_t startTimelineMs = 0;
        uint64_t generation = 0;
    };

    void workerLoop();
    uint64_t nextFrameId();

    FrameCallback onScrubFrame_;
    ErrorCallback onError_;
    std::shared_ptr<std::atomic<uint64_t>> sharedFrameIdCounter_;

    std::mutex reqMutex_;
    std::condition_variable reqCv_;
    Mode mode_ = Mode::Idle;
    std::optional<ScrubRequest> pendingScrub_;
    std::optional<PlaybackJob> pendingPlayback_;
    std::atomic<uint64_t> activeScrubGen_{0};
    std::atomic<uint64_t> activePlaybackGen_{0};
    std::atomic<int> maxPreviewEdge_{1920};
    bool stopping_ = false;

    std::mutex queueMutex_;
    std::condition_variable queueNotFullCv_;
    std::deque<DecodedFrame> playbackQueue_;
    uint64_t queuePlaybackGen_ = 0;
    bool playbackEof_ = false;

    std::thread worker_;
};

bool isD3D11VaAvailable();
void setD3D11VaEnabled(bool enabled);
bool isD3D11VaEnabled();
std::shared_ptr<void> acquireSharedD3D11VaDevice();

bool decodeSingleFrameSync(
    const std::string& utf8Path,
    int64_t targetMs,
    DecodedFrame& outFrame,
    std::string& errorOut,
    int maxEdge = 1920,
    bool allowHw = false);

}

#pragma once

#include "audio/IAudioOutput.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cernia::audio {

class WasapiAudioOutput final : public IAudioOutput {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;
    static constexpr size_t kRingCapacitySamples = static_cast<size_t>(kSampleRate) * kChannels * 2;

    WasapiAudioOutput() = default;
    ~WasapiAudioOutput() override;

    std::string backendName() const override;
    bool initialize() override;
    void shutdown() override;
    bool isInitialized() const override;

    bool start() override;
    void stopAndFlush() override;
    void setVolume(float volume) override;
    void setMuted(bool muted) override;
    int64_t playedMs() const override;

    bool isDeviceActive() const { return running_.load(std::memory_order_acquire) && !deviceLost_.load(std::memory_order_acquire); }
    bool writePcm(const float* interleavedStereo, size_t frameCount, const std::atomic<bool>& cancelFlag);
    void clearRing();

private:
    void renderLoop();
    size_t readRing(float* dst, size_t maxFrames);
    size_t bufferedFrames() const;

    mutable std::mutex ringMutex_;
    std::condition_variable ringNotFullCv_;
    std::vector<float> ring_ = std::vector<float>(kRingCapacitySamples, 0.0f);
    size_t readPos_ = 0;
    size_t writePos_ = 0;
    size_t countSamples_ = 0;

    std::mutex infoMutex_;
    std::string deviceName_ = "WASAPI (No audio device)";

    std::atomic<bool> initialized_{false};
    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> deviceLost_{false};
    std::atomic<float> volume_{1.0f};
    std::atomic<bool> muted_{false};
    std::atomic<int64_t> playedFrames_{0};
    std::atomic<int64_t> submittedFrames_{0};
    std::atomic<int64_t> paddingFrames_{0};

    std::atomic<size_t> maxBufferedFrames_{kSampleRate * 60 / 1000};
    void* stopEvent_ = nullptr;
    std::thread renderThread_;
};

}


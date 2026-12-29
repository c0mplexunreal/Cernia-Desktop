#pragma once

#include "timeline/KeyframeTrack.h"
#include "timeline/LiveTrackFlags.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace cernia::audio {
class WasapiAudioOutput;
}

namespace cernia::media {

struct MixerAudioClip {
    int clipId = -1;
    int trackIndex = 0;
    int64_t timelineStartMs = 0;
    int64_t timelineEndMs = 0;
    int64_t sourceInMs = 0;
    std::string utf8Path;
    float volume = 1.0f;
    int64_t clipStartMs = 0;
    int64_t clipDurationMs = 0;
    int64_t fadeInMs = 0;
    int64_t fadeOutMs = 0;
    double speed = 1.0;
    std::vector<cernia::timeline::Keyframe> volumeKeyframes;
    std::vector<cernia::timeline::Keyframe> speedKeyframes;
};

double evaluateMixerClipSpeedAt(const MixerAudioClip& clip, int64_t timelineMs);
float evaluateMixerClipVolumeAt(const MixerAudioClip& clip, int64_t timelineMs, float fallbackVolume);
int64_t integrateMixerClipSourceMs(const MixerAudioClip& clip, int64_t timelineMs);

struct MixerJob {
    int64_t startMs = 0;
    int64_t endMs = 0;
    bool useAudioTracks = false;
    std::vector<std::vector<MixerAudioClip>> clipsByTrack;
};

void mixAndClampFloat(float* dst, const float* src, size_t sampleCount, float gain);

class AudioMixerEngine {
public:
    AudioMixerEngine(
        cernia::audio::WasapiAudioOutput* output,
        std::shared_ptr<cernia::timeline::LiveTrackFlags> trackFlags);
    ~AudioMixerEngine();

    AudioMixerEngine(const AudioMixerEngine&) = delete;
    AudioMixerEngine& operator=(const AudioMixerEngine&) = delete;

    void startPlayback(MixerJob job);
    void setClipVolume(int clipId, float volume);
    void pause();
    void stop();

private:
    void workerLoop();
    void runJob(const MixerJob& job, const std::atomic<bool>& cancelFlag);
    float lookupClipVolume(int clipId, float fallback) const;

    cernia::audio::WasapiAudioOutput* output_ = nullptr;
    std::shared_ptr<cernia::timeline::LiveTrackFlags> trackFlags_;

    mutable std::mutex volMutex_;
    std::unordered_map<int, float> liveClipVolumes_;

    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<MixerJob> pendingJob_;
    std::atomic<bool> cancelCurrent_{false};
    bool stopping_ = false;
    std::thread worker_;
};

}

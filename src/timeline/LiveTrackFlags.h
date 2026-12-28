#pragma once

#include <array>
#include <atomic>

namespace cernia::timeline {

struct LiveTrackFlags {
    static constexpr int kMaxTracks = 8;

    std::array<std::atomic<bool>, kMaxTracks> visible{};
    std::array<std::atomic<bool>, kMaxTracks> muted{};
    std::array<std::atomic<bool>, kMaxTracks> audioMuted{};
    std::atomic<bool> masterMuted{false};

    LiveTrackFlags() {
        for (int i = 0; i < kMaxTracks; ++i) {
            visible[static_cast<size_t>(i)].store(true, std::memory_order_relaxed);
            muted[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
            audioMuted[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
        }
    }

    bool isTrackVisible(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isTrackMuted(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               muted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isTrackAudible(int trackIndex) const {
        if (masterMuted.load(std::memory_order_acquire)) return false;
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire) &&
               !muted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isAudioTrackMuted(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               audioMuted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isAudioTrackAudible(int trackIndex) const {
        if (masterMuted.load(std::memory_order_acquire)) return false;
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               !audioMuted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }
};

}

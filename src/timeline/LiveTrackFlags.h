#pragma once

#include <array>
#include <atomic>

namespace cernia::timeline {

struct LiveTrackFlags {
    static constexpr int kMaxTracks = 8;

    std::array<std::atomic<bool>, kMaxTracks> visible{};
    std::array<std::atomic<bool>, kMaxTracks> muted{};
    std::array<std::atomic<bool>, kMaxTracks> solo{};
    std::array<std::atomic<bool>, kMaxTracks> audioMuted{};
    std::array<std::atomic<bool>, kMaxTracks> audioSolo{};
    std::atomic<bool> masterMuted{false};

    LiveTrackFlags() {
        for (int i = 0; i < kMaxTracks; ++i) {
            visible[static_cast<size_t>(i)].store(true, std::memory_order_relaxed);
            muted[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
            solo[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
            audioMuted[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
            audioSolo[static_cast<size_t>(i)].store(false, std::memory_order_relaxed);
        }
    }

    bool hasAnyVideoSolo() const {
        for (int i = 0; i < kMaxTracks; ++i) {
            if (solo[static_cast<size_t>(i)].load(std::memory_order_acquire)) return true;
        }
        return false;
    }

    bool hasAnyAudioSolo() const {
        for (int i = 0; i < kMaxTracks; ++i) {
            if (audioSolo[static_cast<size_t>(i)].load(std::memory_order_acquire)) return true;
        }
        return false;
    }

    bool hasAnySolo() const {
        return hasAnyVideoSolo() || hasAnyAudioSolo();
    }

    bool isTrackVisible(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isTrackSolo(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               solo[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isTrackVisibleEffective(int trackIndex) const {
        if (trackIndex < 0 || trackIndex >= kMaxTracks) return false;
        if (!visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire)) return false;
        if (hasAnyVideoSolo()) return solo[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
        return true;
    }

    bool isTrackMuted(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               muted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isTrackAudible(int trackIndex) const {
        if (masterMuted.load(std::memory_order_acquire)) return false;
        if (trackIndex < 0 || trackIndex >= kMaxTracks) return false;
        if (hasAnySolo()) return solo[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire) &&
                                 visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire) &&
                                 !muted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
        return visible[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire) &&
               !muted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isAudioTrackMuted(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               audioMuted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isAudioTrackSolo(int trackIndex) const {
        return trackIndex >= 0 && trackIndex < kMaxTracks &&
               audioSolo[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }

    bool isAudioTrackAudible(int trackIndex) const {
        if (masterMuted.load(std::memory_order_acquire)) return false;
        if (trackIndex < 0 || trackIndex >= kMaxTracks) return false;
        if (hasAnySolo()) return audioSolo[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire) &&
                                 !audioMuted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
        return !audioMuted[static_cast<size_t>(trackIndex)].load(std::memory_order_acquire);
    }
};

}

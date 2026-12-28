#pragma once

#include "timeline/TimelineModel.h"

#include <QImage>
#include <QString>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cernia::exporter {

struct PreRenderedVectorLayer {
    QImage image;
    double centerShiftX = 0.0;
    double centerShiftY = 0.0;
};

struct ExportJobSpec {
    int width = 1920;
    int height = 1080;
    int sequenceWidth = 1920;
    int sequenceHeight = 1080;
    double fps = 30.0;
    int fpsNum = 30;
    int fpsDen = 1;
    QString background = QStringLiteral("#000000");

    std::vector<TrackState> tracks;
    std::vector<TrackState> audioTracks;
    std::vector<TimelineClip> clips;
    std::unordered_map<int, QImage> textImages;
    std::unordered_map<int, PreRenderedVectorLayer> vectorLayers;
    std::unordered_map<int, std::vector<PreRenderedVectorLayer>> animatedTextFrames;
    qint64 totalDurationMs = 0;

    QString outputPath;
    QString codec = QStringLiteral("h264");
    bool preferNvenc = true;
    int64_t videoBitrateBps = 10'000'000;
    int audioBitrateBps = 192'000;

    // Optional override for unit tests to force NVENC open failure and test CPU fallback.
    std::string forceNvencEncoderName;
};

struct ExportProgress {
    std::atomic<int64_t> currentFrame{0};
    std::atomic<int64_t> totalFrames{0};
    std::atomic<bool> done{false};
    std::atomic<bool> succeeded{false};
    std::atomic<bool> cancelled{false};
    std::atomic<bool> usedFallback{false};
};

struct ExportResult {
    bool ok = false;
    bool cancelled = false;
    bool usedFallback = false;
    std::string actualEncoderName;
    std::string errorMessage;
    int64_t framesWritten = 0;
};

inline void computeFpsRational(double fps, int& numOut, int& denOut) {
    const double clamped = (!std::isfinite(fps) || fps <= 0.5) ? 30.0 : std::clamp(fps, 1.0, 240.0);
    if (std::abs(clamped - 23.976) < 0.015 || std::abs(clamped - (24000.0 / 1001.0)) < 0.005) {
        numOut = 24000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - 29.97) < 0.015 || std::abs(clamped - (30000.0 / 1001.0)) < 0.005) {
        numOut = 30000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - 59.94) < 0.015 || std::abs(clamped - (60000.0 / 1001.0)) < 0.005) {
        numOut = 60000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - std::round(clamped)) < 0.001) {
        numOut = std::max(1, static_cast<int>(std::llround(clamped)));
        denOut = 1;
        return;
    }
    numOut = std::max(1, static_cast<int>(std::llround(clamped * 1000.0)));
    denOut = 1000;
}

inline int makeEvenDimension(int v, int minVal, int maxVal) {
    const int clamped = std::clamp(v, minVal, maxVal);
    return std::max(minVal, (clamped / 2) * 2);
}

inline int64_t computeTotalFrames(qint64 totalDurationMs, int fpsNum, int fpsDen) {
    if (totalDurationMs <= 0 || fpsNum <= 0 || fpsDen <= 0) return 0;
    const double exact = (static_cast<double>(totalDurationMs) / 1000.0) *
                         (static_cast<double>(fpsNum) / static_cast<double>(fpsDen));
    return std::max<int64_t>(1, static_cast<int64_t>(std::ceil(exact - 1e-6)));
}

inline int64_t frameIndexToTimelineMs(int64_t frameIndex, int fpsNum, int fpsDen) {
    if (frameIndex <= 0 || fpsNum <= 0 || fpsDen <= 0) return 0;
    const double sec = (static_cast<double>(frameIndex) * static_cast<double>(fpsDen)) /
                       static_cast<double>(fpsNum);
    return static_cast<int64_t>(std::llround(sec * 1000.0));
}

}

#pragma once

#include <QImage>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cernia::exporter {

class SequentialVideoReader {
public:
    SequentialVideoReader();
    ~SequentialVideoReader();

    SequentialVideoReader(const SequentialVideoReader&) = delete;
    SequentialVideoReader& operator=(const SequentialVideoReader&) = delete;

    bool open(const std::string& utf8Path, int clipId, int64_t initialSourceMs);
    void close();

    int activeClipId() const;
    bool isOpen() const;

    // Reads forward sequentially to targetSourceMs; only seeks if jumping backward or > 2000ms ahead.
    bool readFrameAt(int64_t targetSourceMs, QImage& outRgba, int64_t frameStepMs = 16);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class SequentialAudioReader {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;

    SequentialAudioReader();
    ~SequentialAudioReader();

    SequentialAudioReader(const SequentialAudioReader&) = delete;
    SequentialAudioReader& operator=(const SequentialAudioReader&) = delete;

    bool open(const std::string& utf8Path, int clipId, int64_t seekSourceMs);
    void close();

    int activeClipId() const;
    bool hasAudio() const;

    // Reads interleaved float32 stereo 48kHz samples (wantFrames * 2 floats).
    // Flushes SwrContext at EOF so no trailing audio is dropped.
    size_t readInterleavedFrames(float* dst, size_t wantFrames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}

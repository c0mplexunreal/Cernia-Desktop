#pragma once

#include <cstdint>
#include <string>

namespace cernia::media {

struct MediaInfo {
    bool valid = false;
    std::string errorMessage;
    std::string filePath;
    std::string fileName;
    std::string containerFormat;
    std::string containerLongName;
    int64_t fileSizeBytes = 0;
    double durationSec = 0.0;
    int64_t totalBitrateBps = 0;
    bool hasVideo = false;
    std::string videoCodec;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    std::string pixelFormat;
    bool hasAudio = false;
    std::string audioCodec;
    int audioSampleRate = 0;
    int audioChannels = 0;
};

MediaInfo probeMediaFile(const std::string& utf8Path);

}


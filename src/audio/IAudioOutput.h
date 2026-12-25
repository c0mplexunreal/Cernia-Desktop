#pragma once

#include <cstdint>
#include <string>

namespace cernia::audio {

class IAudioOutput {
public:
    virtual ~IAudioOutput() = default;
    virtual std::string backendName() const = 0;
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
    virtual bool isInitialized() const = 0;

    virtual bool start() = 0;
    virtual void stopAndFlush() = 0;
    virtual void setVolume(float volume) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual int64_t playedMs() const = 0;
};

}

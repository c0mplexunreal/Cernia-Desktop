#pragma once

#include <string>

namespace cernia::render {

class IVideoRenderer {
public:
    virtual ~IVideoRenderer() = default;
    virtual std::string backendName() const = 0;
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
    virtual bool isInitialized() const = 0;
};

}


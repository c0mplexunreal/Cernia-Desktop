#pragma once

#include "render/IVideoRenderer.h"

#include <string>

namespace cernia::render {

class D3DRenderStub final : public IVideoRenderer {
public:
    std::string backendName() const override;
    bool initialize() override;
    void shutdown() override;
    bool isInitialized() const override;

    std::string adapterName() const;

private:
    bool initialized_ = false;
    std::string adapterName_ = "Unknown GPU";
};

}


#pragma once

#include <string>

namespace cernia::media {

struct EncoderProbeResult {
    bool nvencAvailable = false;
    bool h264NvencAvailable = false;
    bool hevcNvencAvailable = false;
    std::string activeBackend;
    std::string selectedEncoder;
    std::string detailMessage;
};

EncoderProbeResult detectVideoEncoder();

}


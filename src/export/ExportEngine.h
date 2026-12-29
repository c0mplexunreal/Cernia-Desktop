#pragma once

#include "export/ExportTypes.h"

#include <atomic>
#include <string>
#include <vector>

namespace cernia::exporter {

struct AvailableEncoders {
    bool h264Nvenc = false;
    bool hevcNvenc = false;
    bool h264Cpu = false;
    bool hevcCpu = false;
    bool aac = false;
};

AvailableEncoders probeExportEncoders();

ExportResult runExportJob(
    const ExportJobSpec& spec,
    ExportProgress& progress,
    const std::atomic<bool>& cancelFlag);

}

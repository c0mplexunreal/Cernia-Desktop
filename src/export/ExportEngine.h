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

// Synchronous export function; call from a background std::thread.
// Writes to <outputPath>.part, commits atomically via rename on success,
// and deletes <outputPath>.part on cancel or error.
ExportResult runExportJob(
    const ExportJobSpec& spec,
    ExportProgress& progress,
    const std::atomic<bool>& cancelFlag);

}

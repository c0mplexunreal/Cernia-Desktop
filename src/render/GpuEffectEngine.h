#pragma once

#include "media/LayerEffectProcessor.h"

#include <QImage>

#include <string>
#include <vector>

namespace cernia::render {

bool isGpuEffectsAvailable();
void setGpuEffectsEnabled(bool enabled);
bool isGpuEffectsEnabled();
std::string gpuEffectsDeviceName();
bool isEffectGpuSupported(const QString& type);

// Executes a contiguous batch of GPU-supported effects in VRAM with a single upload + readback.
// Returns true if processed on GPU; false triggers transparent CPU fallback.
bool runGpuEffectBatch(
    QImage& rgbaImage,
    const std::vector<cernia::media::LayerEffect>& batch,
    double scale,
    double timeSec);

// Executes velocity-based motion blur on GPU. Returns false to fall back to CPU.
bool runGpuMotionBlur(
    QImage& rgbaImage,
    double dx,
    double dy,
    double dRotRad,
    double dScale,
    int samples);

void shutdownGpuEffects();

}

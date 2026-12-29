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

bool runGpuEffectBatch(
    QImage& rgbaImage,
    const std::vector<cernia::media::LayerEffect>& batch,
    double scale,
    double timeSec);

bool runGpuMotionBlur(
    QImage& rgbaImage,
    double dx,
    double dy,
    double dRotRad,
    double dScale,
    int samples);

void shutdownGpuEffects();

}

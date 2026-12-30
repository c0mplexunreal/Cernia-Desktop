#pragma once

#include <QString>
#include <QVariantMap>

namespace cernia::media {

struct HardwareReport {
    QString cpuName;
    int cpuCores = 1;
    qint64 totalRamMb = 0;
    qint64 availRamMb = 0;
    QString gpuName;
    qint64 dedicatedVramMb = 0;
    int screenWidth = 0;
    int screenHeight = 0;
    int screenRefreshHz = 60;
    bool d3d11vaAvailable = false;
    bool gpuEffectsAvailable = false;
    bool nvencAvailable = false;
    QString encoderName;
    double gpuBenchMs = -1.0;
    double cpuBenchMs = -1.0;
    bool benchCompleted = false;
    QString benchError;
    QString tier;
    int tierScore = 0;
    QString recPreviewQuality;
    bool recHwDecode = false;
    bool recGpuEffects = false;
    int recWidth = 1920;
    int recHeight = 1080;
    double recFps = 60.0;
    QString summaryText;

    QVariantMap toVariantMap() const;
};

HardwareReport probeHardwareSpecs();
HardwareReport runHardwareBenchmark(HardwareReport baseReport);
void computeHardwareRecommendation(HardwareReport& report);

}

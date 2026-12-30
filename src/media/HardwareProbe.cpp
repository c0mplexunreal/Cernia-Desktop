#include "media/HardwareProbe.h"

#include "media/EncoderDetector.h"
#include "media/FrameDecoder.h"
#include "media/LayerEffectProcessor.h"
#include "render/GpuEffectEngine.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QScreen>
#include <QThread>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

#include <dxgi.h>
#include <intrin.h>
#include <windows.h>
#include <wrl/client.h>

namespace cernia::media {
namespace {

QString detectCpuBrandString() {
    int info[4] = {0, 0, 0, 0};
    __cpuid(info, 0x80000000);
    const unsigned int maxExt = static_cast<unsigned int>(info[0]);
    if (maxExt < 0x80000004) {
        return QStringLiteral("x64 Processor");
    }
    char brand[49];
    std::memset(brand, 0, sizeof(brand));
    __cpuid(reinterpret_cast<int*>(brand), 0x80000002);
    __cpuid(reinterpret_cast<int*>(brand + 16), 0x80000003);
    __cpuid(reinterpret_cast<int*>(brand + 32), 0x80000004);
    const QString result = QString::fromLatin1(brand).trimmed().simplified();
    return result.isEmpty() ? QStringLiteral("x64 Processor") : result;
}

void detectPrimaryGpuAndVram(QString& outName, qint64& outVramMb) {
    outName.clear();
    outVramMb = 0;
    Microsoft::WRL::ComPtr<IDXGIFactory> factory;
    if (FAILED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void**>(factory.GetAddressOf())))) {
        return;
    }
    qint64 bestVram = -1;
    QString bestName;
    for (UINT idx = 0;; ++idx) {
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (factory->EnumAdapters(idx, adapter.GetAddressOf()) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC desc{};
        if (FAILED(adapter->GetDesc(&desc))) continue;
        const QString name = QString::fromWCharArray(desc.Description).trimmed();
        if (name.contains(QStringLiteral("Microsoft Basic Render"), Qt::CaseInsensitive)) continue;
        const qint64 vramMb = static_cast<qint64>(desc.DedicatedVideoMemory / (1024ULL * 1024ULL));
        if (vramMb > bestVram || bestName.isEmpty()) {
            bestVram = vramMb;
            bestName = name;
        }
    }
    outName = bestName;
    outVramMb = std::max<qint64>(0, bestVram);
}

QImage buildBenchmarkFrame() {
    QImage img(1920, 1080, QImage::Format_RGBA8888_Premultiplied);
    QPainter p(&img);
    QLinearGradient grad(0, 0, 1920, 1080);
    grad.setColorAt(0.0, QColor(24, 34, 68));
    grad.setColorAt(0.5, QColor(124, 58, 237));
    grad.setColorAt(1.0, QColor(14, 165, 233));
    p.fillRect(img.rect(), grad);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 190));
    p.drawEllipse(QPointF(620, 460), 260, 260);
    p.setBrush(QColor(251, 191, 36, 210));
    p.drawRoundedRect(QRectF(960, 260, 560, 460), 48, 48);
    p.end();
    return img;
}

std::vector<LayerEffect> buildBenchmarkEffects() {
    std::vector<LayerEffect> fx;
    LayerEffect e1;
    e1.id = 1;
    e1.type = QStringLiteral("gaussian_blur");
    e1.enabled = true;
    e1.param1 = 10.0;
    fx.push_back(e1);

    LayerEffect e2;
    e2.id = 2;
    e2.type = QStringLiteral("glow_scan");
    e2.enabled = true;
    e2.param1 = 0.4;
    e2.param2 = 0.35;
    e2.param3 = 1.0;
    fx.push_back(e2);

    LayerEffect e3;
    e3.id = 3;
    e3.type = QStringLiteral("wave_warp");
    e3.enabled = true;
    e3.param1 = 14.0;
    e3.param2 = 3.0;
    fx.push_back(e3);
    return fx;
}

}

QVariantMap HardwareReport::toVariantMap() const {
    return {
        {QStringLiteral("cpuName"), cpuName},
        {QStringLiteral("cpuCores"), cpuCores},
        {QStringLiteral("totalRamMb"), totalRamMb},
        {QStringLiteral("availRamMb"), availRamMb},
        {QStringLiteral("gpuName"), gpuName},
        {QStringLiteral("dedicatedVramMb"), dedicatedVramMb},
        {QStringLiteral("screenWidth"), screenWidth},
        {QStringLiteral("screenHeight"), screenHeight},
        {QStringLiteral("screenRefreshHz"), screenRefreshHz},
        {QStringLiteral("d3d11vaAvailable"), d3d11vaAvailable},
        {QStringLiteral("gpuEffectsAvailable"), gpuEffectsAvailable},
        {QStringLiteral("nvencAvailable"), nvencAvailable},
        {QStringLiteral("encoderName"), encoderName},
        {QStringLiteral("gpuBenchMs"), gpuBenchMs},
        {QStringLiteral("cpuBenchMs"), cpuBenchMs},
        {QStringLiteral("benchCompleted"), benchCompleted},
        {QStringLiteral("benchError"), benchError},
        {QStringLiteral("tier"), tier},
        {QStringLiteral("tierScore"), tierScore},
        {QStringLiteral("recPreviewQuality"), recPreviewQuality},
        {QStringLiteral("recHwDecode"), recHwDecode},
        {QStringLiteral("recGpuEffects"), recGpuEffects},
        {QStringLiteral("recWidth"), recWidth},
        {QStringLiteral("recHeight"), recHeight},
        {QStringLiteral("recFps"), recFps},
        {QStringLiteral("summaryText"), summaryText},
    };
}

HardwareReport probeHardwareSpecs() {
    HardwareReport r;
    r.cpuName = detectCpuBrandString();
    r.cpuCores = std::max(1, QThread::idealThreadCount());

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        r.totalRamMb = static_cast<qint64>(mem.ullTotalPhys / (1024ULL * 1024ULL));
        r.availRamMb = static_cast<qint64>(mem.ullAvailPhys / (1024ULL * 1024ULL));
    }

    detectPrimaryGpuAndVram(r.gpuName, r.dedicatedVramMb);
    if (r.gpuName.isEmpty()) {
        r.gpuName = QString::fromStdString(cernia::render::gpuEffectsDeviceName());
    }
    if (r.gpuName.isEmpty()) {
        r.gpuName = QStringLiteral("Software / Unknown GPU");
    }

    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const QSize sz = screen->size();
        r.screenWidth = sz.width();
        r.screenHeight = sz.height();
        r.screenRefreshHz = std::max(30, qRound(screen->refreshRate()));
    }

    r.d3d11vaAvailable = isD3D11VaAvailable();
    r.gpuEffectsAvailable = cernia::render::isGpuEffectsAvailable();
    const auto enc = detectVideoEncoder();
    r.nvencAvailable = enc.nvencAvailable;
    r.encoderName = QString::fromStdString(enc.activeBackend.empty() ? enc.selectedEncoder : enc.activeBackend);
    if (r.encoderName.isEmpty()) r.encoderName = QStringLiteral("CPU (libx264)");

    computeHardwareRecommendation(r);
    return r;
}

void computeHardwareRecommendation(HardwareReport& r) {
    int score = 0;
    if (r.cpuCores >= 16) score += 28;
    else if (r.cpuCores >= 12) score += 24;
    else if (r.cpuCores >= 8) score += 20;
    else if (r.cpuCores >= 6) score += 15;
    else if (r.cpuCores >= 4) score += 10;
    else score += 5;

    const double ramGb = static_cast<double>(r.totalRamMb) / 1024.0;
    if (ramGb >= 31.0) score += 25;
    else if (ramGb >= 15.0) score += 20;
    else if (ramGb >= 11.0) score += 14;
    else if (ramGb >= 7.0) score += 8;
    else score += 3;

    const double vramGb = static_cast<double>(r.dedicatedVramMb) / 1024.0;
    if (vramGb >= 7.5) score += 24;
    else if (vramGb >= 5.5) score += 20;
    else if (vramGb >= 3.5) score += 15;
    else if (vramGb >= 1.5) score += 9;
    else score += 3;

    if (r.d3d11vaAvailable) score += 8;
    if (r.gpuEffectsAvailable) score += 8;
    if (r.nvencAvailable) score += 7;

    if (r.benchCompleted) {
        const double bestMs = (r.gpuBenchMs > 0.0 && r.cpuBenchMs > 0.0)
            ? std::min(r.gpuBenchMs, r.cpuBenchMs)
            : (r.gpuBenchMs > 0.0 ? r.gpuBenchMs : r.cpuBenchMs);
        if (bestMs > 0.0) {
            int benchScore = 0;
            if (bestMs <= 14.0) benchScore = 100;
            else if (bestMs <= 28.0) benchScore = 84;
            else if (bestMs <= 55.0) benchScore = 64;
            else if (bestMs <= 95.0) benchScore = 44;
            else benchScore = 24;
            score = static_cast<int>(std::lround(score * 0.55 + benchScore * 0.45));
        }
    }

    r.tierScore = std::clamp(score, 0, 100);
    r.recHwDecode = r.d3d11vaAvailable;

    if (r.benchCompleted && r.gpuBenchMs > 0.0 && r.cpuBenchMs > 0.0) {
        r.recGpuEffects = r.gpuEffectsAvailable && (r.gpuBenchMs <= r.cpuBenchMs * 1.05);
    } else {
        r.recGpuEffects = r.gpuEffectsAvailable;
    }

    if (r.tierScore >= 82 && ramGb >= 15.0) {
        r.tier = QStringLiteral("Ultra");
        r.recPreviewQuality = QStringLiteral("full");
        r.recWidth = 1920;
        r.recHeight = 1080;
        r.recFps = 60.0;
        r.summaryText = QStringLiteral("Smooth full-resolution 1080p/1440p 60fps editing with stacked effects.");
    } else if (r.tierScore >= 62 && ramGb >= 11.0) {
        r.tier = QStringLiteral("High");
        r.recPreviewQuality = QStringLiteral("half");
        r.recWidth = 1920;
        r.recHeight = 1080;
        r.recFps = 60.0;
        r.summaryText = QStringLiteral("Great for 1080p 60fps. Use 1/2 proxy for heavy multi-effect stacks.");
    } else if (r.tierScore >= 40 && ramGb >= 7.0) {
        r.tier = QStringLiteral("Balanced");
        r.recPreviewQuality = QStringLiteral("half");
        r.recWidth = 1920;
        r.recHeight = 1080;
        r.recFps = 30.0;
        r.summaryText = QStringLiteral("Comfortable for 1080p 30fps. Keep proxy at 1/2 and hardware decode on.");
    } else {
        r.tier = QStringLiteral("Low");
        r.recPreviewQuality = QStringLiteral("quarter");
        r.recWidth = 1280;
        r.recHeight = 720;
        r.recFps = 30.0;
        r.summaryText = QStringLiteral("Best at 720p 30fps with 1/4 proxy to keep timeline scrubbing responsive.");
    }
}

HardwareReport runHardwareBenchmark(HardwareReport report) {
    const QImage base = buildBenchmarkFrame();
    const std::vector<LayerEffect> fx = buildBenchmarkEffects();
    const bool prevGpuEnabled = cernia::render::isGpuEffectsEnabled();

    if (report.gpuEffectsAvailable) {
        cernia::render::setGpuEffectsEnabled(true);
        QImage warm = base.copy();
        const bool okWarm = cernia::render::runGpuEffectBatch(warm, fx, 1.0, 0.25);
        if (okWarm) {
            double totalMs = 0.0;
            constexpr int kPasses = 3;
            for (int i = 0; i < kPasses; ++i) {
                QImage work = base.copy();
                QElapsedTimer timer;
                timer.start();
                cernia::render::runGpuEffectBatch(work, fx, 1.0, 0.25 + i * 0.1);
                totalMs += static_cast<double>(timer.nsecsElapsed()) / 1e6;
            }
            report.gpuBenchMs = totalMs / static_cast<double>(kPasses);
        }
    }

    cernia::render::setGpuEffectsEnabled(false);
    {
        QImage warm = applyLayerEffects(base, fx, false, 0.25);
        Q_UNUSED(warm);
        double totalMs = 0.0;
        constexpr int kCpuPasses = 2;
        for (int i = 0; i < kCpuPasses; ++i) {
            QElapsedTimer timer;
            timer.start();
            QImage out = applyLayerEffects(base, fx, false, 0.25 + i * 0.1);
            Q_UNUSED(out);
            totalMs += static_cast<double>(timer.nsecsElapsed()) / 1e6;
        }
        report.cpuBenchMs = totalMs / static_cast<double>(kCpuPasses);
    }

    cernia::render::setGpuEffectsEnabled(prevGpuEnabled);
    report.benchCompleted = (report.gpuBenchMs > 0.0 || report.cpuBenchMs > 0.0);
    if (!report.benchCompleted) {
        report.benchError = QStringLiteral("Benchmark could not complete on this device.");
    }
    computeHardwareRecommendation(report);
    return report;
}

}

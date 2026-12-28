#include "app/ExportController.h"

#include "app/AppController.h"
#include "media/TextRenderer.h"
#include "project/ProjectStore.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

qint64 clipsDurationMs(const std::vector<TimelineClip>& clips) {
    qint64 durationMs = 0;
    for (const auto& clip : clips) {
        durationMs = std::max(durationMs, clip.startMs + clip.durationMs);
    }
    return durationMs;
}

}

ExportController::ExportController(AppController* appController, QObject* parent)
    : QObject(parent)
    , appController_(appController) {
    const auto encoders = cernia::exporter::probeExportEncoders();
    availableEncoders_.insert(QStringLiteral("h264Nvenc"), encoders.h264Nvenc);
    availableEncoders_.insert(QStringLiteral("hevcNvenc"), encoders.hevcNvenc);
    availableEncoders_.insert(QStringLiteral("h264Cpu"), encoders.h264Cpu);
    availableEncoders_.insert(QStringLiteral("hevcCpu"), encoders.hevcCpu);
    availableEncoders_.insert(QStringLiteral("aac"), encoders.aac);
    pollTimer_.setInterval(100);
    connect(&pollTimer_, &QTimer::timeout, this, &ExportController::onPollTimer);
}

ExportController::~ExportController() {
    cancelFlag_.store(true);
    joinWorker();
    pollTimer_.stop();
}

QString ExportController::defaultOutputPathForName(const QString& projectName) const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    }
    return QDir(dir).filePath(cernia::project::sanitizeSafeName(projectName) + QStringLiteral(".mp4"));
}

QString ExportController::estimateOutputSizeText(qint64 durationMs, qint64 videoBitrateBps, int audioBitrateBps) const {
    const double seconds = std::max(0.0, static_cast<double>(durationMs) / 1000.0);
    const double totalBitrate = static_cast<double>(
        std::max<qint64>(0, videoBitrateBps) + std::max<int>(0, audioBitrateBps));
    const double bytes = seconds * totalBitrate / 8.0;
    if (bytes >= 1024.0 * 1024.0 * 1024.0) {
        return QStringLiteral("~%1 GB").arg(QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2));
    }
    return QStringLiteral("~%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
}

QVariantMap ExportController::inspectProjectForExport(const QString& projectFilePath) const {
    cernia::project::ProjectDocument doc;
    QString error;
    const bool ok = cernia::project::loadProjectDocument(projectFilePath, doc, error);

    QVariantMap info;
    info.insert(QStringLiteral("valid"), ok);
    info.insert(QStringLiteral("name"), doc.name);
    info.insert(QStringLiteral("width"), doc.sequenceWidth);
    info.insert(QStringLiteral("height"), doc.sequenceHeight);
    info.insert(QStringLiteral("fps"), doc.sequenceFps);
    info.insert(QStringLiteral("background"), doc.sequenceBackground);
    info.insert(QStringLiteral("durationMs"), ok ? clipsDurationMs(doc.clips) : qint64{0});
    info.insert(QStringLiteral("clipCount"), ok ? static_cast<int>(doc.clips.size()) : 0);
    info.insert(QStringLiteral("error"), ok ? QString() : error);
    return info;
}

bool ExportController::startExportFromEditor(
    const QString& outputPath,
    int width,
    int height,
    double fps,
    const QString& codec,
    bool preferNvenc,
    qint64 videoBitrateBps,
    int audioBitrateBps) {
    if (isExporting_) return false;

    TimelineModel* timeline = appController_ ? appController_->timelineModel() : nullptr;
    if (!timeline || timeline->count() <= 0) {
        errorText_ = QStringLiteral("Timeline has no clips to export");
        statusText_ = QStringLiteral("Export failed");
        emit stateChanged();
        return false;
    }

    appController_->stopPlayback();

    const int sequenceWidth = appController_->sequenceWidth();
    const int sequenceHeight = appController_->sequenceHeight();

    cernia::exporter::ExportJobSpec spec;
    spec.sequenceWidth = sequenceWidth;
    spec.sequenceHeight = sequenceHeight;
    spec.width = cernia::exporter::makeEvenDimension(width > 0 ? width : sequenceWidth, 16, 7680);
    spec.height = cernia::exporter::makeEvenDimension(height > 0 ? height : sequenceHeight, 16, 4320);
    spec.fps = fps > 0.0 ? fps : appController_->sequenceFps();
    cernia::exporter::computeFpsRational(spec.fps, spec.fpsNum, spec.fpsDen);
    spec.background = appController_->sequenceBackground();
    spec.tracks = timeline->trackStates();
    spec.audioTracks = timeline->audioTrackStates();
    spec.clips = timeline->allClips();
    spec.totalDurationMs = timeline->totalDurationMs();
    spec.outputPath = outputPath;
    spec.codec = codec.trimmed().isEmpty() ? QStringLiteral("h264") : codec;
    spec.preferNvenc = preferNvenc;
    spec.videoBitrateBps = videoBitrateBps;
    spec.audioBitrateBps = audioBitrateBps;
    return launchJob(std::move(spec));
}

bool ExportController::startExportFromProject(
    const QString& projectFilePath,
    const QString& outputPath,
    int width,
    int height,
    double fps,
    const QString& codec,
    bool preferNvenc,
    qint64 videoBitrateBps,
    int audioBitrateBps) {
    if (isExporting_) return false;

    cernia::project::ProjectDocument doc;
    QString error;
    if (!cernia::project::loadProjectDocument(projectFilePath, doc, error)) {
        errorText_ = error.isEmpty() ? QStringLiteral("Failed to load project") : error;
        statusText_ = QStringLiteral("Export failed");
        emit stateChanged();
        return false;
    }
    if (doc.clips.empty()) {
        errorText_ = QStringLiteral("Project has no clips to export");
        statusText_ = QStringLiteral("Export failed");
        emit stateChanged();
        return false;
    }

    cernia::exporter::ExportJobSpec spec;
    spec.sequenceWidth = doc.sequenceWidth;
    spec.sequenceHeight = doc.sequenceHeight;
    spec.width = cernia::exporter::makeEvenDimension(width > 0 ? width : doc.sequenceWidth, 16, 7680);
    spec.height = cernia::exporter::makeEvenDimension(height > 0 ? height : doc.sequenceHeight, 16, 4320);
    spec.fps = fps > 0.0 ? fps : doc.sequenceFps;
    cernia::exporter::computeFpsRational(spec.fps, spec.fpsNum, spec.fpsDen);
    spec.background = doc.sequenceBackground;
    spec.tracks = doc.tracks;
    spec.audioTracks = doc.audioTracks;
    spec.clips = doc.clips;
    spec.totalDurationMs = clipsDurationMs(doc.clips);
    spec.outputPath = outputPath;
    spec.codec = codec.trimmed().isEmpty() ? QStringLiteral("h264") : codec;
    spec.preferNvenc = preferNvenc;
    spec.videoBitrateBps = videoBitrateBps;
    spec.audioBitrateBps = audioBitrateBps;
    return launchJob(std::move(spec));
}

bool ExportController::launchJob(cernia::exporter::ExportJobSpec spec) {
    if (isExporting_) return false;
    joinWorker();

    if (spec.outputPath.trimmed().isEmpty()) {
        errorText_ = QStringLiteral("Export output path is empty");
        statusText_ = QStringLiteral("Export failed");
        emit stateChanged();
        return false;
    }
    if (!spec.outputPath.endsWith(QStringLiteral(".mp4"), Qt::CaseInsensitive)) {
        spec.outputPath += QStringLiteral(".mp4");
    }
    for (const auto& clip : spec.clips) {
        if (clip.isAudio || (!clip.isText && !clip.isShape)) continue;
        if (clip.isText && clip.hasVectorStyleKeyframes()) {
            const int64_t totalFrames = cernia::exporter::computeTotalFrames(
                spec.totalDurationMs, spec.fpsNum, spec.fpsDen);
            std::vector<cernia::exporter::PreRenderedVectorLayer> frames(static_cast<size_t>(totalFrames));
            cernia::media::TextRenderSpec previousSpec;
            cernia::exporter::PreRenderedVectorLayer previous;
            bool hasPrevious = false;
            for (int64_t fIdx = 0; fIdx < totalFrames; ++fIdx) {
                const int64_t tMs = cernia::exporter::frameIndexToTimelineMs(fIdx, spec.fpsNum, spec.fpsDen);
                if (tMs < clip.startMs || tMs >= clip.startMs + clip.durationMs) continue;
                const TimelineClip eval = evaluateClipAt(clip, tMs);
                const cernia::media::TextRenderSpec renderSpec =
                    cernia::media::textSpecFromClip(eval, spec.sequenceWidth, spec.sequenceHeight);
                if (!hasPrevious || !(renderSpec == previousSpec)) {
                    const auto rendered = cernia::media::renderVectorLayerTight(renderSpec);
                    previousSpec = renderSpec;
                    previous = cernia::exporter::PreRenderedVectorLayer{
                        rendered.image, rendered.centerShiftX, rendered.centerShiftY};
                    hasPrevious = true;
                }
                frames[static_cast<size_t>(fIdx)] = previous;
            }
            spec.animatedTextFrames[clip.id] = std::move(frames);
            continue;
        }
        const auto rendered = cernia::media::renderVectorLayerTight(
            cernia::media::textSpecFromClip(clip, spec.sequenceWidth, spec.sequenceHeight));
        spec.vectorLayers[clip.id] = cernia::exporter::PreRenderedVectorLayer{
            rendered.image, rendered.centerShiftX, rendered.centerShiftY};
    }

    activeProgress_ = std::make_shared<cernia::exporter::ExportProgress>();
    cancelFlag_.store(false);
    pendingResult_ = cernia::exporter::ExportResult{};
    progress_ = 0.0;
    currentFrame_ = 0;
    totalFrames_ = 0;
    statusText_ = QStringLiteral("Exporting...");
    actualEncoderText_.clear();
    usedFallback_ = false;
    etaText_ = QStringLiteral("--:--");
    errorText_.clear();
    outputPath_ = spec.outputPath;
    doneSuccess_ = false;
    isExporting_ = true;
    startClock_ = std::chrono::steady_clock::now();
    emit stateChanged();
    emit progressChanged();

    auto progress = activeProgress_;
    worker_ = std::thread([this, spec = std::move(spec), progress]() {
        auto result = cernia::exporter::runExportJob(spec, *progress, cancelFlag_);
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            pendingResult_ = std::move(result);
        }
        progress->done.store(true, std::memory_order_release);
    });
    pollTimer_.start();
    return true;
}

void ExportController::onPollTimer() {
    if (!activeProgress_) return;

    const qint64 currentFrame = activeProgress_->currentFrame.load(std::memory_order_acquire);
    const qint64 totalFrames = activeProgress_->totalFrames.load(std::memory_order_acquire);
    currentFrame_ = currentFrame;
    totalFrames_ = totalFrames;
    progress_ = totalFrames > 0
        ? std::clamp(static_cast<double>(currentFrame) / static_cast<double>(totalFrames), 0.0, 1.0)
        : 0.0;

    etaText_ = QStringLiteral("--:--");
    if (currentFrame > 0 && totalFrames > currentFrame) {
        const double elapsedSec = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - startClock_).count();
        const qint64 etaSec = static_cast<qint64>(std::llround(
            elapsedSec * static_cast<double>(totalFrames - currentFrame) / static_cast<double>(currentFrame)));
        if (etaSec < 3600) {
            etaText_ = QStringLiteral("%1:%2")
                .arg(etaSec / 60, 2, 10, QLatin1Char('0'))
                .arg(etaSec % 60, 2, 10, QLatin1Char('0'));
        } else {
            etaText_ = QStringLiteral("%1:%2:%3")
                .arg(etaSec / 3600)
                .arg((etaSec % 3600) / 60, 2, 10, QLatin1Char('0'))
                .arg(etaSec % 60, 2, 10, QLatin1Char('0'));
        }
    }
    emit progressChanged();

    if (!activeProgress_->done.load(std::memory_order_acquire)) return;

    pollTimer_.stop();
    joinWorker();

    cernia::exporter::ExportResult result;
    {
        std::lock_guard<std::mutex> lock(resultMutex_);
        result = pendingResult_;
    }
    activeProgress_.reset();

    isExporting_ = false;
    doneSuccess_ = result.ok;
    actualEncoderText_ = QString::fromStdString(result.actualEncoderName);
    usedFallback_ = result.usedFallback;
    errorText_ = QString::fromStdString(result.errorMessage);
    etaText_ = QStringLiteral("--:--");
    if (result.ok) {
        statusText_ = QStringLiteral("Export complete");
    } else if (result.cancelled) {
        statusText_ = QStringLiteral("Export cancelled");
    } else {
        statusText_ = QStringLiteral("Export failed");
    }
    emit progressChanged();
    emit stateChanged();
}

void ExportController::joinWorker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void ExportController::cancelExport() {
    if (!isExporting_) return;
    cancelFlag_.store(true);
    statusText_ = QStringLiteral("Cancelling...");
    emit stateChanged();
}

void ExportController::openOutputFile() const {
    if (outputPath_.isEmpty()) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(outputPath_));
}

void ExportController::openOutputFolder() const {
    if (outputPath_.isEmpty()) return;
    const QString dir = QFileInfo(outputPath_).absolutePath();
    if (dir.isEmpty()) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void ExportController::resetState() {
    if (isExporting_) return;
    activeProgress_.reset();
    progress_ = 0.0;
    currentFrame_ = 0;
    totalFrames_ = 0;
    statusText_.clear();
    actualEncoderText_.clear();
    usedFallback_ = false;
    etaText_.clear();
    errorText_.clear();
    outputPath_.clear();
    doneSuccess_ = false;
    emit progressChanged();
    emit stateChanged();
}

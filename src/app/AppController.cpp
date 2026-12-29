#include "app/AppController.h"

#include "media/EncoderDetector.h"
#include "media/MediaProbe.h"
#include "render/FilmstripImageProvider.h"
#include "render/ThumbnailImageProvider.h"
#include "render/VideoPreviewItem.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QSettings>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace {

QString formatBitrate(int64_t bps) {
    if (bps <= 0) return QStringLiteral("-");
    if (bps >= 1'000'000) return QStringLiteral("%1 Mbps").arg(static_cast<double>(bps) / 1'000'000.0, 0, 'f', 2);
    return QStringLiteral("%1 kbps").arg(static_cast<double>(bps) / 1'000.0, 0, 'f', 0);
}

QString formatBytes(int64_t bytes) {
    if (bytes <= 0) return QStringLiteral("-");
    constexpr double kKB = 1024.0;
    constexpr double kMB = kKB * 1024.0;
    constexpr double kGB = kMB * 1024.0;
    const double d = static_cast<double>(bytes);
    if (d >= kGB) return QStringLiteral("%1 GB").arg(d / kGB, 0, 'f', 2);
    if (d >= kMB) return QStringLiteral("%1 MB").arg(d / kMB, 0, 'f', 1);
    if (d >= kKB) return QStringLiteral("%1 KB").arg(d / kKB, 0, 'f', 1);
    return QStringLiteral("%1 B").arg(bytes);
}

QString normalizePathKey(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

QImage wrapFrameZeroCopy(const cernia::media::DecodedFrame& frame) {
    if (!frame.rgba || frame.width <= 0 || frame.height <= 0) return {};
    auto* holder = new std::shared_ptr<std::vector<uint8_t>>(frame.rgba);
    return QImage(
        (*holder)->data(),
        frame.width,
        frame.height,
        frame.width * 4,
        QImage::Format_RGBA8888,
        [](void* ptr) { delete static_cast<std::shared_ptr<std::vector<uint8_t>>*>(ptr); },
        holder);
}

bool isStaticImagePath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("png") || suffix == QStringLiteral("jpg") ||
           suffix == QStringLiteral("jpeg") || suffix == QStringLiteral("webp") ||
           suffix == QStringLiteral("bmp");
}

cernia::media::LayerStyleSpec makeRasterStyleSpec(const TimelineClip& clip) {
    cernia::media::LayerStyleSpec style;
    style.fillMode = clip.fillMode;
    style.fillColor = clip.textColor;
    style.fillColor2 = clip.fillColor2;
    style.fillGradientType = clip.fillGradientType;
    style.fillGradientAngle = clip.fillGradientAngle;
    style.strokeEnabled = clip.strokeEnabled;
    style.strokeColor = clip.outlineColor;
    style.strokeWidth = clip.outlineWidth;
    style.strokeStyle = clip.strokeStyle;
    style.borderEnabled = clip.borderEnabled;
    style.borderColor = clip.borderColor;
    style.borderWidth = clip.borderWidth;
    style.borderAlign = clip.borderAlign;
    style.shadowEnabled = clip.shadowEnabled;
    style.shadowColor = clip.shadowColor;
    style.shadowAlpha = clip.shadowAlpha;
    style.shadowBlur = clip.shadowBlur;
    style.shadowOffsetX = clip.shadowOffsetX;
    style.shadowOffsetY = clip.shadowOffsetY;
    return style;
}

}

AppController::AppController(QObject* parent)
    : QObject(parent)
    , audioMixer_(&audioOutput_, timelineModel_.liveTrackFlags())
    , thumbnailWorker_([this](const std::string& utf8Path, cernia::media::DecodedFrame&& frame) {
          QImage img = wrapFrameZeroCopy(frame);
          const QString pathKey = normalizePathKey(QString::fromUtf8(utf8Path.data(), static_cast<qsizetype>(utf8Path.size())));
          QMetaObject::invokeMethod(
              this,
              [this, pathKey, img = std::move(img)]() {
                  if (!thumbnailProvider_ || img.isNull()) return;
                  for (auto& entry : mediaBin_) {
                      if (entry.pathKey == pathKey) {
                          thumbnailProvider_->setThumbnail(entry.thumbId, img);
                          entry.thumbnailRev += 1;
                          entry.thumbnailUrl = QStringLiteral("image://thumbs/%1?v=%2")
                                                   .arg(entry.thumbId)
                                                   .arg(entry.thumbnailRev);
                          emit mediaBinChanged();
                          break;
                      }
                  }
              },
              Qt::QueuedConnection);
      })
    , filmstripWorker_([this](const QString& key, cernia::media::DecodedFrame&& frame) {
          QImage img = wrapFrameZeroCopy(frame);
          QMetaObject::invokeMethod(
              this,
              [this, key, img = std::move(img)]() {
                  if (!filmstripProvider_ || img.isNull()) return;
                  filmstripProvider_->putTile(key, img);
                  if (!filmstripNotifyTimer_.isActive()) {
                      filmstripNotifyTimer_.start();
                  }
              },
              Qt::QueuedConnection);
      })
    , waveformWorker_([this](int sourceId, std::vector<float>&& peaks) {
          QMetaObject::invokeMethod(
              this,
              [this, sourceId, peaks = std::move(peaks)]() mutable {
                  waveformPeaks_[sourceId] = std::move(peaks);
                  waveformRevision_ += 1;
                  emit waveformRevisionChanged();
              },
              Qt::QueuedConnection);
      }) {
    renderer_.initialize();
    audioOutput_.initialize();
    gpuAdapterName_ = QString::fromStdString(renderer_.adapterName());
    renderBackendName_ = QString::fromStdString(renderer_.backendName());
    audioBackendName_ = QString::fromStdString(audioOutput_.backendName());
    reprobeHardware();

    filmstripNotifyTimer_.setSingleShot(true);
    filmstripNotifyTimer_.setInterval(32);
    connect(&filmstripNotifyTimer_, &QTimer::timeout, this, [this]() {
        filmstripRevision_ += 1;
        emit filmstripRevisionChanged();
    });

    playbackTimer_.setInterval(16);
    connect(&playbackTimer_, &QTimer::timeout, this, &AppController::onPlaybackTick);

    vectorRefreshTimer_.setSingleShot(true);
    vectorRefreshTimer_.setInterval(20);
    connect(&vectorRefreshTimer_, &QTimer::timeout, this, [this]() {
        if (previewMode_ != QStringLiteral("program")) return;
        if (isPlaying_) pushProgramLayersToPreview();
        else refreshScrubPreview();
    });

    autoSaveTimer_.setSingleShot(true);
    autoSaveTimer_.setInterval(5000);
    connect(&autoSaveTimer_, &QTimer::timeout, this, [this]() {
        if (appMode_ == QStringLiteral("editor") && isDirty_ && !loadingProject_) {
            saveCurrentProject();
        }
    });

    connect(&timelineModel_, &TimelineModel::timelineChanged, this, [this]() {
        emit selectedClipInfoChanged();
        emit playbackChanged();
        markDirty();
        if (previewMode_ != QStringLiteral("program")) return;

        if (timelineModel_.count() == 0) {
            pauseInternal(false);
            clearPreview();
            return;
        }
        if (isPlaying_) {
            resyncLivePlayback();
        } else {
            refreshScrubPreview();
        }
    });

    connect(&timelineModel_, &TimelineModel::clipVisualPropsChanged, this, [this]() {
        emit selectedClipInfoChanged();
        markDirty();
        if (previewMode_ != QStringLiteral("program")) return;
        if (throttleVectorRefresh_) {
            if (!vectorRefreshTimer_.isActive()) vectorRefreshTimer_.start();
            return;
        }
        if (isPlaying_) {
            pushProgramLayersToPreview();
        } else {
            const auto stack = timelineModel_.clipStackAtPosition(timelineModel_.positionMs());
            bool allCached = true;
            for (const auto& entry : stack) {
                if (entry.isText || entry.isShape) continue;
                const auto it = cachedClipFrames_.find(entry.clipId);
                if (it == cachedClipFrames_.end() || it->second.image.isNull() || it->second.frameId == 0) {
                    allCached = false;
                    break;
                }
            }
            if (allCached) {
                pushProgramLayersToPreview();
            } else {
                refreshScrubPreview();
            }
        }
    });

    connect(&timelineModel_, &TimelineModel::trackStateChanged, this, [this]() {
        markDirty();
    });
    connect(&timelineModel_, &TimelineModel::trackCountChanged, this, [this]() {
        markDirty();
    });
    connect(this, &AppController::sequenceSettingsChanged, this, [this]() {
        markDirty();
    });

    connect(&timelineModel_, &TimelineModel::selectedClipIdChanged, this, [this]() {
        emit selectedClipInfoChanged();
    });
    connect(&timelineModel_, &TimelineModel::positionMsChanged, this, [this]() {
        emit playbackChanged();
        const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
        if (clip && clip->hasKeyframes()) emit selectedClipInfoChanged();
    });
    connect(&timelineModel_, &TimelineModel::isPlayingChanged, this, [this]() {
        emit playbackChanged();
    });
    connect(this, &AppController::selectedClipInfoChanged, this, &AppController::selectedClipOverlayChanged);
    connect(this, &AppController::playbackChanged, this, &AppController::selectedClipOverlayChanged);
    connect(&timelineModel_, &TimelineModel::trackStateChanged, this, &AppController::selectedClipOverlayChanged);

    refreshProjectList();
}

AppController::~AppController() {
    autoSaveTimer_.stop();
    playbackTimer_.stop();
    if (exportThread_.joinable()) {
        exportThread_.join();
    }
    filmstripNotifyTimer_.stop();
    filmstripWorker_.stop();
    filmstripProvider_ = nullptr;
    thumbnailProvider_ = nullptr;
    thumbnailWorker_.stop();
    waveformWorker_.stop();
    audioMixer_.stop();
    audioOutput_.shutdown();
    for (auto& entry : clipDecoders_) {
        if (entry.second) entry.second->stop();
    }
}

cernia::media::FrameDecoder& AppController::ensureClipDecoder(int key) {
    auto& slot = clipDecoders_[key];
    if (!slot) {
        slot = std::make_unique<cernia::media::FrameDecoder>(
            [this, key](cernia::media::DecodedFrame&& frame) {
                QImage img = wrapFrameZeroCopy(frame);
                const uint64_t gen = frame.generation;
                const uint64_t fid = frame.frameId;
                QMetaObject::invokeMethod(
                    this,
                    [this, key, img = std::move(img), gen, fid]() {
                        if (isPlaying_ || gen != activeScrubGens_[key] || !previewItem_) return;
                        cachedClipFrames_[key] = CachedTrackFrame{img, fid};
                        setPreviewError({});
                        if (previewMode_ == QStringLiteral("program")) {
                            pushProgramLayersToPreview();
                        } else if (key == 0) {
                            PreviewLayer layer;
                            layer.image = img;
                            layer.frameId = fid;
                            previewItem_->setLayers({std::move(layer)});
                        }
                    },
                    Qt::QueuedConnection);
            },
            [this, key](const std::string& err, uint64_t gen) {
                const QString msg = QString::fromStdString(err);
                QMetaObject::invokeMethod(
                    this,
                    [this, key, msg, gen]() {
                        const auto scrub = activeScrubGens_.find(key);
                        const auto play = activePlaybackGens_.find(key);
                        if ((scrub == activeScrubGens_.end() || scrub->second != gen) &&
                            (play == activePlaybackGens_.end() || play->second != gen)) {
                            return;
                        }
                        if (msg.startsWith(QStringLiteral("EOF"))) return;
                        setPreviewError(msg);
                    },
                    Qt::QueuedConnection);
            },
            sharedFrameId_);
    }
    return *slot;
}

const AppController::CachedTextFrame& AppController::ensureVectorFrame(const TimelineClip& clip) {
    CachedTextFrame& cached = cachedTextFrames_[clip.id];
    const cernia::media::TextRenderSpec spec =
        cernia::media::textSpecFromClip(clip, sequenceWidth_, sequenceHeight_);
    if (cached.frameId == 0 || !(cached.spec == spec)) {
        cached.spec = spec;
        const auto rendered = cernia::media::renderVectorLayerTight(spec);
        cached.image = rendered.image;
        cached.centerShiftX = rendered.centerShiftX;
        cached.centerShiftY = rendered.centerShiftY;
        cached.logicalW = rendered.logicalW;
        cached.logicalH = rendered.logicalH;
        cached.frameId = sharedFrameId_->fetch_add(1);
    }
    return cached;
}

std::optional<TimelineClip> AppController::evaluatedSelectedClip() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip) return std::nullopt;
    return evaluateClipAt(*clip, timelineModel_.positionMs());
}

void AppController::setThumbnailProvider(ThumbnailImageProvider* provider) {
    thumbnailProvider_ = provider;
}

void AppController::detachThumbnailProvider() {
    thumbnailProvider_ = nullptr;
}

void AppController::setFilmstripProvider(FilmstripImageProvider* provider) {
    filmstripProvider_ = provider;
}

void AppController::detachFilmstripProvider() {
    filmstripNotifyTimer_.stop();
    filmstripWorker_.stop();
    filmstripProvider_ = nullptr;
}

QString AppController::formatTimecode(qint64 ms) const {
    return formatSmpteTimecode(ms, sequenceFps_);
}

QString AppController::formatRulerTimecode(qint64 ms, bool includeHours, bool includeFrames) const {
    return ::formatRulerTimecode(ms, sequenceFps_, includeHours, includeFrames);
}

void AppController::markDirty() {
    if (appMode_ != QStringLiteral("editor") || loadingProject_) return;
    const bool changed = !isDirty_ || !saveStatusText_.isEmpty();
    isDirty_ = true;
    saveStatusText_.clear();
    if (changed) emit saveStateChanged();
    autoSaveTimer_.start();
}

void AppController::teardownEditorSession() {
    autoSaveTimer_.stop();
    pauseInternal(false);
    filmstripNotifyTimer_.stop();
    filmstripWorker_.cancelAll();
    if (filmstripProvider_) filmstripProvider_->clear();
    if (thumbnailProvider_) thumbnailProvider_->clear();
    clearPreview();
    mediaBin_.clear();
    waveformWorker_.clearPending();
    waveformPeaks_.clear();
    cachedTextFrames_.clear();
    cachedEffectFrames_.clear();
    waveformRevision_ += 1;
    emit waveformRevisionChanged();
    selectedBinIndex_ = -1;
    sourcePositionMs_ = 0;
    errorMessage_.clear();
    timelineModel_.loadProjectState({ TrackState{}, TrackState{} }, {}, 0, 1, { TrackState{}, TrackState{} });
    applyInspectorFromBinIndex(-1);
    emit mediaBinChanged();
    emit playbackChanged();
}

void AppController::savePosterForCurrentProject(const QString& projectFilePath, const QString& posterFile) {
    if (projectFilePath.isEmpty() || posterFile.isEmpty()) return;
    QImage candidate;
    if (previewMode_ == QStringLiteral("program")) {
        const auto stack = timelineModel_.clipStackAtPosition(timelineModel_.positionMs());
        if (!stack.empty()) {
            const ActiveClipLookup& top = stack.back();
            if (top.isText || top.isShape) {
                const auto it = cachedTextFrames_.find(top.clipId);
                if (it != cachedTextFrames_.end()) candidate = it->second.image;
            } else {
                const auto it = cachedClipFrames_.find(top.clipId);
                if (it != cachedClipFrames_.end()) candidate = it->second.image;
            }
        }
    }
    if (candidate.isNull() && thumbnailProvider_) {
        for (const auto& e : mediaBin_) {
            if (!e.hasVideo || e.missing) continue;
            QSize sz;
            QImage thumb = thumbnailProvider_->requestImage(e.thumbId, &sz, QSize());
            if (!thumb.isNull()) {
                candidate = std::move(thumb);
                break;
            }
        }
    }
    if (candidate.isNull()) return;
    const QImage scaled = candidate.scaled(320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                              .copy(QRect(0, 0, 320, 180).intersected(QRect(0, 0, candidate.width(), candidate.height())));
    const QString posterPath = QDir(QFileInfo(projectFilePath).absolutePath()).filePath(posterFile);
    (scaled.isNull() ? candidate : scaled).save(posterPath, "JPG", 85);
}

cernia::project::ProjectDocument AppController::buildCurrentDocument() const {
    cernia::project::ProjectDocument doc;
    doc.schemaVersion = cernia::project::kSchemaVersion;
    doc.id = currentProjectId_;
    doc.name = projectName_;
    doc.createdAt = currentCreatedAt_.isEmpty()
                        ? QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
                        : currentCreatedAt_;
    doc.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    doc.posterFile = currentPosterFile_.isEmpty() ? QStringLiteral("poster.jpg") : currentPosterFile_;
    doc.sequenceWidth = sequenceWidth_;
    doc.sequenceHeight = sequenceHeight_;
    doc.sequenceFps = sequenceFps_;
    doc.sequenceBackground = sequenceBackground_;
    doc.positionMs = timelineModel_.positionMs();
    doc.nextClipId = timelineModel_.nextClipId();
    doc.tracks = timelineModel_.trackStates();
    doc.audioTracks = timelineModel_.audioTrackStates();
    doc.clips = timelineModel_.allClips();

    doc.mediaBin.reserve(mediaBin_.size());
    for (const auto& e : mediaBin_) {
        cernia::project::ProjectMediaItem m;
        m.sourcePath = e.filePath;
        m.fileName = e.fileName;
        m.containerFormat = e.containerFormat;
        m.containerLongName = e.containerLongName;
        m.resolutionText = e.resolutionText;
        m.aspectRatio = e.aspectRatio;
        m.fps = e.fps;
        m.fpsText = e.fpsText;
        m.durationMs = e.durationMs;
        m.durationText = e.durationText;
        m.videoCodecText = e.videoCodecText;
        m.audioCodecText = e.audioCodecText;
        m.bitrateText = e.bitrateText;
        m.fileSizeText = e.fileSizeText;
        m.hasVideo = e.hasVideo;
        m.hasAudio = e.hasAudio;
        m.missing = e.missing;
        doc.mediaBin.push_back(std::move(m));
    }
    return doc;
}

void AppController::refreshProjectList() {
    const auto list = projectStore_.listProjects();
    QVariantList out;
    out.reserve(static_cast<qsizetype>(list.size()));
    for (const auto& s : list) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), s.id);
        m.insert(QStringLiteral("name"), s.name);
        m.insert(QStringLiteral("projectFilePath"), s.projectFilePath);
        QString posterUrl;
        if (!s.posterPath.isEmpty()) {
            const qint64 stamp = QFileInfo(s.posterPath).lastModified().toMSecsSinceEpoch();
            posterUrl = QUrl::fromLocalFile(s.posterPath).toString() + QStringLiteral("?t=%1").arg(stamp);
        }
        m.insert(QStringLiteral("posterUrl"), posterUrl);
        m.insert(QStringLiteral("updatedAt"), s.updatedAt);
        const QDateTime dt = QDateTime::fromString(s.updatedAt, Qt::ISODateWithMs).toLocalTime();
        m.insert(QStringLiteral("updatedText"), dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("-"));
        const QString fpsStr = std::abs(s.sequenceFps - std::round(s.sequenceFps)) < 0.005
                                   ? QString::number(static_cast<int>(std::llround(s.sequenceFps)))
                                   : QString::number(s.sequenceFps, 'f', 2);
        const QString durStr = formatSmpteTimecode(s.durationMs, s.sequenceFps);
        m.insert(QStringLiteral("summaryText"),
            QStringLiteral("%1x%2 \u2022 %3fps \u2022 %4").arg(s.sequenceWidth).arg(s.sequenceHeight).arg(fpsStr, durStr));
        m.insert(QStringLiteral("clipCount"), s.clipCount);
        out.push_back(m);
    }
    recentProjects_ = std::move(out);
    emit projectListChanged();
}

void AppController::setDefaultProjectsRoot(const QUrl& folderUrl) {
    if (!folderUrl.isLocalFile()) return;
    projectStore_.setDefaultSaveDir(folderUrl.toLocalFile());
    refreshProjectList();
}

bool AppController::createNewProject(
    const QString& name,
    int width,
    int height,
    double fps,
    const QString& background,
    const QString& saveDir,
    bool rememberDefault) {
    struct LoadingGuard {
        bool& flag;
        explicit LoadingGuard(bool& f) : flag(f) { flag = true; }
        ~LoadingGuard() { flag = false; }
    };

    const QString chosenDir = saveDir.trimmed().isEmpty() ? projectStore_.defaultSaveDir() : QDir::cleanPath(saveDir.trimmed());
    if (rememberDefault && !chosenDir.isEmpty()) {
        projectStore_.setDefaultSaveDir(chosenDir);
    }

    cernia::project::ProjectDocument doc;
    QString filePath;
    QString err;
    if (!projectStore_.createProject(name, width, height, fps, background, chosenDir, doc, filePath, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }

    LoadingGuard guard(loadingProject_);
    teardownEditorSession();
    timelineModel_.loadProjectState(doc.tracks, doc.clips, doc.positionMs, doc.nextClipId, doc.audioTracks);

    projectErrorText_.clear();
    currentProjectId_ = doc.id;
    currentProjectPath_ = filePath;
    currentCreatedAt_ = doc.createdAt;
    currentPosterFile_ = doc.posterFile;
    projectName_ = doc.name;
    sequenceWidth_ = doc.sequenceWidth;
    sequenceHeight_ = doc.sequenceHeight;
    sequenceFps_ = doc.sequenceFps;
    sequenceBackground_ = doc.sequenceBackground;
    sequenceFpsAutoSet_ = true;
    if (sequenceWidth_ == 1920 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("16:9");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1920) sequencePreset_ = QStringLiteral("9:16");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("1:1");
    else sequencePreset_ = QStringLiteral("Custom");

    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);
    previewMode_ = QStringLiteral("source");
    activePane_ = QStringLiteral("mediaBin");
    isDirty_ = false;
    saveStatusText_ = QStringLiteral("Saved");
    appMode_ = QStringLiteral("editor");

    emit projectChanged();
    emit saveStateChanged();
    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit previewModeChanged();
    emit focusChanged();
    emit appModeChanged();
    refreshProjectList();
    return true;
}

bool AppController::openProjectFile(const QString& projectFilePath) {
    struct LoadingGuard {
        bool& flag;
        explicit LoadingGuard(bool& f) : flag(f) { flag = true; }
        ~LoadingGuard() { flag = false; }
    };

    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    }

    cernia::project::ProjectDocument doc;
    QString err;
    if (!cernia::project::loadProjectDocument(projectFilePath, doc, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }

    LoadingGuard guard(loadingProject_);
    teardownEditorSession();

    projectErrorText_.clear();
    currentProjectId_ = doc.id;
    currentProjectPath_ = QDir::cleanPath(projectFilePath);
    currentCreatedAt_ = doc.createdAt;
    currentPosterFile_ = doc.posterFile.isEmpty() ? QStringLiteral("poster.jpg") : doc.posterFile;
    projectName_ = doc.name;
    sequenceWidth_ = doc.sequenceWidth;
    sequenceHeight_ = doc.sequenceHeight;
    sequenceFps_ = doc.sequenceFps;
    sequenceBackground_ = doc.sequenceBackground;
    sequenceFpsAutoSet_ = true;
    projectStore_.registerProjectFile(currentProjectId_, currentProjectPath_);
    if (sequenceWidth_ == 1920 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("16:9");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1920) sequencePreset_ = QStringLiteral("9:16");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("1:1");
    else sequencePreset_ = QStringLiteral("Custom");

    for (const auto& m : doc.mediaBin) {
        MediaBinEntry e;
        e.sourceId = nextThumbId_++;
        e.thumbId = QStringLiteral("thumb_%1").arg(e.sourceId);
        e.pathKey = normalizePathKey(m.sourcePath);
        e.filePath = m.sourcePath;
        e.fileName = m.fileName;
        e.containerFormat = m.containerFormat;
        e.containerLongName = m.containerLongName;
        e.resolutionText = m.resolutionText;
        e.aspectRatio = m.aspectRatio;
        e.fps = m.fps;
        e.fpsText = m.fpsText;
        e.durationMs = m.durationMs;
        e.durationText = m.durationText;
        e.videoCodecText = m.videoCodecText;
        e.audioCodecText = m.audioCodecText;
        e.bitrateText = m.bitrateText;
        e.fileSizeText = m.fileSizeText;
        e.hasVideo = m.hasVideo;
        e.hasAudio = m.hasAudio || (!e.missing && e.audioCodecText != QStringLiteral("None") && e.audioCodecText != QStringLiteral("-"));
        e.missing = !QFileInfo::exists(m.sourcePath);
        const bool shouldThumb = e.hasVideo && !e.missing;
        const qint64 durThumb = e.durationMs;
        const QByteArray u8 = e.filePath.toUtf8();
        const int sourceId = e.sourceId;
        const bool missing = e.missing;
        mediaBin_.push_back(std::move(e));
        if (shouldThumb) {
            thumbnailWorker_.enqueue(std::string(u8.constData(), static_cast<size_t>(u8.size())), durThumb);
        }
        if (!missing) {
            waveformWorker_.enqueue(sourceId, std::string(u8.constData(), static_cast<size_t>(u8.size())));
        }
    }

    if (!mediaBin_.empty()) {
        selectedBinIndex_ = 0;
        applyInspectorFromBinIndex(0);
    }

    timelineModel_.loadProjectState(doc.tracks, doc.clips, doc.positionMs, doc.nextClipId, doc.audioTracks);
    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);

    previewMode_ = doc.clips.empty() ? QStringLiteral("source") : QStringLiteral("program");
    activePane_ = doc.clips.empty() ? QStringLiteral("mediaBin") : QStringLiteral("timeline");
    isDirty_ = false;
    saveStatusText_ = QStringLiteral("Saved");
    appMode_ = QStringLiteral("editor");

    emit mediaBinChanged();
    emit projectChanged();
    emit saveStateChanged();
    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit previewModeChanged();
    emit focusChanged();
    emit appModeChanged();
    refreshScrubPreview();
    return true;
}

bool AppController::openProjectUrl(const QUrl& projectFileUrl) {
    if (!projectFileUrl.isLocalFile()) return false;
    return openProjectFile(projectFileUrl.toLocalFile());
}

bool AppController::saveCurrentProject() {
    if (currentProjectPath_.isEmpty()) return false;
    autoSaveTimer_.stop();
    saveStatusText_ = QStringLiteral("Saving...");
    emit saveStateChanged();

    savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    const auto doc = buildCurrentDocument();
    QString err;
    if (!cernia::project::saveProjectDocument(doc, currentProjectPath_, err)) {
        projectErrorText_ = err;
        saveStatusText_ = QStringLiteral("Save failed");
        emit saveStateChanged();
        emit projectListChanged();
        return false;
    }

    isDirty_ = false;
    saveStatusText_ = QStringLiteral("Saved");
    emit saveStateChanged();
    refreshProjectList();
    return true;
}

bool AppController::saveCurrentProjectAs(const QUrl& targetFileUrl) {
    if (!targetFileUrl.isLocalFile()) return false;
    QString path = targetFileUrl.toLocalFile();
    if (!path.endsWith(QStringLiteral(".cernia"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".cernia");
    }

    const QString oldDir = QFileInfo(currentProjectPath_).absolutePath();
    const QString newDir = QFileInfo(path).absolutePath();
    if (!oldDir.isEmpty() && oldDir.compare(newDir, Qt::CaseInsensitive) != 0 && !currentPosterFile_.isEmpty()) {
        const QString oldPoster = QDir(oldDir).filePath(currentPosterFile_);
        const QString newPoster = QDir(newDir).filePath(currentPosterFile_);
        if (QFileInfo::exists(oldPoster) && !QFileInfo::exists(newPoster)) {
            QDir().mkpath(newDir);
            QFile::copy(oldPoster, newPoster);
        }
    }

    currentProjectPath_ = QDir::cleanPath(path);
    const QString base = QFileInfo(path).completeBaseName();
    if (!base.isEmpty() && base.compare(QStringLiteral("project"), Qt::CaseInsensitive) != 0) {
        projectName_ = base;
    }
    projectStore_.registerProjectFile(currentProjectId_, currentProjectPath_);
    emit projectChanged();
    return saveCurrentProject();
}

void AppController::goHome() {
    autoSaveTimer_.stop();
    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    } else if (appMode_ == QStringLiteral("editor") && !currentProjectPath_.isEmpty()) {
        savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    }

    teardownEditorSession();
    currentProjectId_.clear();
    currentProjectPath_.clear();
    currentCreatedAt_.clear();
    isDirty_ = false;
    saveStatusText_.clear();
    appMode_ = QStringLiteral("hub");
    emit projectChanged();
    emit saveStateChanged();
    emit appModeChanged();
    refreshProjectList();
}

bool AppController::renameHubProject(const QString& projectId, const QString& newName) {
    QString err;
    if (!projectStore_.renameProject(projectId, newName, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

bool AppController::duplicateHubProject(const QString& projectId) {
    cernia::project::ProjectSummary sum;
    QString err;
    if (!projectStore_.duplicateProject(projectId, sum, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

bool AppController::deleteHubProject(const QString& projectId, bool deleteFiles) {
    QString err;
    if (!projectStore_.deleteProject(projectId, deleteFiles, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

void AppController::exportHubProject(const QString& projectId, const QUrl& targetDirUrl, bool portableBundle) {
    if (!targetDirUrl.isLocalFile() || isExporting_) return;
    QString srcProjectPath;
    if (!projectStore_.findProjectFilePath(projectId, srcProjectPath)) {
        projectErrorText_ = QStringLiteral("Project file not found for export");
        emit projectListChanged();
        return;
    }

    const QString targetDir = targetDirUrl.toLocalFile();
    if (exportThread_.joinable()) {
        exportThread_.join();
    }
    isExporting_ = true;
    exportStatusText_ = portableBundle ? QStringLiteral("Exporting bundle...") : QStringLiteral("Exporting project...");
    projectErrorText_.clear();
    emit exportStatusChanged();
    emit projectListChanged();

    exportThread_ = std::thread([this, srcProjectPath, targetDir, portableBundle]() {
        QString outPath;
        QString err;
        const bool ok = cernia::project::ProjectStore::exportProjectPackage(
            srcProjectPath, targetDir, portableBundle, outPath, err);
        QMetaObject::invokeMethod(
            this,
            [this, ok, outPath, err]() {
                isExporting_ = false;
                if (ok) {
                    exportStatusText_ = QStringLiteral("Exported to %1").arg(QFileInfo(outPath).fileName());
                    projectErrorText_.clear();
                } else {
                    exportStatusText_.clear();
                    projectErrorText_ = err.isEmpty() ? QStringLiteral("Export failed") : err;
                }
                emit exportStatusChanged();
                emit projectListChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::openProjectFolder(const QString& projectId) {
    const QString dir = projectStore_.projectDirForId(projectId);
    if (!dir.isEmpty() && QFileInfo::exists(dir)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}

bool AppController::relinkMediaItem(int index, const QUrl& newFileUrl) {
    if (!newFileUrl.isLocalFile() || index < 0 || index >= static_cast<int>(mediaBin_.size())) {
        return false;
    }
    const QString newPath = newFileUrl.toLocalFile();
    const QByteArray utf8 = newPath.toUtf8();
    const std::string utf8Str(utf8.constData(), static_cast<size_t>(utf8.size()));
    const auto info = cernia::media::probeMediaFile(utf8Str);
    if (!info.valid) {
        errorMessage_ = QString::fromStdString(info.errorMessage);
        emit mediaChanged();
        return false;
    }

    MediaBinEntry& e = mediaBin_[static_cast<size_t>(index)];
    const QString oldPath = e.filePath;
    e.pathKey = normalizePathKey(QString::fromStdString(info.filePath));
    e.filePath = QString::fromStdString(info.filePath);
    e.fileName = QString::fromStdString(info.fileName);
    e.durationMs = std::max<qint64>(0, static_cast<qint64>(std::llround(info.durationSec * 1000.0)));
    e.fps = (info.hasVideo && info.fps > 0.5) ? info.fps : 30.0;
    e.durationText = formatSmpteTimecode(e.durationMs, e.fps);
    e.hasVideo = info.hasVideo;
    e.hasAudio = info.hasAudio;
    e.missing = false;
    if (info.hasVideo && info.width > 0 && info.height > 0) {
        e.resolutionText = QStringLiteral("%1 x %2").arg(info.width).arg(info.height);
        e.aspectRatio = static_cast<double>(info.width) / static_cast<double>(info.height);
    }

    if (filmstripProvider_) {
        filmstripProvider_->removeSourcePrefix(QStringLiteral("fs_%1_").arg(e.sourceId));
    }
    timelineModel_.relinkSourcePath(oldPath, e.filePath, e.fileName, e.durationMs, e.aspectRatio);
    if (e.hasVideo) {
        thumbnailWorker_.enqueue(utf8Str, e.durationMs);
    }
    waveformPeaks_.erase(e.sourceId);
    waveformWorker_.enqueue(e.sourceId, utf8Str);
    if (selectedBinIndex_ == index) {
        applyInspectorFromBinIndex(index);
    }
    markDirty();
    emit mediaBinChanged();
    refreshScrubPreview();
    return true;
}

void AppController::flushBeforeExit() {
    autoSaveTimer_.stop();
    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    } else if (appMode_ == QStringLiteral("editor") && !currentProjectPath_.isEmpty()) {
        savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    }
}

QString AppController::sequenceSummaryText() const {
    const double fps = sequenceFps_;
    QString fpsStr;
    if (std::abs(fps - std::round(fps)) < 0.005) {
        fpsStr = QString::number(static_cast<int>(std::llround(fps)));
    } else {
        fpsStr = QString::number(fps, 'f', 2);
        while (fpsStr.endsWith(QLatin1Char('0'))) fpsStr.chop(1);
        if (fpsStr.endsWith(QLatin1Char('.'))) fpsStr.chop(1);
    }
    return QStringLiteral("%1x%2 \u2022 %3fps").arg(sequenceWidth_).arg(sequenceHeight_).arg(fpsStr);
}

double AppController::frameDurationMs() const {
    return 1000.0 / normalizeSequenceFps(sequenceFps_);
}

void AppController::setSequencePreset(const QString& preset) {
    int w = 1920;
    int h = 1080;
    if (preset == QStringLiteral("9:16")) {
        w = 1080;
        h = 1920;
    } else if (preset == QStringLiteral("1:1")) {
        w = 1080;
        h = 1080;
    }
    setSequenceSettings(w, h, sequenceFps_);
}

bool AppController::setSequenceSettings(int width, int height, double fps, const QString& background) {
    if (!std::isfinite(fps)) fps = 30.0;
    const int clampedW = std::max(128, std::min(7680, (width / 2) * 2));
    const int clampedH = std::max(128, std::min(4320, (height / 2) * 2));
    const double clampedFps = normalizeSequenceFps(fps);
    const QString nextBg = background.isEmpty()
                               ? sequenceBackground_
                               : cernia::project::normalizeSequenceBackground(background);

    const bool same = (sequenceWidth_ == clampedW && sequenceHeight_ == clampedH &&
                       std::abs(sequenceFps_ - clampedFps) < 0.0005 &&
                       sequenceBackground_ == nextBg);
    if (same) return false;

    const bool fpsChanged = std::abs(sequenceFps_ - clampedFps) >= 0.0005;
    sequenceWidth_ = clampedW;
    sequenceHeight_ = clampedH;
    sequenceFps_ = clampedFps;
    sequenceBackground_ = nextBg;
    sequenceFpsAutoSet_ = true;

    if (clampedW == 1920 && clampedH == 1080) sequencePreset_ = QStringLiteral("16:9");
    else if (clampedW == 1080 && clampedH == 1920) sequencePreset_ = QStringLiteral("9:16");
    else if (clampedW == 1080 && clampedH == 1080) sequencePreset_ = QStringLiteral("1:1");
    else sequencePreset_ = QStringLiteral("Custom");

    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);

    if (fpsChanged && timelineModel_.count() > 0) {
        const qint64 snapped = std::clamp<qint64>(
            snapMsToFrameGrid(timelineModel_.positionMs(), sequenceFps_),
            0,
            timelineModel_.totalDurationMs());
        timelineModel_.setPositionMs(snapped);
    }

    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit playbackChanged();
    emit selectedClipInfoChanged();
    if (fpsChanged && previewMode_ == QStringLiteral("program") && !isPlaying_) {
        refreshScrubPreview();
    }
    return true;
}

int AppController::sourceIdForPath(const QString& localPath) const {
    const QString key = normalizePathKey(localPath);
    for (const auto& entry : mediaBin_) {
        if (entry.pathKey == key) return entry.sourceId;
    }
    return 0;
}

QString AppController::filmstripUrlForKey(const QString& key) const {
    if (!filmstripProvider_ || key.isEmpty()) return {};
    if (!filmstripProvider_->hasTile(key)) return {};
    return QStringLiteral("image://filmstrip/") + key;
}

void AppController::requestFilmstripTiles(const QVariantList& requests) {
    if (!filmstripProvider_) return;
    std::vector<cernia::media::FilmstripRequest> missing;
    missing.reserve(std::min<size_t>(static_cast<size_t>(requests.size()), 96));
    for (const QVariant& v : requests) {
        if (missing.size() >= 96) break;
        const QVariantMap map = v.toMap();
        const QString key = map.value(QStringLiteral("key")).toString();
        const QString path = map.value(QStringLiteral("sourcePath")).toString();
        const qint64 srcMs = map.value(QStringLiteral("sourceMs")).toLongLong();
        if (key.isEmpty() || path.isEmpty() || filmstripProvider_->hasTile(key)) continue;
        const QByteArray u8 = path.toUtf8();
        missing.push_back(cernia::media::FilmstripRequest{
            key,
            std::string(u8.constData(), static_cast<size_t>(u8.size())),
            srcMs
        });
    }
    filmstripBatchGen_ += 1;
    filmstripWorker_.replacePendingBatch(filmstripBatchGen_, std::move(missing));
}

void AppController::maybeAdoptSequenceFps(double fps) {
    if (sequenceFpsAutoSet_ || fps <= 0.5 || fps > 240.0 || !std::isfinite(fps)) return;
    sequenceFps_ = normalizeSequenceFps(fps);
    sequenceFpsAutoSet_ = true;
    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit playbackChanged();
    emit selectedClipInfoChanged();
}

qint64 AppController::safeSeekMs(qint64 targetMs, qint64 durationMs, double fps) const {
    if (durationMs <= 0) return 0;
    const double safeFps = (fps > 0.5 && std::isfinite(fps)) ? fps : 30.0;
    const qint64 frameMs = std::max<qint64>(1, static_cast<qint64>(std::ceil(1000.0 / safeFps)));
    return std::clamp<qint64>(targetMs, 0, std::max<qint64>(0, durationMs - frameMs));
}

QVariantList AppController::mediaBinItems() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(mediaBin_.size()));
    for (const auto& entry : mediaBin_) {
        QVariantMap item;
        item.insert(QStringLiteral("filePath"), entry.filePath);
        item.insert(QStringLiteral("fileName"), entry.fileName);
        item.insert(QStringLiteral("resolutionText"), entry.resolutionText);
        item.insert(QStringLiteral("durationText"), entry.durationText);
        item.insert(QStringLiteral("durationMs"), entry.durationMs);
        item.insert(QStringLiteral("fileSizeText"), entry.fileSizeText);
        item.insert(QStringLiteral("aspectRatio"), entry.aspectRatio);
        item.insert(QStringLiteral("thumbnailUrl"), entry.thumbnailUrl);
        item.insert(QStringLiteral("hasVideo"), entry.hasVideo);
        item.insert(QStringLiteral("hasAudio"), entry.hasAudio);
        item.insert(QStringLiteral("missing"), entry.missing);
        out.push_back(item);
    }
    return out;
}

int AppController::selectedClipTrack() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? (clip->trackIndex + 1) : 0;
}

bool AppController::selectedClipIsAudio() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isAudio;
}

bool AppController::selectedClipLinked() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->linkGroupId > 0;
}

QString AppController::selectedClipStartText() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? formatSmpteTimecode(clip->startMs, sequenceFps_) : QStringLiteral("-");
}

QString AppController::selectedClipDurationText() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? formatSmpteTimecode(clip->durationMs, sequenceFps_) : QStringLiteral("-");
}

QString AppController::selectedClipName() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->fileName : QStringLiteral("-");
}

double AppController::selectedClipScale() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->scale : 1.0;
}

double AppController::selectedClipOffsetX() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->offsetX : 0.0;
}

double AppController::selectedClipOffsetY() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->offsetY : 0.0;
}

double AppController::selectedClipOpacity() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->opacity : 1.0;
}

double AppController::selectedClipVolume() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->volume : 1.0;
}

double AppController::selectedClipFadeInPct() const {
    const auto* c = timelineModel_.clipById(timelineModel_.selectedClipId());
    return c && c->durationMs > 0 ? std::clamp(static_cast<double>(c->fadeInMs) / c->durationMs, 0.0, 1.0) : 0.0;
}

double AppController::selectedClipFadeOutPct() const {
    const auto* c = timelineModel_.clipById(timelineModel_.selectedClipId());
    return c && c->durationMs > 0 ? std::clamp(static_cast<double>(c->fadeOutMs) / c->durationMs, 0.0, 1.0) : 0.0;
}

QString AppController::selectedClipFadeSummaryText() const {
    const auto* c = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!c) return QStringLiteral("-");
    return QStringLiteral("In %1s / Out %2s").arg(c->fadeInMs / 1000.0, 0, 'f', 1).arg(c->fadeOutMs / 1000.0, 0, 'f', 1);
}

double AppController::selectedClipAspectRatio() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (clip && clip->aspectRatio > 0.01) return clip->aspectRatio;
    return sequenceAspectRatio();
}

bool AppController::selectedClipVisibleAtPlayhead() const {
    if (previewMode_ != QStringLiteral("program")) return false;
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip || clip->missing) return false;
    if (clip->isAudio) return false;
    if (!clip->layerVisible || !timelineModel_.isTrackVisible(clip->trackIndex)) return false;
    const qint64 pos = timelineModel_.positionMs();
    return pos >= clip->startMs && pos < clip->startMs + clip->durationMs;
}

bool AppController::selectedClipIsText() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText;
}

QString AppController::selectedClipText() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText ? clip->textContent : QString();
}

QString AppController::selectedClipFontFamily() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText ? clip->fontFamily : QStringLiteral("Segoe UI");
}

int AppController::selectedClipFontSize() const {
    const auto clip = evaluatedSelectedClip();
    return clip && clip->isText ? clip->fontSize : 64;
}

bool AppController::selectedClipFontBold() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText && clip->fontBold;
}

QString AppController::selectedClipTextColor() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->textColor : QStringLiteral("#ffffff");
}

QString AppController::selectedClipOutlineColor() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->outlineColor : QStringLiteral("#000000");
}

int AppController::selectedClipOutlineWidth() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->outlineWidth : 4;
}

QString AppController::selectedClipBgColor() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText ? clip->bgColor : QStringLiteral("transparent");
}

int AppController::selectedClipTextAlign() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText ? clip->textAlign : 1;
}

bool AppController::selectedClipIsShape() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isShape;
}

QString AppController::selectedClipShapeType() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->shapeType : QStringLiteral("roundedRect");
}

double AppController::selectedClipShapeWidth() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->shapeWidth : 360.0;
}

double AppController::selectedClipShapeHeight() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->shapeHeight : 360.0;
}

double AppController::selectedClipCornerRadius() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->cornerRadius : 32.0;
}

double AppController::selectedClipScaleY() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->scaleY : 1.0;
}

bool AppController::selectedClipScaleLinked() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->scaleLinked : true;
}

double AppController::selectedClipRotationDeg() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->rotationDeg : 0.0;
}

double AppController::selectedClipPivotX() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->pivotX : 0.0;
}

double AppController::selectedClipPivotY() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->pivotY : 0.0;
}

double AppController::selectedClipOffsetZ() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->offsetZ : 0.0;
}

double AppController::selectedClipSkewX() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->skewX : 0.0;
}

double AppController::selectedClipSkewY() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->skewY : 0.0;
}

double AppController::selectedClipSpeed() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->speed : 1.0;
}

bool AppController::selectedClipFlipH() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->flipH;
}

bool AppController::selectedClipFlipV() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->flipV;
}

QString AppController::selectedClipFillMode() const {
    const auto clip = evaluatedSelectedClip();
    if (!clip || clip->isAudio) return QStringLiteral("default");
    return clip->fillMode;
}

QString AppController::selectedClipFillColor2() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->fillColor2 : QStringLiteral("#71717a");
}

QString AppController::selectedClipFillGradientType() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->fillGradientType : QStringLiteral("linear");
}

double AppController::selectedClipFillGradientAngle() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->fillGradientAngle : 90.0;
}

bool AppController::selectedClipFillEnabled() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->fillEnabled : true;
}

bool AppController::selectedClipStrokeEnabled() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->strokeEnabled : true;
}

QString AppController::selectedClipStrokeStyle() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->strokeStyle : QStringLiteral("square");
}

bool AppController::selectedClipBorderEnabled() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->borderEnabled : false;
}

QString AppController::selectedClipBorderColor() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->borderColor : QStringLiteral("#ffffff");
}

int AppController::selectedClipBorderWidth() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->borderWidth : 4;
}

QString AppController::selectedClipBorderAlign() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->borderAlign : QStringLiteral("inside");
}

bool AppController::selectedClipShadowEnabled() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowEnabled : false;
}

QString AppController::selectedClipShadowColor() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowColor : QStringLiteral("#99000000");
}

double AppController::selectedClipShadowAlpha() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowAlpha : 0.6;
}

int AppController::selectedClipShadowBlur() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowBlur : 12;
}

double AppController::selectedClipShadowOffsetX() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowOffsetX : 6.0;
}

double AppController::selectedClipShadowOffsetY() const {
    const auto clip = evaluatedSelectedClip();
    return clip && !clip->isAudio ? clip->shadowOffsetY : 6.0;
}

QString AppController::selectedClipBlendMode() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->blendMode : QStringLiteral("normal");
}

QVariantList AppController::effectCategories() const {
    QVariantList out;
    const auto& catalog = cernia::media::allEffectCatalog();
    for (const auto& category : cernia::media::allEffectCategories()) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), category.id);
        item.insert(QStringLiteral("name"), category.name);
        item.insert(QStringLiteral("description"), category.description);
        item.insert(QStringLiteral("illustration"), category.illustrationPath);
        int count = 0;
        for (const auto& meta : catalog) {
            if (meta.categoryId == category.id) ++count;
        }
        item.insert(QStringLiteral("count"), count);
        out.push_back(item);
    }
    return out;
}

QVariantList AppController::effectCatalog() const {
    QVariantList out;
    for (const auto& meta : cernia::media::allEffectCatalog()) {
        QVariantMap item;
        item.insert(QStringLiteral("type"), meta.type);
        item.insert(QStringLiteral("name"), meta.name);
        item.insert(QStringLiteral("categoryId"), meta.categoryId);
        item.insert(QStringLiteral("description"), meta.description);
        out.push_back(item);
    }
    return out;
}

QVariantList AppController::selectedClipEffects() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip) return {};
    const TimelineClip eval = evaluateClipAt(*clip, timelineModel_.positionMs());
    QVariantList out;
    out.reserve(static_cast<qsizetype>(eval.effects.size()));
    for (const auto& effect : eval.effects) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), effect.id);
        item.insert(QStringLiteral("type"), effect.type);
        item.insert(QStringLiteral("enabled"), effect.enabled);
        item.insert(QStringLiteral("param1"), effect.param1);
        item.insert(QStringLiteral("param2"), effect.param2);
        item.insert(QStringLiteral("p1Key"), QStringLiteral("fx:%1:p1").arg(effect.id));
        item.insert(QStringLiteral("p2Key"), QStringLiteral("fx:%1:p2").arg(effect.id));
        const cernia::media::EffectMeta* meta = cernia::media::findEffectMeta(effect.type);
        const cernia::media::EffectParamMeta p1 = meta ? meta->param1 : cernia::media::EffectParamMeta{};
        const bool hasP2 = meta ? meta->hasParam2 : false;
        const cernia::media::EffectParamMeta p2 = meta ? meta->param2 : cernia::media::EffectParamMeta{};
        item.insert(QStringLiteral("name"), meta ? meta->name : effect.type);
        item.insert(QStringLiteral("categoryId"), meta ? meta->categoryId : QString());
        item.insert(QStringLiteral("p1Label"), p1.label);
        item.insert(QStringLiteral("p1Min"), p1.minVal);
        item.insert(QStringLiteral("p1Max"), p1.maxVal);
        item.insert(QStringLiteral("p1Default"), p1.defaultVal);
        item.insert(QStringLiteral("p1Step"), p1.stepSize);
        item.insert(QStringLiteral("p1Mult"), p1.displayMultiplier);
        item.insert(QStringLiteral("p1Decimals"), p1.decimals);
        item.insert(QStringLiteral("p1Suffix"), p1.suffix);
        item.insert(QStringLiteral("p1Centered"), p1.centeredZero);
        item.insert(QStringLiteral("p1Toggle"), p1.isToggle);
        item.insert(QStringLiteral("hasP2"), hasP2);
        item.insert(QStringLiteral("p2Label"), p2.label);
        item.insert(QStringLiteral("p2Min"), p2.minVal);
        item.insert(QStringLiteral("p2Max"), p2.maxVal);
        item.insert(QStringLiteral("p2Default"), p2.defaultVal);
        item.insert(QStringLiteral("p2Step"), p2.stepSize);
        item.insert(QStringLiteral("p2Mult"), p2.displayMultiplier);
        item.insert(QStringLiteral("p2Decimals"), p2.decimals);
        item.insert(QStringLiteral("p2Suffix"), p2.suffix);
        item.insert(QStringLiteral("p2Centered"), p2.centeredZero);
        item.insert(QStringLiteral("p2Toggle"), p2.isToggle);
        out.push_back(item);
    }
    return out;
}

bool AppController::selectedClipLayerVisible() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->layerVisible : true;
}

bool AppController::selectedClipLayerLocked() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->layerLocked;
}

bool AppController::selectedClipLayerMuted() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->layerMuted;
}

int AppController::selectedClipNativeWidth() {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip || (!clip->isText && !clip->isShape)) return 0;
    return static_cast<int>(std::llround(ensureVectorFrame(*clip).logicalW));
}

int AppController::selectedClipNativeHeight() {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip || (!clip->isText && !clip->isShape)) return 0;
    return static_cast<int>(std::llround(ensureVectorFrame(*clip).logicalH));
}

QVariantList AppController::orderedLayerIds() const {
    return timelineModel_.orderedLayerIds();
}

QVariantList AppController::waveformBars(int sourceId, qint64 inMs, qint64 durationMs, int barCount) const {
    const auto it = waveformPeaks_.find(sourceId);
    if (it == waveformPeaks_.end() || it->second.empty() || durationMs <= 0 || barCount <= 0) return {};
    const auto& peaks = it->second;
    const int safeBars = std::clamp(barCount, 1, 640);
    const double startIdx = static_cast<double>(inMs) / static_cast<double>(cernia::media::kWaveformPeakStepMs);
    const double endIdx = static_cast<double>(inMs + durationMs) / static_cast<double>(cernia::media::kWaveformPeakStepMs);
    const double span = endIdx - startIdx;
    const int maxIndex = static_cast<int>(peaks.size()) - 1;
    QVariantList bars;
    bars.reserve(safeBars);
    for (int b = 0; b < safeBars; ++b) {
        const double barStart = startIdx + span * static_cast<double>(b) / static_cast<double>(safeBars);
        const double barEnd = startIdx + span * static_cast<double>(b + 1) / static_cast<double>(safeBars);
        const int i0 = std::clamp(static_cast<int>(std::floor(barStart)), 0, maxIndex);
        const int i1 = std::clamp(std::max(i0, static_cast<int>(std::ceil(barEnd)) - 1), 0, maxIndex);
        float peak = 0.0f;
        double sum = 0.0;
        int count = 0;
        for (int i = i0; i <= i1; ++i) {
            const float v = peaks[static_cast<size_t>(i)];
            peak = std::max(peak, v);
            sum += static_cast<double>(v);
            ++count;
        }
        const float avg = count > 0 ? static_cast<float>(sum / static_cast<double>(count)) : 0.0f;
        const float combined = std::clamp(avg * 0.65f + peak * 0.35f, 0.0f, 1.0f);
        bars.push_back(static_cast<double>(combined));
    }
    return bars;
}

qint64 AppController::positionMs() const {
    return previewMode_ == QStringLiteral("program") ? timelineModel_.positionMs() : sourcePositionMs_;
}

QString AppController::positionText() const {
    const double fps = previewMode_ == QStringLiteral("program") ? sequenceFps_ : selectedFps_;
    return formatSmpteTimecode(positionMs(), fps);
}

qint64 AppController::activeDurationMs() const {
    return previewMode_ == QStringLiteral("program") ? timelineModel_.totalDurationMs() : selectedDurationMs_;
}

QString AppController::activeDurationText() const {
    const double fps = previewMode_ == QStringLiteral("program") ? sequenceFps_ : selectedFps_;
    return formatSmpteTimecode(activeDurationMs(), fps);
}

bool AppController::canPlay() const {
    if (previewMode_ == QStringLiteral("program")) {
        return timelineModel_.count() > 0 && timelineModel_.totalDurationMs() > 0;
    }
    return selectedBinIndex_ >= 0 && selectedBinIndex_ < static_cast<int>(mediaBin_.size()) &&
           mediaBin_[static_cast<size_t>(selectedBinIndex_)].hasVideo && selectedDurationMs_ > 0;
}

void AppController::setActivePane(const QString& pane) {
    if (activePane_ == pane) return;
    activePane_ = pane;
    emit focusChanged();
}

void AppController::setPreviewMode(const QString& mode) {
    const QString normalized = mode == QStringLiteral("program") ? QStringLiteral("program") : QStringLiteral("source");
    if (previewMode_ == normalized) return;
    pauseInternal(false);
    previewMode_ = normalized;
    emit previewModeChanged();
    emit sequenceChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

void AppController::setEditTool(const QString& tool) {
    const QString next = tool == QStringLiteral("razor") ? QStringLiteral("razor") : QStringLiteral("select");
    if (editTool_ == next) return;
    editTool_ = next;
    emit editToolChanged();
}

void AppController::deleteActiveSelection() {
    if (activePane_ == QStringLiteral("mediaBin") && selectedBinIndex_ >= 0) {
        removeBinItem(selectedBinIndex_);
        return;
    }
    if (activePane_ == QStringLiteral("timeline") && timelineModel_.selectedClipId() >= 0) {
        removeSelectedClip();
    }
}

void AppController::rippleDeleteSelected() {
    if (activePane_ == QStringLiteral("timeline") && timelineModel_.selectedClipId() >= 0) {
        timelineModel_.rippleDeleteClip(timelineModel_.selectedClipId());
    }
}

void AppController::undo() {
    timelineModel_.undo();
}

void AppController::redo() {
    timelineModel_.redo();
}

void AppController::copySelectedClip() {
    timelineModel_.copySelectedClip();
}

void AppController::pasteAtPlayhead() {
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.pasteClipAt(timelineModel_.positionMs());
}

void AppController::duplicateSelectedClip() {
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.duplicateSelectedClip();
}

void AppController::openFileUrl(const QUrl& fileUrl) {
    if (!fileUrl.isLocalFile()) {
        errorMessage_ = QStringLiteral("Only local video files are supported");
        emit mediaChanged();
        return;
    }
    openFilePath(fileUrl.toLocalFile());
}

void AppController::openFilePath(const QString& localPath) {
    const int idx = ensureBinEntry(localPath, true);
    if (idx < 0) return;
    setActivePane(QStringLiteral("mediaBin"));
    pauseInternal(false);
    sourcePositionMs_ = 0;
    applyInspectorFromBinIndex(idx);
    if (previewMode_ != QStringLiteral("source")) {
        previewMode_ = QStringLiteral("source");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit mediaBinChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

int AppController::ensureBinEntry(const QString& localPath, bool selectAdded) {
    const QString key = normalizePathKey(localPath);
    for (size_t i = 0; i < mediaBin_.size(); ++i) {
        if (mediaBin_[i].pathKey == key) {
            if (selectAdded) selectedBinIndex_ = static_cast<int>(i);
            errorMessage_.clear();
            return static_cast<int>(i);
        }
    }

    const QByteArray utf8 = localPath.toUtf8();
    const std::string utf8Str(utf8.constData(), static_cast<size_t>(utf8.size()));
    const auto info = cernia::media::probeMediaFile(utf8Str);
    if (!info.valid) {
        errorMessage_ = QString::fromStdString(info.errorMessage);
        emit mediaChanged();
        return -1;
    }

    MediaBinEntry entry;
    entry.sourceId = nextThumbId_++;
    entry.thumbId = QStringLiteral("thumb_%1").arg(entry.sourceId);
    entry.pathKey = key;
    entry.filePath = QString::fromStdString(info.filePath);
    entry.fileName = QString::fromStdString(info.fileName);
    entry.containerFormat = info.containerFormat.empty() ? QStringLiteral("-") : QString::fromStdString(info.containerFormat);
    entry.containerLongName = QString::fromStdString(info.containerLongName);
    entry.durationMs = std::max<qint64>(0, static_cast<qint64>(std::llround(info.durationSec * 1000.0)));
    entry.fps = (info.hasVideo && info.fps > 0.5) ? info.fps : 30.0;
    entry.durationText = formatSmpteTimecode(entry.durationMs, entry.fps);
    entry.bitrateText = formatBitrate(info.totalBitrateBps);
    entry.fileSizeText = formatBytes(info.fileSizeBytes);
    entry.hasVideo = info.hasVideo;
    entry.hasAudio = info.hasAudio;

    if (info.hasVideo && info.width > 0 && info.height > 0) {
        entry.resolutionText = QStringLiteral("%1 x %2").arg(info.width).arg(info.height);
        entry.aspectRatio = static_cast<double>(info.width) / static_cast<double>(info.height);
    } else {
        entry.resolutionText = info.hasVideo ? QStringLiteral("Unknown") : QStringLiteral("None");
        entry.aspectRatio = 16.0 / 9.0;
    }

    entry.fpsText = (info.hasVideo && info.fps > 0.0) ? QStringLiteral("%1 fps").arg(info.fps, 0, 'f', 2) : QStringLiteral("-");

    if (info.hasVideo) {
        QString v = QString::fromStdString(info.videoCodec).toUpper();
        if (!info.pixelFormat.empty()) v += QStringLiteral(" (%1)").arg(QString::fromStdString(info.pixelFormat));
        entry.videoCodecText = v;
    } else {
        entry.videoCodecText = QStringLiteral("None");
    }

    if (info.hasAudio) {
        QString a = QString::fromStdString(info.audioCodec).toUpper();
        if (info.audioSampleRate > 0) a += QStringLiteral(" / %1 Hz").arg(info.audioSampleRate);
        if (info.audioChannels > 0) a += QStringLiteral(" / %1 ch").arg(info.audioChannels);
        entry.audioCodecText = a;
    } else {
        entry.audioCodecText = QStringLiteral("None");
    }

    const qint64 durForThumb = entry.durationMs;
    const bool hasVid = entry.hasVideo;
    const int sourceId = entry.sourceId;
    mediaBin_.push_back(std::move(entry));
    const int newIdx = static_cast<int>(mediaBin_.size()) - 1;
    if (selectAdded) selectedBinIndex_ = newIdx;
    errorMessage_.clear();

    if (hasVid) thumbnailWorker_.enqueue(utf8Str, durForThumb);
    waveformWorker_.enqueue(sourceId, utf8Str);
    markDirty();
    return newIdx;
}

void AppController::applyInspectorFromBinIndex(int index) {
    if (index < 0 || index >= static_cast<int>(mediaBin_.size())) {
        hasMedia_ = false;
        fileName_.clear();
        filePath_.clear();
        containerFormat_ = QStringLiteral("-");
        containerDetail_.clear();
        resolutionText_ = QStringLiteral("-");
        aspectRatio_ = 16.0 / 9.0;
        selectedFps_ = 30.0;
        fpsText_ = QStringLiteral("-");
        selectedDurationMs_ = 0;
        durationText_ = QStringLiteral("00:00:00:00");
        videoCodecText_ = QStringLiteral("-");
        audioCodecText_ = QStringLiteral("-");
        bitrateText_ = QStringLiteral("-");
        fileSizeText_ = QStringLiteral("-");
        emit mediaChanged();
        emit sequenceChanged();
        return;
    }

    const MediaBinEntry& e = mediaBin_[static_cast<size_t>(index)];
    hasMedia_ = true;
    errorMessage_.clear();
    fileName_ = e.fileName;
    filePath_ = e.filePath;
    containerFormat_ = e.containerFormat;
    containerDetail_ = e.containerLongName;
    resolutionText_ = e.resolutionText;
    aspectRatio_ = e.aspectRatio;
    selectedFps_ = e.fps;
    fpsText_ = e.fpsText;
    selectedDurationMs_ = e.durationMs;
    durationText_ = e.durationText;
    videoCodecText_ = e.videoCodecText;
    audioCodecText_ = e.audioCodecText;
    bitrateText_ = e.bitrateText;
    fileSizeText_ = e.fileSizeText;
    emit mediaChanged();
    emit sequenceChanged();
}

void AppController::selectBinItem(int index) {
    if (index < 0 || index >= static_cast<int>(mediaBin_.size())) return;
    setActivePane(QStringLiteral("mediaBin"));
    pauseInternal(false);
    selectedBinIndex_ = index;
    sourcePositionMs_ = 0;
    applyInspectorFromBinIndex(index);
    if (previewMode_ != QStringLiteral("source")) {
        previewMode_ = QStringLiteral("source");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit mediaBinChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

void AppController::removeBinItem(int index) {
    if (index < 0 || index >= static_cast<int>(mediaBin_.size())) return;
    pauseInternal(false);
    const QString removedPath = mediaBin_[static_cast<size_t>(index)].filePath;
    const QString removedThumbId = mediaBin_[static_cast<size_t>(index)].thumbId;
    const int removedSourceId = mediaBin_[static_cast<size_t>(index)].sourceId;
    if (thumbnailProvider_) thumbnailProvider_->removeThumbnail(removedThumbId);
    if (filmstripProvider_) filmstripProvider_->removeSourcePrefix(QStringLiteral("fs_%1_").arg(removedSourceId));
    waveformPeaks_.erase(removedSourceId);

    mediaBin_.erase(mediaBin_.begin() + index);
    timelineModel_.removeClipsBySourcePath(removedPath);

    if (mediaBin_.empty()) {
        selectedBinIndex_ = -1;
        sourcePositionMs_ = 0;
    } else if (selectedBinIndex_ >= static_cast<int>(mediaBin_.size())) {
        selectedBinIndex_ = static_cast<int>(mediaBin_.size()) - 1;
        sourcePositionMs_ = 0;
    }
    applyInspectorFromBinIndex(selectedBinIndex_);
    markDirty();
    emit mediaBinChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

void AppController::clearMedia() {
    pauseInternal(false);
    filmstripWorker_.cancelAll();
    if (thumbnailProvider_) thumbnailProvider_->clear();
    if (filmstripProvider_) filmstripProvider_->clear();
    mediaBin_.clear();
    waveformWorker_.clearPending();
    waveformPeaks_.clear();
    waveformRevision_ += 1;
    emit waveformRevisionChanged();
    timelineModel_.clear();
    selectedBinIndex_ = -1;
    sourcePositionMs_ = 0;
    errorMessage_.clear();
    applyInspectorFromBinIndex(-1);
    markDirty();
    emit mediaBinChanged();
    emit playbackChanged();
    clearPreview();
}

void AppController::addBinItemToTimeline(int index) {
    if (index < 0 || index >= static_cast<int>(mediaBin_.size())) return;
    const MediaBinEntry& e = mediaBin_[static_cast<size_t>(index)];
    if ((!e.hasVideo && !e.hasAudio) || e.durationMs <= 0) {
        errorMessage_ = QStringLiteral("Only media clips with valid duration can be placed on Timeline");
        emit mediaChanged();
        return;
    }
    if (timelineModel_.count() == 0) maybeAdoptSequenceFps(e.fps);
    setActivePane(QStringLiteral("timeline"));
    if (e.hasVideo) {
        if (e.hasAudio) {
            timelineModel_.addLinkedVideoAudioClip(e.filePath, e.fileName, e.durationMs, 0, 0, -1, e.aspectRatio);
        } else {
            timelineModel_.addClipAt(e.filePath, e.fileName, e.durationMs, 0, -1, e.aspectRatio);
        }
    } else {
        timelineModel_.addAudioClipAt(e.filePath, e.fileName, e.durationMs, 0, -1);
    }
    if (previewMode_ != QStringLiteral("program")) {
        previewMode_ = QStringLiteral("program");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit playbackChanged();
}

void AppController::addPathToTimelineAt(const QString& localPath, int trackIndex, qint64 startMs) {
    const int idx = ensureBinEntry(localPath, true);
    if (idx < 0) return;
    applyInspectorFromBinIndex(idx);
    emit mediaBinChanged();
    const MediaBinEntry& e = mediaBin_[static_cast<size_t>(idx)];
    if ((!e.hasVideo && !e.hasAudio) || e.durationMs <= 0) {
        errorMessage_ = QStringLiteral("Only media clips with valid duration can be placed on Timeline");
        emit mediaChanged();
        return;
    }
    if (timelineModel_.count() == 0) maybeAdoptSequenceFps(e.fps);
    setActivePane(QStringLiteral("timeline"));
    if (e.hasVideo) {
        if (e.hasAudio) {
            timelineModel_.addLinkedVideoAudioClip(e.filePath, e.fileName, e.durationMs, trackIndex, trackIndex, startMs, e.aspectRatio);
        } else {
            timelineModel_.addClipAt(e.filePath, e.fileName, e.durationMs, trackIndex, startMs, e.aspectRatio);
        }
    } else {
        timelineModel_.addAudioClipAt(e.filePath, e.fileName, e.durationMs, 0, startMs);
    }
    if (previewMode_ != QStringLiteral("program")) {
        previewMode_ = QStringLiteral("program");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit playbackChanged();
}

void AppController::dropExternalUrlsToTimelineAt(const QList<QUrl>& urls, int trackIndex, qint64 startMs) {
    qint64 cursor = startMs;
    bool addedAny = false;
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const int idx = ensureBinEntry(url.toLocalFile(), true);
        if (idx < 0) continue;
        applyInspectorFromBinIndex(idx);
        const MediaBinEntry& e = mediaBin_[static_cast<size_t>(idx)];
        if ((e.hasVideo || e.hasAudio) && e.durationMs > 0) {
            if (timelineModel_.count() == 0) maybeAdoptSequenceFps(e.fps);
            int cid = -1;
            if (e.hasVideo) {
                if (e.hasAudio) {
                    cid = timelineModel_.addLinkedVideoAudioClip(
                        e.filePath, e.fileName, e.durationMs, trackIndex, trackIndex, cursor, e.aspectRatio);
                } else {
                    cid = timelineModel_.addClipAt(
                        e.filePath, e.fileName, e.durationMs, trackIndex, cursor, e.aspectRatio);
                }
            } else {
                cid = timelineModel_.addAudioClipAt(e.filePath, e.fileName, e.durationMs, 0, cursor);
            }
            if (cid >= 0) {
                if (const auto* placed = timelineModel_.clipById(cid)) {
                    cursor = placed->startMs + placed->durationMs;
                }
                addedAny = true;
            }
        }
    }
    if (addedAny) {
        setActivePane(QStringLiteral("timeline"));
        if (previewMode_ != QStringLiteral("program")) {
            previewMode_ = QStringLiteral("program");
            emit previewModeChanged();
            emit sequenceChanged();
        }
        emit mediaBinChanged();
        emit playbackChanged();
    }
}

void AppController::addAudioPathToTimelineAt(const QString& localPath, int audioTrackIndex, qint64 startMs) {
    const int idx = ensureBinEntry(localPath, true);
    if (idx < 0) return;
    applyInspectorFromBinIndex(idx);
    emit mediaBinChanged();
    const MediaBinEntry& e = mediaBin_[static_cast<size_t>(idx)];
    if (!e.hasAudio || e.durationMs <= 0) {
        errorMessage_ = QStringLiteral("Only audio clips with valid duration can be placed on Audio track");
        emit mediaChanged();
        return;
    }
    if (timelineModel_.count() == 0) maybeAdoptSequenceFps(e.fps);
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.addAudioClipAt(e.filePath, e.fileName, e.durationMs, audioTrackIndex, startMs);
    if (previewMode_ != QStringLiteral("program")) {
        previewMode_ = QStringLiteral("program");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit playbackChanged();
}

void AppController::dropExternalUrlsToAudioTrackAt(const QList<QUrl>& urls, int audioTrackIndex, qint64 startMs) {
    qint64 cursor = startMs;
    bool addedAny = false;
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const int idx = ensureBinEntry(url.toLocalFile(), true);
        if (idx < 0) continue;
        applyInspectorFromBinIndex(idx);
        const MediaBinEntry& e = mediaBin_[static_cast<size_t>(idx)];
        if (!e.hasAudio || e.durationMs <= 0) continue;
        if (timelineModel_.count() == 0) maybeAdoptSequenceFps(e.fps);
        const int cid = timelineModel_.addAudioClipAt(
            e.filePath, e.fileName, e.durationMs, audioTrackIndex, cursor);
        if (cid >= 0) {
            if (const auto* placed = timelineModel_.clipById(cid)) {
                cursor = placed->startMs + placed->durationMs;
            }
            addedAny = true;
        }
    }
    if (addedAny) {
        setActivePane(QStringLiteral("timeline"));
        if (previewMode_ != QStringLiteral("program")) {
            previewMode_ = QStringLiteral("program");
            emit previewModeChanged();
            emit sequenceChanged();
        }
        emit mediaBinChanged();
        emit playbackChanged();
    }
}

void AppController::unlinkSelectedClip() {
    const int id = timelineModel_.selectedClipId();
    if (id >= 0) timelineModel_.unlinkClip(id);
}

void AppController::addAudioTrack() {
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.addAudioTrack();
}

int AppController::addTextClipAtPlayhead(const QString& initialText) {
    if (isPlaying_) pauseInternal(false);
    const int trackIdx = std::max(0, timelineModel_.trackCount() - 1);
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    const int id = timelineModel_.addTextClipAt(
        initialText, trackIdx, startMs, 4000, sequenceAspectRatio());
    if (previewMode_ != QStringLiteral("program")) {
        previewMode_ = QStringLiteral("program");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    setActivePane(QStringLiteral("timeline"));
    refreshScrubPreview();
    emit selectedClipInfoChanged();
    emit selectedClipOverlayChanged();
    return id;
}

void AppController::setSelectedClipText(
    const QString& textContent,
    const QString& fontFamily,
    int fontSize,
    bool fontBold,
    const QString& textColor,
    const QString& outlineColor,
    int outlineWidth,
    const QString& bgColor,
    int textAlign,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    throttleVectorRefresh_ = !recordUndo;
    timelineModel_.updateClipText(
        id,
        textContent,
        fontFamily,
        fontSize,
        fontBold,
        textColor,
        outlineColor,
        outlineWidth,
        bgColor,
        textAlign,
        recordUndo);
    throttleVectorRefresh_ = false;
}

int AppController::addShapeClipAtPlayhead(const QString& shapeType) {
    if (isPlaying_) pauseInternal(false);
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    const int id = timelineModel_.addShapeClipAt(shapeType, startMs, 4000, sequenceAspectRatio());
    if (previewMode_ != QStringLiteral("program")) {
        previewMode_ = QStringLiteral("program");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    setActivePane(QStringLiteral("timeline"));
    refreshScrubPreview();
    emit selectedClipInfoChanged();
    emit selectedClipOverlayChanged();
    return id;
}

bool AppController::moveLayerOrder(int clipId, int delta) {
    return timelineModel_.moveLayerOrder(clipId, delta);
}

bool AppController::setLayerOrderTo(int clipId, int targetVisualIndex) {
    return timelineModel_.setLayerOrderTo(clipId, targetVisualIndex);
}

bool AppController::setLayerVisible(int clipId, bool visible) {
    return timelineModel_.setLayerVisible(clipId, visible);
}

bool AppController::setLayerLocked(int clipId, bool locked) {
    return timelineModel_.setLayerLocked(clipId, locked);
}

bool AppController::setLayerMuted(int clipId, bool muted) {
    return timelineModel_.setLayerMuted(clipId, muted);
}

bool AppController::moveLayerStart(int clipId, qint64 targetStartMs) {
    setActivePane(QStringLiteral("timeline"));
    return timelineModel_.moveLayerStart(clipId, targetStartMs);
}

bool AppController::trimLayerLeft(int clipId, qint64 newStartMs) {
    setActivePane(QStringLiteral("timeline"));
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    return timelineModel_.trimLayerLeft(clipId, newStartMs, frameMs);
}

bool AppController::trimLayerRight(int clipId, qint64 newEndMs) {
    setActivePane(QStringLiteral("timeline"));
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    return timelineModel_.trimLayerRight(clipId, newEndMs, frameMs);
}

bool AppController::setSelectedLayerTransform(
    double scaleX,
    double scaleY,
    bool scaleLinked,
    double offsetX,
    double offsetY,
    double rotationDeg,
    double pivotX,
    double pivotY,
    double opacity,
    const QString& blendMode,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerTransform(
        id, scaleX, scaleY, scaleLinked, offsetX, offsetY, rotationDeg, pivotX, pivotY, opacity, blendMode, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerExtraTransform(
    double offsetZ,
    double skewX,
    double skewY,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerExtraTransform(id, offsetZ, skewX, skewY, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedClipSpeed(double speed, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.updateClipSpeed(id, speed, recordUndo);
}

bool AppController::setSelectedLayerStyle(
    bool fillEnabled,
    const QString& fillColor,
    bool strokeEnabled,
    const QString& outlineColor,
    int outlineWidth,
    bool shadowEnabled,
    const QString& shadowColor,
    int shadowBlur,
    double shadowOffsetX,
    double shadowOffsetY,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerStyle(
        id, fillEnabled, fillColor, strokeEnabled, outlineColor, outlineWidth,
        shadowEnabled, shadowColor, shadowBlur, shadowOffsetX, shadowOffsetY, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerFill(
    const QString& fillMode,
    const QString& fillColor,
    const QString& fillColor2,
    const QString& gradientType,
    double gradientAngle,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerFill(
        id, fillMode, fillColor, fillColor2, gradientType, gradientAngle, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerStroke(
    bool enabled,
    const QString& color,
    int width,
    const QString& style,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerStroke(id, enabled, color, width, style, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerBorder(
    bool enabled,
    const QString& color,
    int width,
    const QString& align,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerBorder(id, enabled, color, width, align, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerShadow(
    bool enabled,
    const QString& color,
    double alpha,
    int blur,
    double offsetX,
    double offsetY,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerShadow(
        id, enabled, color, alpha, blur, offsetX, offsetY, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::replaceSelectedClipMedia(const QUrl& fileUrl) {
    const int id = timelineModel_.selectedClipId();
    const auto* clip = timelineModel_.clipById(id);
    if (!clip || clip->isAudio || clip->isText || clip->isShape || !fileUrl.isLocalFile()) {
        return false;
    }
    const QString localPath = fileUrl.toLocalFile();
    bool changed = false;
    if (isStaticImagePath(localPath)) {
        const QImage img(localPath);
        if (img.isNull()) return false;
        const double aspect = img.height() > 0
            ? static_cast<double>(img.width()) / static_cast<double>(img.height())
            : clip->aspectRatio;
        const qint64 dur = clip->durationMs > 0 ? clip->durationMs : 4000;
        changed = timelineModel_.replaceClipMediaSource(
            id, localPath, QFileInfo(localPath).fileName(), dur, aspect);
    } else {
        const int idx = ensureBinEntry(localPath, false);
        if (idx < 0 || idx >= static_cast<int>(mediaBin_.size())) return false;
        const MediaBinEntry& entry = mediaBin_[static_cast<size_t>(idx)];
        if (!entry.hasVideo || entry.durationMs <= 0) return false;
        changed = timelineModel_.replaceClipMediaSource(
            id, entry.filePath, entry.fileName, entry.durationMs, entry.aspectRatio);
        if (changed) emit mediaBinChanged();
    }
    if (!changed) return false;
    cachedClipFrames_.erase(id);
    cachedEffectFrames_.erase(id);
    activeScrubGens_.erase(id);
    activePlaybackGens_.erase(id);
    const auto decoderIt = clipDecoders_.find(id);
    if (decoderIt != clipDecoders_.end()) {
        if (decoderIt->second) decoderIt->second->stop();
        clipDecoders_.erase(decoderIt);
    }
    refreshScrubPreview();
    emit selectedClipInfoChanged();
    return true;
}

bool AppController::setSelectedLayerShape(
    const QString& shapeType,
    double width,
    double height,
    double cornerRadius,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerShape(id, shapeType, width, height, cornerRadius, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

void AppController::addSelectedLayerEffect(const QString& type) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    timelineModel_.addLayerEffect(id, type);
}

bool AppController::removeSelectedLayerEffect(int effectId) {
    const int id = timelineModel_.selectedClipId();
    return id >= 0 && timelineModel_.removeLayerEffect(id, effectId);
}

bool AppController::setSelectedLayerEffectEnabled(int effectId, bool enabled) {
    const int id = timelineModel_.selectedClipId();
    return id >= 0 && timelineModel_.setLayerEffectEnabled(id, effectId, enabled);
}

bool AppController::moveSelectedLayerEffectOrder(int effectId, int delta) {
    const int id = timelineModel_.selectedClipId();
    return id >= 0 && timelineModel_.moveLayerEffectOrder(id, effectId, delta);
}

bool AppController::setSelectedLayerEffectParams(int effectId, double param1, double param2, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerEffectParams(id, effectId, param1, param2, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::toggleSelectedKeyframe(const QString& propName) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.toggleKeyframe(id, propName, timelineModel_.positionMs());
}

bool AppController::selectedHasKeyframeAt(const QString& propName) const {
    const int id = timelineModel_.selectedClipId();
    return id >= 0 && timelineModel_.hasKeyframeAt(id, propName, timelineModel_.positionMs());
}

bool AppController::selectedHasAnyKeyframe(const QString& propName) const {
    const int id = timelineModel_.selectedClipId();
    return id >= 0 && timelineModel_.hasAnyKeyframe(id, propName);
}

void AppController::jumpSelectedPrevKeyframe(const QString& propName) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    const qint64 target = timelineModel_.prevKeyframeMs(id, propName, timelineModel_.positionMs());
    if (target >= 0) seekToMs(target);
}

void AppController::jumpSelectedNextKeyframe(const QString& propName) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    const qint64 target = timelineModel_.nextKeyframeMs(id, propName, timelineModel_.positionMs());
    if (target >= 0) seekToMs(target);
}

QVariantMap AppController::selectedKeyframeEasing(const QString& propName) const {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return {};
    return timelineModel_.keyframeEasingAt(id, propName, timelineModel_.positionMs());
}

bool AppController::setSelectedKeyframeEasing(
    const QString& propName,
    double x1,
    double y1,
    double x2,
    double y2) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.setKeyframeEasing(
        id, propName, timelineModel_.positionMs(), x1, y1, x2, y2);
}

bool AppController::setSelectedKeyframeEasingSpec(
    const QString& propName,
    const QString& easeType,
    double x1,
    double y1,
    double x2,
    double y2,
    double p1,
    double p2,
    bool reversed) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.setKeyframeEasingSpec(
        id, propName, timelineModel_.positionMs(), easeType, x1, y1, x2, y2, p1, p2, reversed);
}

bool AppController::copyKeyframeEasing(const QString& propName) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    const QVariantMap easing = timelineModel_.keyframeEasingAt(id, propName, timelineModel_.positionMs());
    if (!easing.value(QStringLiteral("valid")).toBool()) return false;
    copiedEasing_ = easing;
    emit selectedClipInfoChanged();
    return true;
}

bool AppController::pasteKeyframeEasing(const QString& propName) {
    if (copiedEasing_.isEmpty()) return false;
    return setSelectedKeyframeEasingSpec(
        propName,
        copiedEasing_.value(QStringLiteral("type")).toString(),
        copiedEasing_.value(QStringLiteral("x1")).toDouble(),
        copiedEasing_.value(QStringLiteral("y1")).toDouble(),
        copiedEasing_.value(QStringLiteral("x2")).toDouble(),
        copiedEasing_.value(QStringLiteral("y2")).toDouble(),
        copiedEasing_.value(QStringLiteral("p1")).toDouble(),
        copiedEasing_.value(QStringLiteral("p2")).toDouble(),
        copiedEasing_.value(QStringLiteral("reversed")).toBool());
}

bool AppController::pasteKeyframeEasingToAll(const QString& propName) {
    if (copiedEasing_.isEmpty()) return false;
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.applyEasingToAllKeyframes(
        id,
        propName,
        copiedEasing_.value(QStringLiteral("type")).toString(),
        copiedEasing_.value(QStringLiteral("x1")).toDouble(),
        copiedEasing_.value(QStringLiteral("y1")).toDouble(),
        copiedEasing_.value(QStringLiteral("x2")).toDouble(),
        copiedEasing_.value(QStringLiteral("y2")).toDouble(),
        copiedEasing_.value(QStringLiteral("p1")).toDouble(),
        copiedEasing_.value(QStringLiteral("p2")).toDouble(),
        copiedEasing_.value(QStringLiteral("reversed")).toBool());
}

QVariantList AppController::evalEasingPreview(
    const QString& easeType,
    double x1,
    double y1,
    double x2,
    double y2,
    double p1,
    double p2,
    bool reversed,
    int samples) const {
    cernia::timeline::Keyframe kf;
    kf.easeType = easeType.isEmpty() ? QStringLiteral("bezier") : easeType;
    kf.easeX1 = x1;
    kf.easeY1 = y1;
    kf.easeX2 = x2;
    kf.easeY2 = y2;
    kf.easeParam1 = p1;
    kf.easeParam2 = p2;
    kf.easeReversed = reversed;
    const int count = std::max(1, samples);
    QVariantList out;
    out.reserve(count + 1);
    for (int i = 0; i <= count; ++i) {
        out.push_back(cernia::timeline::evalKeyframeEasing(static_cast<double>(i) / count, kf));
    }
    return out;
}

bool AppController::moveLayerKeyframeTime(int clipId, qint64 oldRelMs, qint64 newRelMs) {
    return timelineModel_.moveKeyframeTime(clipId, oldRelMs, newRelMs);
}

QVariantMap AppController::loadWorkspaceLayout() const {
    QSettings settings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    settings.beginGroup(QStringLiteral("workspaceLayout"));
    QVariantMap out;
    out.insert(QStringLiteral("hasSaved"), settings.value(QStringLiteral("hasSaved"), false).toBool());
    out.insert(QStringLiteral("windowX"),
        std::clamp(settings.value(QStringLiteral("windowX"), 100).toInt(), -100000, 100000));
    out.insert(QStringLiteral("windowY"),
        std::clamp(settings.value(QStringLiteral("windowY"), 100).toInt(), -100000, 100000));
    out.insert(QStringLiteral("windowWidth"),
        std::clamp(settings.value(QStringLiteral("windowWidth"), 1440).toInt(), 640, 7680));
    out.insert(QStringLiteral("windowHeight"),
        std::clamp(settings.value(QStringLiteral("windowHeight"), 900).toInt(), 480, 4320));
    out.insert(QStringLiteral("windowMaximized"),
        settings.value(QStringLiteral("windowMaximized"), false).toBool());
    out.insert(QStringLiteral("leftPanelWidth"),
        std::clamp(settings.value(QStringLiteral("leftPanelWidth"), 320).toInt(), 180, 640));
    out.insert(QStringLiteral("inspectorVisible"),
        settings.value(QStringLiteral("inspectorVisible"), true).toBool());
    out.insert(QStringLiteral("inspectorWidth"),
        std::clamp(settings.value(QStringLiteral("inspectorWidth"), 256).toInt(), 200, 640));
    out.insert(QStringLiteral("timelineExpanded"),
        settings.value(QStringLiteral("timelineExpanded"), true).toBool());
    out.insert(QStringLiteral("timelineMaximized"),
        settings.value(QStringLiteral("timelineMaximized"), false).toBool());
    out.insert(QStringLiteral("timelineHeight"),
        std::clamp(settings.value(QStringLiteral("timelineHeight"), 236).toInt(), 100, 1000));
    out.insert(QStringLiteral("leftTabIndex"),
        std::clamp(settings.value(QStringLiteral("leftTabIndex"), 0).toInt(), 0, 7));
    settings.endGroup();
    return out;
}

void AppController::saveWorkspaceLayout(const QVariantMap& layout) {
    QSettings settings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    settings.beginGroup(QStringLiteral("workspaceLayout"));
    settings.setValue(QStringLiteral("hasSaved"), true);
    settings.setValue(QStringLiteral("windowX"),
        std::clamp(layout.value(QStringLiteral("windowX"), 100).toInt(), -100000, 100000));
    settings.setValue(QStringLiteral("windowY"),
        std::clamp(layout.value(QStringLiteral("windowY"), 100).toInt(), -100000, 100000));
    settings.setValue(QStringLiteral("windowWidth"),
        std::clamp(layout.value(QStringLiteral("windowWidth"), 1440).toInt(), 640, 7680));
    settings.setValue(QStringLiteral("windowHeight"),
        std::clamp(layout.value(QStringLiteral("windowHeight"), 900).toInt(), 480, 4320));
    settings.setValue(QStringLiteral("windowMaximized"),
        layout.value(QStringLiteral("windowMaximized"), false).toBool());
    settings.setValue(QStringLiteral("leftPanelWidth"),
        std::clamp(layout.value(QStringLiteral("leftPanelWidth"), 320).toInt(), 180, 640));
    settings.setValue(QStringLiteral("inspectorVisible"),
        layout.value(QStringLiteral("inspectorVisible"), true).toBool());
    settings.setValue(QStringLiteral("inspectorWidth"),
        std::clamp(layout.value(QStringLiteral("inspectorWidth"), 256).toInt(), 200, 640));
    settings.setValue(QStringLiteral("timelineExpanded"),
        layout.value(QStringLiteral("timelineExpanded"), true).toBool());
    settings.setValue(QStringLiteral("timelineMaximized"),
        layout.value(QStringLiteral("timelineMaximized"), false).toBool());
    settings.setValue(QStringLiteral("timelineHeight"),
        std::clamp(layout.value(QStringLiteral("timelineHeight"), 236).toInt(), 100, 1000));
    settings.setValue(QStringLiteral("leftTabIndex"),
        std::clamp(layout.value(QStringLiteral("leftTabIndex"), 0).toInt(), 0, 7));
    settings.endGroup();
    settings.sync();
}

bool AppController::flipLayer(int clipId, bool horizontal) {
    return timelineModel_.flipLayer(clipId, horizontal);
}

bool AppController::fillLayerToCanvas(int clipId, bool stretch) {
    return timelineModel_.fillLayerToCanvas(clipId, sequenceWidth_, sequenceHeight_, stretch);
}

void AppController::removeAudioTrack(int trackIndex) {
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.removeAudioTrack(trackIndex);
}

void AppController::toggleAudioTrackMuted(int trackIndex) {
    timelineModel_.toggleAudioTrackMuted(trackIndex);
}

void AppController::moveTimelineClip(int clipId, int targetTrackIndex, qint64 targetStartMs) {
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.moveClip(clipId, targetTrackIndex, targetStartMs);
}

void AppController::trimTimelineClipLeft(int clipId, qint64 newStartMs) {
    setActivePane(QStringLiteral("timeline"));
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    timelineModel_.trimClipLeft(clipId, newStartMs, frameMs);
}

void AppController::trimTimelineClipRight(int clipId, qint64 newEndMs) {
    setActivePane(QStringLiteral("timeline"));
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    timelineModel_.trimClipRight(clipId, newEndMs, frameMs);
}

void AppController::splitAtPlayhead() {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    timelineModel_.splitClipAt(timelineModel_.positionMs(), frameMs);
}

void AppController::splitClipByIdAt(int clipId, qint64 posMs) {
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.splitClipByIdAt(clipId, posMs, frameMs);
}

void AppController::setSelectedClipTransform(
    double scale,
    double offsetX,
    double offsetY,
    double opacity,
    double volume,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    audioMixer_.setClipVolume(id, static_cast<float>(volume));
    timelineModel_.updateClipProperties(id, scale, offsetX, offsetY, opacity, volume, recordUndo);
}

void AppController::setSelectedClipFadePcts(double fadeInPct, double fadeOutPct, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return;
    const auto* c = timelineModel_.clipById(id);
    if (!c) return;
    timelineModel_.updateClipFades(
        id,
        std::llround(std::clamp(fadeInPct, 0.0, 1.0) * c->durationMs),
        std::llround(std::clamp(fadeOutPct, 0.0, 1.0) * c->durationMs),
        recordUndo);
}

bool AppController::crossDissolveSelectedWithPrevious(qint64 overlapMs) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.applyCrossDissolveWithPrevious(id, overlapMs);
}

void AppController::resetSelectedClipProp(const QString& propName) {
    const auto* c = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!c) return;
    double sc = c->scale, ox = c->offsetX, oy = c->offsetY, op = c->opacity, vol = c->volume;
    if (propName == QStringLiteral("scale")) sc = 1.0;
    else if (propName == QStringLiteral("offsetX")) ox = 0.0;
    else if (propName == QStringLiteral("offsetY")) oy = 0.0;
    else if (propName == QStringLiteral("opacity")) op = 1.0;
    else if (propName == QStringLiteral("volume")) vol = 1.0;
    setSelectedClipTransform(sc, ox, oy, op, vol, true);
}

void AppController::resetSelectedClipTransform() {
    const auto* c = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!c) return;
    setSelectedClipTransform(1.0, 0.0, 0.0, 1.0, c->volume, true);
}

void AppController::addTimelineTrack() {
    timelineModel_.addTrack();
}

void AppController::removeTimelineTrack(int trackIndex) {
    timelineModel_.removeTrack(trackIndex);
}

void AppController::removeSelectedClip() {
    const int id = timelineModel_.selectedClipId();
    if (id >= 0) timelineModel_.removeClipById(id);
}

void AppController::clearTimeline() {
    pauseInternal(false);
    timelineModel_.clear();
    cachedTextFrames_.clear();
    cachedEffectFrames_.clear();
    sequenceFpsAutoSet_ = false;
    clearPreview();
}

void AppController::seekToMs(qint64 posMs) {
    if (previewMode_ == QStringLiteral("program")) {
        if (timelineModel_.count() == 0) return;
        timelineModel_.setPositionMs(posMs);
    } else {
        if (selectedDurationMs_ <= 0) return;
        sourcePositionMs_ = std::clamp<qint64>(posMs, 0, selectedDurationMs_);
        emit playbackChanged();
    }

    if (isPlaying_) {
        pauseInternal(true);
    } else {
        refreshScrubPreview();
    }
}

void AppController::jumpToStart() {
    seekToMs(0);
}

void AppController::jumpToEnd() {
    seekToMs(activeDurationMs());
}

void AppController::jumpToPrevClipEdge() {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    seekToMs(timelineModel_.nextClipEdgeMs(timelineModel_.positionMs(), -1));
}

void AppController::jumpToNextClipEdge() {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    seekToMs(timelineModel_.nextClipEdgeMs(timelineModel_.positionMs(), 1));
}

void AppController::togglePlayPause() {
    if (!canPlay()) return;
    if (isPlaying_) {
        pauseInternal(false);
        return;
    }
    startForwardPlayback(1.0);
}

void AppController::stopPlayback() {
    jumpToStart();
}

void AppController::shuttleReverse() {
    if (!canPlay()) return;
    audioMixer_.pause();
    audioOutput_.stopAndFlush();
    for (auto& entry : clipDecoders_) {
        if (entry.second) entry.second->pausePlayback();
    }
    usingAudioClock_ = false;

    playbackRate_ = (playbackRate_ < 0.0) ? -2.0 : -1.0;
    isPlaying_ = true;
    timelineModel_.setPlaying(previewMode_ == QStringLiteral("program"));
    playStartClock_ = std::chrono::steady_clock::now();
    playStartPosMs_ = positionMs();
    playbackTimer_.start();
    emit playbackChanged();
}

void AppController::shuttlePause() {
    pauseInternal(false);
}

void AppController::shuttleForward() {
    if (!canPlay()) return;
    const double nextRate = (isPlaying_ && playbackRate_ >= 1.0) ? 2.0 : 1.0;
    startForwardPlayback(nextRate);
}

void AppController::stepFrames(int deltaFrames) {
    if (!canPlay() || deltaFrames == 0) return;
    const double fps = normalizeSequenceFps(previewMode_ == QStringLiteral("program") ? sequenceFps_ : selectedFps_);
    const qint64 stepMs = std::max<qint64>(1, static_cast<qint64>(std::llround((1000.0 / fps) * static_cast<double>(deltaFrames))));
    seekToMs(positionMs() + stepMs);
}

void AppController::toggleMuteActive() {
    if (previewMode_ == QStringLiteral("program")) {
        const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
        if (clip && clip->isAudio) {
            timelineModel_.toggleAudioTrackMuted(clip->trackIndex);
            return;
        }
        if (clip && clip->linkGroupId > 0) {
            for (const auto& other : timelineModel_.allClips()) {
                if (other.isAudio && other.linkGroupId == clip->linkGroupId) {
                    timelineModel_.toggleAudioTrackMuted(other.trackIndex);
                    return;
                }
            }
        }
        const int trackIdx = clip ? clip->trackIndex : 0;
        timelineModel_.toggleTrackMuted(trackIdx);
    } else {
        auto flags = timelineModel_.liveTrackFlags();
        const bool next = !flags->masterMuted.load(std::memory_order_acquire);
        flags->masterMuted.store(next, std::memory_order_release);
    }
}

void AppController::startForwardPlayback(double rate, qint64 explicitStartMs) {
    if (explicitStartMs < 0 && positionMs() >= activeDurationMs()) {
        if (previewMode_ == QStringLiteral("program")) timelineModel_.setPositionMs(0);
        else sourcePositionMs_ = 0;
    }

    const qint64 startMs = explicitStartMs >= 0 ? explicitStartMs : positionMs();
    const qint64 endMs = activeDurationMs();
    if (endMs <= startMs) {
        pauseInternal(false);
        return;
    }

    audioMixer_.pause();
    audioOutput_.stopAndFlush();
    usingAudioClock_ = false;
    activePlaybackGens_.clear();
    activeScrubGens_.clear();
    if (previewMode_ != QStringLiteral("program") ||
        timelineModel_.clipStackAtPosition(startMs).empty()) {
        cachedClipFrames_.clear();
    }

    cernia::media::MixerJob mixJob;
    mixJob.startMs = startMs;
    mixJob.endMs = endMs;

    if (previewMode_ == QStringLiteral("program")) {
        const auto& allClips = timelineModel_.allClips();
        for (const auto& c : allClips) {
            if (c.isAudio || c.isText || c.isShape) continue;
            if (c.missing || c.sourcePath.isEmpty()) continue;
            const qint64 clipEnd = c.startMs + c.durationMs;
            if (clipEnd <= startMs) continue;
            if (isStaticImagePath(c.sourcePath)) {
                const QImage img = QImage(c.sourcePath).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
                if (img.isNull()) {
                    cachedClipFrames_.erase(c.id);
                } else {
                    cachedClipFrames_[c.id] = CachedTrackFrame{img, sharedFrameId_->fetch_add(1)};
                }
                continue;
            }
            const QByteArray u8 = c.sourcePath.toUtf8();
            const std::string pathUtf8(u8.constData(), static_cast<size_t>(u8.size()));
            std::vector<cernia::media::DecoderSegment> vSegs;
            if (c.startMs > startMs) {
                vSegs.push_back(cernia::media::DecoderSegment{startMs, c.startMs, std::string(), 0});
            }
            const qint64 segStart = std::max(startMs, c.startMs);
            const qint64 srcIn = c.inMs + std::llround((segStart - c.startMs) * c.speed);
            vSegs.push_back(cernia::media::DecoderSegment{segStart, clipEnd, pathUtf8, srcIn, c.speed});
            if (clipEnd < endMs) {
                vSegs.push_back(cernia::media::DecoderSegment{clipEnd, endMs, std::string(), 0});
            }
            activePlaybackGens_[c.id] = ensureClipDecoder(c.id).startPlayback(std::move(vSegs), startMs);
        }
        mixJob.useAudioTracks = true;
        const int aCount = timelineModel_.audioTrackCount();
        mixJob.clipsByTrack.assign(static_cast<size_t>(aCount), {});
        for (const auto& c : allClips) {
            if (!c.isAudio || c.layerMuted) continue;
            if (c.missing || c.sourcePath.isEmpty()) continue;
            if (c.trackIndex < 0 || c.trackIndex >= aCount || timelineModel_.isAudioTrackMuted(c.trackIndex)) continue;
            const qint64 clipEnd = c.startMs + c.durationMs;
            if (clipEnd <= startMs) continue;
            const qint64 segStart = std::max(startMs, c.startMs);
            const qint64 srcIn = c.inMs + std::llround((segStart - c.startMs) * c.speed);
            const QByteArray u8 = c.sourcePath.toUtf8();
            const std::string pathUtf8(u8.constData(), static_cast<size_t>(u8.size()));
            audioMixer_.setClipVolume(c.id, static_cast<float>(c.volume));
            mixJob.clipsByTrack[static_cast<size_t>(c.trackIndex)].push_back(cernia::media::MixerAudioClip{
                c.id, c.trackIndex, segStart, clipEnd, srcIn, pathUtf8, static_cast<float>(c.volume),
                c.startMs, c.durationMs, c.fadeInMs, c.fadeOutMs, c.speed
            });
        }
    } else if (selectedBinIndex_ >= 0 && selectedBinIndex_ < static_cast<int>(mediaBin_.size())) {
        const MediaBinEntry& e = mediaBin_[static_cast<size_t>(selectedBinIndex_)];
        const QByteArray u8 = e.filePath.toUtf8();
        const std::string pathUtf8(u8.constData(), static_cast<size_t>(u8.size()));
        activePlaybackGens_[0] = ensureClipDecoder(0).startPlayback(
            {cernia::media::DecoderSegment{startMs, e.durationMs, pathUtf8, startMs}},
            startMs);
        mixJob.clipsByTrack.resize(1);
        mixJob.clipsByTrack[0].push_back(cernia::media::MixerAudioClip{
            -100, 0, startMs, e.durationMs, startMs, pathUtf8, 1.0f
        });
    }

    if (std::abs(rate - 1.0) < 0.01 && audioOutput_.start()) {
        audioMixer_.startPlayback(std::move(mixJob));
        usingAudioClock_ = true;
    }

    isPlaying_ = true;
    playbackRate_ = rate;
    timelineModel_.setPlaying(previewMode_ == QStringLiteral("program"));
    playStartClock_ = std::chrono::steady_clock::now();
    playStartPosMs_ = startMs;
    setPreviewError({});
    playbackTimer_.start();
    emit playbackChanged();
}

void AppController::resyncLivePlayback() {
    if (!isPlaying_ || previewMode_ != QStringLiteral("program")) return;
    const qint64 curMs = std::min<qint64>(timelineModel_.totalDurationMs(), timelineModel_.positionMs());
    if (curMs >= timelineModel_.totalDurationMs()) {
        pauseInternal(false);
        return;
    }
    startForwardPlayback(playbackRate_ > 0.0 ? playbackRate_ : 1.0, curMs);
    pushProgramLayersToPreview();
}

void AppController::pauseInternal(bool refreshFrame) {
    const bool wasPlaying = isPlaying_;
    playbackTimer_.stop();
    isPlaying_ = false;
    playbackRate_ = 0.0;
    usingAudioClock_ = false;
    timelineModel_.setPlaying(false);
    audioMixer_.pause();
    audioOutput_.stopAndFlush();
    if (wasPlaying) {
        for (auto& entry : clipDecoders_) {
            if (entry.second) entry.second->pausePlayback();
        }
        emit playbackChanged();
    }
    if (refreshFrame) {
        refreshScrubPreview();
    }
}

void AppController::onPlaybackTick() {
    if (!isPlaying_) {
        playbackTimer_.stop();
        return;
    }

    const qint64 dur = activeDurationMs();
    if (playbackRate_ < 0.0) {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - playStartClock_).count();
        const qint64 targetPos = std::max<qint64>(0, playStartPosMs_ + static_cast<qint64>(elapsedMs * playbackRate_));
        if (previewMode_ == QStringLiteral("program")) timelineModel_.setPositionMs(targetPos);
        else {
            sourcePositionMs_ = targetPos;
            emit playbackChanged();
        }
        refreshScrubPreview();
        if (targetPos <= 0) pauseInternal(false);
        return;
    }

    qint64 targetPos = playStartPosMs_;
    if (usingAudioClock_ && audioOutput_.isDeviceActive()) {
        targetPos = playStartPosMs_ + audioOutput_.playedMs();
    } else {
        usingAudioClock_ = false;
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - playStartClock_).count();
        targetPos = playStartPosMs_ + static_cast<qint64>(elapsedMs * playbackRate_);
    }
    targetPos = std::min<qint64>(dur, targetPos);

    if (previewMode_ == QStringLiteral("program")) timelineModel_.setPositionMs(targetPos);
    else {
        sourcePositionMs_ = targetPos;
        emit playbackChanged();
    }

    if (previewMode_ == QStringLiteral("program")) {
        bool anyChange = false;
        bool allEof = true;
        bool anyActiveDecoder = false;
        for (auto& entry : clipDecoders_) {
            const int clipId = entry.first;
            auto& dec = entry.second;
            if (!dec) continue;
            const auto genIt = activePlaybackGens_.find(clipId);
            const uint64_t pGen = genIt != activePlaybackGens_.end() ? genIt->second : 0;
            if (pGen == 0) continue;
            anyActiveDecoder = true;

            cernia::media::DecodedFrame f;
            bool eof = false;
            if (dec->popDuePlaybackFrame(pGen, targetPos, f, eof)) {
                if (f.frameId == 0) {
                    cachedClipFrames_[clipId] = CachedTrackFrame{};
                } else {
                    cachedClipFrames_[clipId] = CachedTrackFrame{wrapFrameZeroCopy(f), f.frameId};
                }
                anyChange = true;
            }
            if (!eof) allEof = false;
        }
        std::vector<int> stackClipIds;
        const auto stack = timelineModel_.clipStackAtPosition(targetPos);
        stackClipIds.reserve(stack.size());
        bool anyFadeActive = false;
        for (const auto& entry : stack) {
            stackClipIds.push_back(entry.clipId);
            const auto* clip = timelineModel_.clipById(entry.clipId);
            if (clip && (clip->fadeInMs > 0 || clip->fadeOutMs > 0 || clip->hasKeyframes())) {
                anyFadeActive = true;
            }
        }
        const bool stackChanged = stackClipIds != lastProgramClipIds_;
        lastProgramClipIds_ = std::move(stackClipIds);
        if (anyChange || stackChanged || anyFadeActive) {
            pushProgramLayersToPreview();
        }
        if ((anyActiveDecoder && allEof) || targetPos >= dur) {
            pauseInternal(false);
        }
    } else {
        bool eof = false;
        cernia::media::DecodedFrame f;
        const auto decIt = clipDecoders_.find(0);
        const auto genIt = activePlaybackGens_.find(0);
        if (decIt != clipDecoders_.end() && decIt->second && genIt != activePlaybackGens_.end() &&
            decIt->second->popDuePlaybackFrame(genIt->second, targetPos, f, eof)) {
            if (previewItem_) {
                if (f.frameId == 0) previewItem_->clearFrame();
                else {
                    PreviewLayer layer;
                    layer.image = wrapFrameZeroCopy(f);
                    layer.frameId = f.frameId;
                    previewItem_->setLayers({std::move(layer)});
                }
            }
        }
        if (eof || targetPos >= dur) pauseInternal(false);
    }
}

void AppController::attachPreviewItem(QObject* item) {
    previewItem_ = qobject_cast<VideoPreviewItem*>(item);
    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);
    refreshScrubPreview();
}

void AppController::setPreviewError(const QString& text) {
    if (previewErrorText_ == text) return;
    previewErrorText_ = text;
    emit previewStatusChanged();
}

void AppController::pushProgramLayersToPreview() {
    if (!previewItem_) return;
    const auto stack = timelineModel_.clipStackAtPosition(timelineModel_.positionMs());
    if (stack.empty()) {
        previewItem_->clearFrame();
        return;
    }

    bool needsCpuBlend = false;
    for (const auto& entry : stack) {
        if (entry.blendMode != QStringLiteral("normal")) {
            needsCpuBlend = true;
            break;
        }
    }

    std::vector<PreviewLayer> layers;
    layers.reserve(stack.size());
    std::vector<cernia::exporter::CompositeLayer> blendLayers;
    if (needsCpuBlend) blendLayers.reserve(stack.size());

    for (const auto& entry : stack) {
        PreviewLayer layer;
        layer.trackIndex = entry.trackIndex;
        layer.layerId = entry.clipId;
        layer.scale = entry.scale;
        layer.scaleY = entry.scaleY;
        layer.offsetX = entry.offsetX;
        layer.offsetY = entry.offsetY;
        layer.opacity = entry.opacity;
        layer.rotationDeg = entry.rotationDeg;
        layer.pivotX = entry.pivotX;
        layer.pivotY = entry.pivotY;
        layer.offsetZ = entry.offsetZ;
        layer.skewX = entry.skewX;
        layer.skewY = entry.skewY;
        layer.flipH = entry.flipH;
        layer.flipV = entry.flipV;
        const auto* clip = timelineModel_.clipById(entry.clipId);
        if (!clip) continue;
        const TimelineClip eval = evaluateClipAt(*clip, timelineModel_.positionMs());
        if (entry.isText || entry.isShape) {
            const auto& cached = ensureVectorFrame(eval);
            if (cached.image.isNull() || cached.frameId == 0) continue;
            layer.image = cached.image;
            layer.frameId = cached.frameId;
            layer.useNativeSize = true;
            layer.centerShiftX = cached.centerShiftX;
            layer.centerShiftY = cached.centerShiftY;
            if (eval.hasActiveEffects()) {
                CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                if (fx.srcFrameId != layer.frameId || fx.effects != eval.effects) {
                    fx.srcFrameId = layer.frameId;
                    fx.effects = eval.effects;
                    fx.image = cernia::media::applyLayerEffects(layer.image, eval.effects, !layer.useNativeSize);
                    fx.outFrameId = sharedFrameId_->fetch_add(1);
                }
                layer.image = fx.image;
                layer.frameId = fx.outFrameId;
            }
        } else {
            const auto it = cachedClipFrames_.find(entry.clipId);
            if (it == cachedClipFrames_.end()) continue;
            const CachedTrackFrame& cached = it->second;
            if (cached.image.isNull() || cached.frameId == 0) continue;
            layer.image = cached.image;
            layer.frameId = cached.frameId;
            const auto style = makeRasterStyleSpec(eval);
            const bool needStyle = cernia::media::hasActiveRasterStyle(style);
            const bool needFx = eval.hasActiveEffects();
            if (needStyle || needFx) {
                CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                if (fx.srcFrameId != layer.frameId || !(fx.style == style) || fx.effects != eval.effects) {
                    fx.srcFrameId = layer.frameId;
                    fx.style = style;
                    fx.effects = eval.effects;
                    QImage img = layer.image;
                    fx.styleScaleFactor = 1.0;
                    if (needStyle) {
                        auto styled = cernia::media::applyRasterLayerStyle(img, style);
                        img = std::move(styled.image);
                        fx.styleScaleFactor = styled.scaleFactor;
                    }
                    if (needFx) {
                        img = cernia::media::applyLayerEffects(img, eval.effects, !layer.useNativeSize);
                    }
                    fx.image = std::move(img);
                    fx.outFrameId = sharedFrameId_->fetch_add(1);
                }
                layer.image = fx.image;
                layer.frameId = fx.outFrameId;
                layer.scale *= fx.styleScaleFactor;
                layer.scaleY *= fx.styleScaleFactor;
            }
        }

        if (needsCpuBlend) {
            cernia::exporter::CompositeLayer composite;
            composite.trackIndex = layer.trackIndex;
            composite.image = layer.image;
            composite.scale = layer.scale;
            composite.offsetX = layer.offsetX;
            composite.offsetY = layer.offsetY;
            composite.opacity = layer.opacity;
            composite.layerOrder = entry.layerOrder;
            composite.scaleY = layer.scaleY;
            composite.rotationDeg = layer.rotationDeg;
            composite.pivotX = layer.pivotX;
            composite.pivotY = layer.pivotY;
            composite.offsetZ = layer.offsetZ;
            composite.skewX = layer.skewX;
            composite.skewY = layer.skewY;
            composite.flipH = layer.flipH;
            composite.flipV = layer.flipV;
            composite.useNativeSize = layer.useNativeSize;
            composite.centerShiftX = layer.centerShiftX;
            composite.centerShiftY = layer.centerShiftY;
            composite.blendMode = entry.blendMode;
            blendLayers.push_back(std::move(composite));
        }
        layers.push_back(std::move(layer));
    }

    if (needsCpuBlend) {
        const int seqWidth = std::max(1, sequenceWidth_);
        const int seqHeight = std::max(1, sequenceHeight_);
        const double fit = std::min({ 1.0, 1280.0 / seqWidth, 720.0 / seqHeight });
        int previewW = std::max(16, static_cast<int>(std::lround(seqWidth * fit)));
        int previewH = std::max(16, static_cast<int>(std::lround(seqHeight * fit)));
        previewW -= previewW % 2;
        previewH -= previewH % 2;
        if (!previewBlendCompositor_ ||
            previewBlendSeqWidth_ != seqWidth ||
            previewBlendSeqHeight_ != seqHeight ||
            previewBlendBackground_ != sequenceBackground_ ||
            previewBlendCompositor_->width() != previewW ||
            previewBlendCompositor_->height() != previewH) {
            previewBlendCompositor_ = std::make_unique<cernia::exporter::ExportCompositor>(
                previewW, previewH, seqWidth, seqHeight, sequenceBackground_);
            previewBlendSeqWidth_ = seqWidth;
            previewBlendSeqHeight_ = seqHeight;
            previewBlendBackground_ = sequenceBackground_;
        }
        const QImage& blended = previewBlendCompositor_->composeFrame(blendLayers);
        PreviewLayer compositePreview;
        compositePreview.layerId = -999;
        compositePreview.frameId = sharedFrameId_->fetch_add(1);
        compositePreview.image = blended.copy();
        compositePreview.useNativeSize = false;
        previewItem_->setLayers({ std::move(compositePreview) });
        return;
    }

    if (!layers.empty()) {
        previewItem_->setLayers(std::move(layers));
    }
}

void AppController::refreshScrubPreview() {
    if (previewMode_ == QStringLiteral("program")) {
        if (timelineModel_.count() == 0) {
            clearPreview();
            return;
        }
        const auto stack = timelineModel_.clipStackAtPosition(timelineModel_.positionMs());
        if (stack.empty()) {
            clearPreview();
            return;
        }
        std::vector<int> activeIds;
        activeIds.reserve(stack.size());
        for (const auto& entry : stack) {
            const int clipId = entry.clipId;
            activeIds.push_back(clipId);
            if (entry.isText || entry.isShape) {
                activeScrubGens_.erase(clipId);
                cachedClipFrames_.erase(clipId);
                continue;
            }
            if (isStaticImagePath(entry.sourcePath)) {
                activeScrubGens_.erase(clipId);
                const QImage img = QImage(entry.sourcePath).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
                if (img.isNull()) {
                    cachedClipFrames_.erase(clipId);
                } else {
                    cachedClipFrames_[clipId] = CachedTrackFrame{img, sharedFrameId_->fetch_add(1)};
                }
                continue;
            }
            const auto* clip = timelineModel_.clipById(clipId);
            const qint64 clipDur = clip ? clip->outMs : entry.localPtsMs + 1;
            const qint64 safeMs = safeSeekMs(entry.localPtsMs, clipDur, sequenceFps_);
            const QByteArray utf8 = entry.sourcePath.toUtf8();
            activeScrubGens_[clipId] = ensureClipDecoder(clipId).requestScrubFrame(
                std::string(utf8.constData(), static_cast<size_t>(utf8.size())), safeMs);
        }
        for (auto it = cachedClipFrames_.begin(); it != cachedClipFrames_.end();) {
            if (std::find(activeIds.begin(), activeIds.end(), it->first) == activeIds.end()) {
                it = cachedClipFrames_.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = activeScrubGens_.begin(); it != activeScrubGens_.end();) {
            if (std::find(activeIds.begin(), activeIds.end(), it->first) == activeIds.end()) {
                it = activeScrubGens_.erase(it);
            } else {
                ++it;
            }
        }
        pushProgramLayersToPreview();
        return;
    }

    if (selectedBinIndex_ >= 0 && selectedBinIndex_ < static_cast<int>(mediaBin_.size())) {
        const MediaBinEntry& e = mediaBin_[static_cast<size_t>(selectedBinIndex_)];
        if (e.missing) {
            clearPreview(QStringLiteral("Missing media file"));
            return;
        }
        if (e.hasVideo) {
            const qint64 safeMs = safeSeekMs(sourcePositionMs_, e.durationMs, e.fps);
            const QByteArray utf8 = e.filePath.toUtf8();
            activeScrubGens_[0] = ensureClipDecoder(0).requestScrubFrame(
                std::string(utf8.constData(), static_cast<size_t>(utf8.size())), safeMs);
            return;
        }
    }
    clearPreview();
}

void AppController::clearPreview(const QString& errorText) {
    activeScrubGens_.clear();
    cachedClipFrames_.clear();
    for (auto& entry : clipDecoders_) {
        if (entry.second) entry.second->clear();
    }
    if (previewItem_) previewItem_->clearFrame();
    setPreviewError(errorText);
}

void AppController::reprobeHardware() {
    const auto enc = cernia::media::detectVideoEncoder();
    encoderBackend_ = QString::fromStdString(enc.activeBackend);
    nvencReady_ = enc.nvencAvailable;
    encoderDetail_ = QString::fromStdString(enc.detailMessage);
    emit hardwareChanged();
}

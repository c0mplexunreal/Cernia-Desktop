#include "app/AppController.h"

#include "media/EncoderDetector.h"
#include "media/MediaProbe.h"
#include "render/FilmstripImageProvider.h"
#include "render/GpuEffectEngine.h"
#include "render/ThumbnailImageProvider.h"
#include "render/VideoPreviewItem.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImage>
#include <QMetaObject>
#include <QSettings>
#include <QUuid>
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

QString normalizePreviewQuality(const QString& quality) {
    if (quality == QStringLiteral("half")) return QStringLiteral("half");
    if (quality == QStringLiteral("quarter")) return QStringLiteral("quarter");
    if (quality == QStringLiteral("eighth")) return QStringLiteral("eighth");
    return QStringLiteral("full");
}

int maxPreviewEdgeForQuality(const QString& quality) {
    if (quality == QStringLiteral("half")) return 960;
    if (quality == QStringLiteral("quarter")) return 480;
    if (quality == QStringLiteral("eighth")) return 240;
    return 1920;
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

    {
        QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
        hwDecodeEnabled_ = prefs.value(QStringLiteral("preferences/hwDecodeEnabled"), true).toBool();
        gpuEffectsEnabled_ = prefs.value(QStringLiteral("preferences/gpuEffectsEnabled"), true).toBool();
        autoSaveEnabled_ = prefs.value(QStringLiteral("preferences/autoSaveEnabled"), true).toBool();
        autoSaveIntervalSec_ = std::clamp(prefs.value(QStringLiteral("preferences/autoSaveIntervalSec"), 5).toInt(), 5, 120);
        autoCheckUpdates_ = prefs.value(QStringLiteral("preferences/autoCheckUpdates"), true).toBool();
        hardwareCheckDone_ = prefs.value(QStringLiteral("onboarding/hardwareCheckDone"), false).toBool();
        themePreset_ = prefs.value(QStringLiteral("theme/preset"), QStringLiteral("obsidian")).toString();
        themeCustomCanvas_ = prefs.value(QStringLiteral("theme/canvas")).toString();
        themeCustomSurface_ = prefs.value(QStringLiteral("theme/surface")).toString();
        themeCustomAccent_ = prefs.value(QStringLiteral("theme/accent")).toString();
        themeCustomText_ = prefs.value(QStringLiteral("theme/text")).toString();
        const QString savedHubWp = prefs.value(QStringLiteral("theme/hubWallpaper")).toString();
        hubWallpaperPath_ = (!savedHubWp.isEmpty() && QFileInfo::exists(savedHubWp)) ? savedHubWp : QString();
        const QString savedEdWp = prefs.value(QStringLiteral("theme/editorWallpaper")).toString();
        editorWallpaperPath_ = (!savedEdWp.isEmpty() && QFileInfo::exists(savedEdWp)) ? savedEdWp : QString();
        wallpaperOpacity_ = std::clamp(prefs.value(QStringLiteral("theme/wallpaperOpacity"), 0.24).toDouble(), 0.05, 0.65);
        wallpaperBlur_ = std::clamp(prefs.value(QStringLiteral("theme/wallpaperBlur"), 6.0).toDouble(), 0.0, 32.0);
        wallpaperDim_ = std::clamp(prefs.value(QStringLiteral("theme/wallpaperDim"), 0.55).toDouble(), 0.15, 0.88);
        cernia::media::setD3D11VaEnabled(hwDecodeEnabled_);
        cernia::render::setGpuEffectsEnabled(gpuEffectsEnabled_);
    }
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
    autoSaveTimer_.setInterval(autoSaveIntervalSec_ * 1000);
    connect(&autoSaveTimer_, &QTimer::timeout, this, [this]() {
        if (autoSaveEnabled_ && appMode_ == QStringLiteral("editor") && isDirty_ && !loadingProject_) {
            writeAutosaveBackup();
        }
    });

    ramPreviewTimer_.setInterval(8);
    connect(&ramPreviewTimer_, &QTimer::timeout, this, [this]() {
        if (!ramPreviewRunning_ || ramPreviewDoneFrames_ >= ramPreviewTotalFrames_ || previewMode_ != QStringLiteral("program")) {
            ramPreviewTimer_.stop();
            if (ramPreviewRunning_) {
                ramPreviewRunning_ = false;
                ramPreviewProgress_ = ramPreviewTotalFrames_ > 0 ? 100 : 0;
                emit ramPreviewChanged();
            }
            return;
        }
        const double fMs = std::max(8.0, frameDurationMs());
        const qint64 tMs = std::min<qint64>(timelineModel_.totalDurationMs(), ramPreviewStartMs_ + static_cast<qint64>(std::llround(ramPreviewDoneFrames_ * fMs)));
        const qint64 frameKey = static_cast<qint64>(std::llround(static_cast<double>(tMs) / fMs));
        const auto stack = timelineModel_.clipStackAtPosition(tMs);
        if (!stack.empty()) {
            std::optional<TimelineClip> activeCam;
            if (const auto camClip = timelineModel_.activeCameraAtPosition(tMs)) activeCam = evaluateClipAt(*camClip, tMs);
            std::vector<cernia::exporter::CompositeLayer> cLayers;
            for (const auto& entry : stack) {
                const auto* clip = timelineModel_.clipById(entry.clipId);
                if (!clip) continue;
                const TimelineClip eval = evaluateClipAt(*clip, tMs);
                TimelineClip world = resolveLayerWorldTransform(timelineModel_.allClips(), eval, tMs);
                if (activeCam) applyCameraTransform(world, *activeCam);
                QImage img;
                bool useNative = false;
                double cxShift = 0.0;
                double cyShift = 0.0;
                if (entry.isText || entry.isShape) {
                    const auto& cached = ensureVectorFrame(eval);
                    img = cached.image;
                    useNative = true;
                    cxShift = cached.centerShiftX;
                    cyShift = cached.centerShiftY;
                } else {
                    const auto it = cachedClipFrames_.find(entry.clipId);
                    if (it != cachedClipFrames_.end()) img = it->second.image;
                }
                if (img.isNull()) continue;
                if (!fxBypass_ && eval.hasActiveEffects()) {
                    const double fxTimeSec = cernia::media::hasTimeDrivenEffects(eval.effects)
                        ? std::max(0.0, static_cast<double>(tMs - clip->startMs) / 1000.0)
                        : 0.0;
                    img = cernia::media::applyLayerEffectsScaled(img, eval.effects, std::max(0.25, previewScale()), fxTimeSec);
                }
                cernia::exporter::CompositeLayer cl;
                cl.trackIndex = entry.trackIndex;
                cl.layerOrder = entry.layerOrder;
                cl.image = img;
                cl.scale = world.scale;
                cl.scaleY = world.scaleY;
                cl.offsetX = world.offsetX;
                cl.offsetY = world.offsetY;
                cl.rotationDeg = world.rotationDeg;
                cl.pivotX = world.pivotX;
                cl.pivotY = world.pivotY;
                cl.offsetZ = world.offsetZ;
                cl.skewX = world.skewX;
                cl.skewY = world.skewY;
                cl.flipH = world.flipH;
                cl.flipV = world.flipV;
                cl.opacity = entry.opacity;
                cl.useNativeSize = useNative;
                cl.centerShiftX = cxShift;
                cl.centerShiftY = cyShift;
                cl.blendMode = entry.blendMode;
                cl.maskMode = eval.maskMode;
                cl.groupId = eval.groupId;
                cl.groupMask = eval.groupMask;
                cLayers.push_back(std::move(cl));
            }
            if (!cLayers.empty()) {
                const int seqW = std::max(1, sequenceWidth_);
                const int seqH = std::max(1, sequenceHeight_);
                const double pScale = std::max(0.125, previewScale());
                int outW = std::max(160, static_cast<int>(std::lround(std::min(640.0, seqW * pScale))));
                int outH = std::max(90, static_cast<int>(std::lround(outW * (static_cast<double>(seqH) / seqW))));
                outW -= outW % 2;
                outH -= outH % 2;
                cernia::exporter::ExportCompositor comp(outW, outH, seqW, seqH, sequenceBackground_);
                ramPreviewCache_[frameKey] = comp.composeFrame(cLayers).copy();
            }
        }
        ramPreviewDoneFrames_ += 1;
        ramPreviewProgress_ = ramPreviewTotalFrames_ > 0
            ? static_cast<int>(std::lround(100.0 * ramPreviewDoneFrames_ / ramPreviewTotalFrames_))
            : 100;
        if (ramPreviewDoneFrames_ >= ramPreviewTotalFrames_) {
            ramPreviewRunning_ = false;
            ramPreviewTimer_.stop();
        }
        emit ramPreviewChanged();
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
        if (selectedKfClipId_ >= 0 && selectedKfClipId_ != timelineModel_.selectedClipId()) {
            clearSelectedKeyframe();
        }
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
    if (autoCheckUpdates_) {
        QTimer::singleShot(2500, this, [this]() { checkForUpdates(false); });
    }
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
    cernia::render::shutdownGpuEffects();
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
    slot->setMaxPreviewEdge(maxPreviewEdgeForQuality(previewQuality_));
    return *slot;
}

QImage AppController::cachedStaticImage(const QString& sourcePath) {
    const QString key = normalizePathKey(sourcePath);
    const auto it = cachedStaticImages_.find(key);
    if (it != cachedStaticImages_.end() && !it->second.isNull()) {
        return it->second;
    }
    QImage loaded(sourcePath);
    if (loaded.isNull()) {
        cachedStaticImages_.erase(key);
        return {};
    }
    loaded = loaded.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    if (cachedStaticImages_.size() >= 32) {
        cachedStaticImages_.erase(cachedStaticImages_.begin());
    }
    cachedStaticImages_.emplace(key, loaded);
    cachedStaticImages_.reserve(32);
    return loaded;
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
    } else if (preset == QStringLiteral("4:5")) {
        w = 1080;
        h = 1350;
    } else if (preset == QStringLiteral("1:1")) {
        w = 1080;
        h = 1080;
    } else if (preset == QStringLiteral("4:3")) {
        w = 1440;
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

    const bool sizeChanged = (sequenceWidth_ != clampedW || sequenceHeight_ != clampedH);
    const bool fpsChanged = std::abs(sequenceFps_ - clampedFps) >= 0.0005;
    sequenceWidth_ = clampedW;
    sequenceHeight_ = clampedH;
    sequenceFps_ = clampedFps;
    sequenceBackground_ = nextBg;
    sequenceFpsAutoSet_ = true;

    const double ratio = static_cast<double>(clampedW) / static_cast<double>(std::max(1, clampedH));
    if (std::abs(ratio - (16.0 / 9.0)) < 0.02) sequencePreset_ = QStringLiteral("16:9");
    else if (std::abs(ratio - (9.0 / 16.0)) < 0.02) sequencePreset_ = QStringLiteral("9:16");
    else if (std::abs(ratio - (4.0 / 5.0)) < 0.02) sequencePreset_ = QStringLiteral("4:5");
    else if (std::abs(ratio - 1.0) < 0.02) sequencePreset_ = QStringLiteral("1:1");
    else if (std::abs(ratio - (4.0 / 3.0)) < 0.02) sequencePreset_ = QStringLiteral("4:3");
    else sequencePreset_ = QStringLiteral("Custom");

    if (sizeChanged) {
        cachedTextFrames_.clear();
        cachedEffectFrames_.clear();
    }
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
    if (previewMode_ == QStringLiteral("program")) {
        if (isPlaying_) {
            if (fpsChanged) resyncLivePlayback();
        } else {
            refreshScrubPreview();
        }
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
    for (int i = 0; i < static_cast<int>(mediaBin_.size()); ++i) {
        const auto& entry = mediaBin_[static_cast<size_t>(i)];
        QVariantMap item;
        item.insert(QStringLiteral("binIndex"), i);
        item.insert(QStringLiteral("filePath"), entry.filePath);
        item.insert(QStringLiteral("fileName"), entry.fileName);
        item.insert(QStringLiteral("resolutionText"), entry.resolutionText);
        item.insert(QStringLiteral("durationText"), entry.durationText);
        item.insert(QStringLiteral("durationMs"), entry.durationMs);
        item.insert(QStringLiteral("fileSizeText"), entry.fileSizeText);
        item.insert(QStringLiteral("fileSizeBytes"), entry.fileSizeBytes);
        item.insert(QStringLiteral("folderId"), entry.folderId);
        item.insert(QStringLiteral("addedOrder"), entry.addedOrder);
        QString mediaType = QStringLiteral("audio");
        if (entry.hasVideo) {
            mediaType = isStaticImagePath(entry.filePath) ? QStringLiteral("image") : QStringLiteral("video");
        }
        item.insert(QStringLiteral("mediaType"), mediaType);
        item.insert(QStringLiteral("aspectRatio"), entry.aspectRatio);
        item.insert(QStringLiteral("thumbnailUrl"), entry.thumbnailUrl);
        item.insert(QStringLiteral("hasVideo"), entry.hasVideo);
        item.insert(QStringLiteral("hasAudio"), entry.hasAudio);
        item.insert(QStringLiteral("missing"), entry.missing);
        out.push_back(item);
    }
    return out;
}

QVariantList AppController::mediaFolders() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(mediaFolders_.size()));
    for (const auto& folder : mediaFolders_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), folder.id);
        item.insert(QStringLiteral("name"), folder.name);
        out.push_back(item);
    }
    return out;
}

QString AppController::createMediaFolder(const QString& name) {
    const QString trimmed = name.trimmed().left(48);
    if (trimmed.isEmpty()) return {};
    const QString id = QUuid::createUuid().toString(QUuid::Id128).left(8).toLower();
    mediaFolders_.push_back(cernia::project::MediaFolder{ id, trimmed });
    markDirty();
    emit mediaFoldersChanged();
    return id;
}

bool AppController::renameMediaFolder(const QString& folderId, const QString& newName) {
    const QString trimmed = newName.trimmed().left(48);
    if (folderId.isEmpty() || trimmed.isEmpty()) return false;
    for (auto& folder : mediaFolders_) {
        if (folder.id == folderId) {
            if (folder.name == trimmed) return false;
            folder.name = trimmed;
            markDirty();
            emit mediaFoldersChanged();
            return true;
        }
    }
    return false;
}

bool AppController::deleteMediaFolder(const QString& folderId) {
    if (folderId.isEmpty()) return false;
    const auto it = std::find_if(mediaFolders_.begin(), mediaFolders_.end(), [&](const auto& f) {
        return f.id == folderId;
    });
    if (it == mediaFolders_.end()) return false;
    mediaFolders_.erase(it);
    bool binChanged = false;
    for (auto& entry : mediaBin_) {
        if (entry.folderId == folderId) {
            entry.folderId.clear();
            binChanged = true;
        }
    }
    markDirty();
    emit mediaFoldersChanged();
    if (binChanged) emit mediaBinChanged();
    return true;
}

bool AppController::moveBinItemsToFolder(const QVariantList& indices, const QString& folderId) {
    if (!folderId.isEmpty()) {
        const bool exists = std::any_of(mediaFolders_.begin(), mediaFolders_.end(), [&](const auto& f) {
            return f.id == folderId;
        });
        if (!exists) return false;
    }
    bool changed = false;
    const int n = static_cast<int>(mediaBin_.size());
    for (const QVariant& v : indices) {
        const int idx = v.toInt();
        if (idx < 0 || idx >= n) continue;
        auto& entry = mediaBin_[static_cast<size_t>(idx)];
        if (entry.folderId != folderId) {
            entry.folderId = folderId;
            changed = true;
        }
    }
    if (changed) {
        markDirty();
        emit mediaBinChanged();
    }
    return changed;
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

QVariantList AppController::clipVolumeEnvelope(int clipId, double visRelStartMs, double visDurMs, int sampleCount) const {
    const TimelineClip* clip = timelineModel_.clipById(clipId);
    if (!clip || visDurMs <= 1.0) return {};
    const auto it = clip->keyframes.find("volume");
    if (it == clip->keyframes.end() || it->second.empty()) return {};
    const int n = std::clamp(sampleCount, 4, 128);
    QVariantList out;
    out.reserve(n);
    for (int i = 0; i < n; ++i) {
        const double frac = static_cast<double>(i) / static_cast<double>(n - 1);
        const qint64 relMs = std::max<qint64>(0, std::llround(visRelStartMs + visDurMs * frac));
        const double vol = std::clamp(
            cernia::timeline::evaluateNumericTrack(it->second, relMs, clip->volume),
            0.0, 2.0);
        out.push_back(vol);
    }
    return out;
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

double AppController::previewScale() const {
    if (previewQuality_ == QStringLiteral("half")) return 0.5;
    if (previewQuality_ == QStringLiteral("quarter")) return 0.25;
    if (previewQuality_ == QStringLiteral("eighth")) return 0.125;
    return 1.0;
}

void AppController::setPreviewQuality(const QString& quality) {
    const QString normalized = normalizePreviewQuality(quality);
    if (previewQuality_ == normalized) return;
    previewQuality_ = normalized;
    const int maxEdge = maxPreviewEdgeForQuality(previewQuality_);
    for (auto& entry : clipDecoders_) {
        if (entry.second) entry.second->setMaxPreviewEdge(maxEdge);
    }
    cachedClipFrames_.clear();
    cachedEffectFrames_.clear();
    clearRamPreview();
    emit previewQualityChanged();
    if (isPlaying_ && previewMode_ == QStringLiteral("program")) {
        resyncLivePlayback();
    } else {
        refreshScrubPreview();
    }
}

void AppController::setFxBypass(bool bypass) {
    if (fxBypass_ == bypass) return;
    fxBypass_ = bypass;
    clearRamPreview();
    emit previewOptionsChanged();
    refreshScrubPreview();
}

void AppController::setSkipMotionBlurPreview(bool skip) {
    if (skipMotionBlurPreview_ == skip) return;
    skipMotionBlurPreview_ = skip;
    clearRamPreview();
    emit previewOptionsChanged();
    refreshScrubPreview();
}

void AppController::renderRamPreview() {
    if (ramPreviewRunning_) {
        ramPreviewTimer_.stop();
        ramPreviewRunning_ = false;
        emit ramPreviewChanged();
        return;
    }
    if (previewMode_ != QStringLiteral("program") || timelineModel_.totalDurationMs() <= 0) return;
    pauseInternal(false);
    ramPreviewCache_.clear();
    ramPreviewStartMs_ = timelineModel_.positionMs();
    const double fMs = std::max(8.0, frameDurationMs());
    const qint64 spanMs = std::min<qint64>(4000, std::max<qint64>(0, timelineModel_.totalDurationMs() - ramPreviewStartMs_));
    ramPreviewTotalFrames_ = std::clamp(static_cast<int>(std::ceil(static_cast<double>(spanMs) / fMs)), 1, 120);
    ramPreviewDoneFrames_ = 0;
    ramPreviewProgress_ = 0;
    ramPreviewRunning_ = true;
    emit ramPreviewChanged();
    ramPreviewTimer_.start();
}

void AppController::clearRamPreview() {
    ramPreviewTimer_.stop();
    const bool hadAny = ramPreviewRunning_ || !ramPreviewCache_.empty() || ramPreviewProgress_ != 0;
    ramPreviewRunning_ = false;
    ramPreviewProgress_ = 0;
    ramPreviewTotalFrames_ = 0;
    ramPreviewDoneFrames_ = 0;
    ramPreviewCache_.clear();
    if (hadAny) emit ramPreviewChanged();
}

void AppController::setEditTool(const QString& tool) {
    static const QStringList kTools = {
        QStringLiteral("select"),
        QStringLiteral("track_select_fwd"),
        QStringLiteral("track_select_bwd"),
        QStringLiteral("ripple_edit"),
        QStringLiteral("rolling_edit"),
        QStringLiteral("rate_stretch"),
        QStringLiteral("slip"),
        QStringLiteral("razor"),
        QStringLiteral("pen"),
        QStringLiteral("hand"),
        QStringLiteral("zoom")
    };
    const QString next = kTools.contains(tool) ? tool : QStringLiteral("select");
    if (editTool_ == next) return;
    editTool_ = next;
    emit editToolChanged();
}

void AppController::setPreviewDrawMode(const QString& mode) {
    static const QStringList kModes = {
        QStringLiteral(""),
        QStringLiteral("vector"),
        QStringLiteral("freehand"),
        QStringLiteral("editPoints")
    };
    const QString next = kModes.contains(mode) ? mode : QStringLiteral("");
    if (previewDrawMode_ == next) return;
    if (!next.isEmpty()) {
        if (isPlaying_) pauseInternal(false);
        if (previewMode_ != QStringLiteral("program")) {
            previewMode_ = QStringLiteral("program");
            emit previewModeChanged();
            emit sequenceChanged();
        }
    }
    previewDrawMode_ = next;
    emit previewDrawModeChanged();
}

void AppController::deleteActiveSelection() {
    if (activePane_ == QStringLiteral("mediaBin") && (!selectedBinIndices_.empty() || selectedBinIndex_ >= 0)) {
        removeSelectedBinItems();
        return;
    }
    if (activePane_ == QStringLiteral("timeline") && !selectedKeyframes_.empty()) {
        if (timelineModel_.removeKeyframesBatch(selectedKeyframesVariant())) {
            clearSelectedKeyframe();
            return;
        }
        clearSelectedKeyframe();
    }
    if (activePane_ == QStringLiteral("timeline") &&
        selectedKfClipId_ >= 0 && selectedKfRelMs_ >= 0 &&
        selectedKfClipId_ == timelineModel_.selectedClipId()) {
        const int cid = selectedKfClipId_;
        const qint64 relMs = selectedKfRelMs_;
        const int grp = selectedKfGroup_;
        if (timelineModel_.removeKeyframeAt(cid, relMs, grp)) {
            clearSelectedKeyframe();
            return;
        }
        clearSelectedKeyframe();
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
    if (timelineModel_.selectedClipCount() > 1) timelineModel_.duplicateSelectedClips();
    else timelineModel_.duplicateSelectedClip();
}

void AppController::selectTimelineLayer(int clipId, bool ctrlHeld, bool shiftHeld) {
    if (clipId < 0) return;
    if (shiftHeld) timelineModel_.selectClipRangeTo(clipId);
    else if (ctrlHeld) timelineModel_.toggleSelectClipId(clipId);
    else timelineModel_.setSelectedClipId(clipId);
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
            if (selectAdded) {
                selectedBinIndex_ = static_cast<int>(i);
                selectedBinIndices_ = { selectedBinIndex_ };
                binSelectionAnchor_ = selectedBinIndex_;
            }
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
    entry.fileSizeBytes = std::max<qint64>(0, static_cast<qint64>(info.fileSizeBytes));
    entry.fileSizeText = formatBytes(info.fileSizeBytes);
    entry.addedOrder = nextBinOrder_++;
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
    if (selectAdded) {
        selectedBinIndex_ = newIdx;
        selectedBinIndices_ = { newIdx };
        binSelectionAnchor_ = newIdx;
    }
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

QVariantList AppController::selectedBinIndices() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(selectedBinIndices_.size()));
    for (int idx : selectedBinIndices_) out.push_back(idx);
    return out;
}

void AppController::selectBinItem(int index) {
    if (index < 0 || index >= static_cast<int>(mediaBin_.size())) return;
    setActivePane(QStringLiteral("mediaBin"));
    pauseInternal(false);
    selectedBinIndex_ = index;
    selectedBinIndices_ = { index };
    binSelectionAnchor_ = index;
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

void AppController::selectBinItemEx(int index, bool ctrlHeld, bool shiftHeld) {
    const int n = static_cast<int>(mediaBin_.size());
    if (index < 0 || index >= n) return;
    if (!ctrlHeld && !shiftHeld) {
        selectBinItem(index);
        return;
    }
    setActivePane(QStringLiteral("mediaBin"));
    pauseInternal(false);
    if (shiftHeld) {
        const int anchor = (binSelectionAnchor_ >= 0 && binSelectionAnchor_ < n)
            ? binSelectionAnchor_
            : (selectedBinIndex_ >= 0 && selectedBinIndex_ < n ? selectedBinIndex_ : index);
        const int lo = std::min(anchor, index);
        const int hi = std::max(anchor, index);
        selectedBinIndices_.clear();
        for (int i = lo; i <= hi; ++i) selectedBinIndices_.push_back(i);
        selectedBinIndex_ = index;
    } else {
        const auto it = std::find(selectedBinIndices_.begin(), selectedBinIndices_.end(), index);
        if (it != selectedBinIndices_.end()) {
            selectedBinIndices_.erase(it);
        } else {
            selectedBinIndices_.push_back(index);
            std::sort(selectedBinIndices_.begin(), selectedBinIndices_.end());
        }
        binSelectionAnchor_ = index;
        selectedBinIndex_ = selectedBinIndices_.empty() ? -1 : selectedBinIndices_.back();
    }
    sourcePositionMs_ = 0;
    applyInspectorFromBinIndex(selectedBinIndex_);
    if (selectedBinIndex_ >= 0 && previewMode_ != QStringLiteral("source")) {
        previewMode_ = QStringLiteral("source");
        emit previewModeChanged();
        emit sequenceChanged();
    }
    emit mediaBinChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

void AppController::selectAllBinItems() {
    if (mediaBin_.empty()) return;
    setActivePane(QStringLiteral("mediaBin"));
    selectedBinIndices_.clear();
    selectedBinIndices_.reserve(mediaBin_.size());
    for (int i = 0; i < static_cast<int>(mediaBin_.size()); ++i) selectedBinIndices_.push_back(i);
    if (selectedBinIndex_ < 0 || selectedBinIndex_ >= static_cast<int>(mediaBin_.size())) {
        selectedBinIndex_ = 0;
    }
    binSelectionAnchor_ = selectedBinIndex_;
    emit mediaBinChanged();
}

void AppController::setSelectedBinIndices(const QVariantList& indices) {
    const int n = static_cast<int>(mediaBin_.size());
    std::vector<int> next;
    next.reserve(static_cast<size_t>(indices.size()));
    for (const QVariant& v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < n && std::find(next.begin(), next.end(), idx) == next.end()) {
            next.push_back(idx);
        }
    }
    std::sort(next.begin(), next.end());
    const int nextPrimary = next.empty() ? -1 : next.back();
    if (selectedBinIndices_ == next && selectedBinIndex_ == nextPrimary) return;
    selectedBinIndices_ = std::move(next);
    selectedBinIndex_ = nextPrimary;
    if (selectedBinIndex_ >= 0) {
        binSelectionAnchor_ = selectedBinIndex_;
        applyInspectorFromBinIndex(selectedBinIndex_);
    }
    emit mediaBinChanged();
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
        selectedBinIndices_.clear();
        binSelectionAnchor_ = -1;
        sourcePositionMs_ = 0;
    } else {
        if (selectedBinIndex_ >= static_cast<int>(mediaBin_.size())) {
            selectedBinIndex_ = static_cast<int>(mediaBin_.size()) - 1;
            sourcePositionMs_ = 0;
        }
        selectedBinIndices_ = selectedBinIndex_ >= 0 ? std::vector<int>{ selectedBinIndex_ } : std::vector<int>{};
        binSelectionAnchor_ = selectedBinIndex_;
    }
    applyInspectorFromBinIndex(selectedBinIndex_);
    markDirty();
    emit mediaBinChanged();
    emit playbackChanged();
    refreshScrubPreview();
}

void AppController::removeSelectedBinItems() {
    std::vector<int> targets = selectedBinIndices_;
    if (targets.empty() && selectedBinIndex_ >= 0) targets.push_back(selectedBinIndex_);
    const int n = static_cast<int>(mediaBin_.size());
    targets.erase(std::remove_if(targets.begin(), targets.end(), [n](int idx) { return idx < 0 || idx >= n; }), targets.end());
    if (targets.empty()) return;
    std::sort(targets.begin(), targets.end(), std::greater<int>());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

    pauseInternal(false);
    for (int idx : targets) {
        const QString removedPath = mediaBin_[static_cast<size_t>(idx)].filePath;
        const QString removedThumbId = mediaBin_[static_cast<size_t>(idx)].thumbId;
        const int removedSourceId = mediaBin_[static_cast<size_t>(idx)].sourceId;
        if (thumbnailProvider_) thumbnailProvider_->removeThumbnail(removedThumbId);
        if (filmstripProvider_) filmstripProvider_->removeSourcePrefix(QStringLiteral("fs_%1_").arg(removedSourceId));
        waveformPeaks_.erase(removedSourceId);
        mediaBin_.erase(mediaBin_.begin() + idx);
        timelineModel_.removeClipsBySourcePath(removedPath);
    }

    if (mediaBin_.empty()) {
        selectedBinIndex_ = -1;
        selectedBinIndices_.clear();
        binSelectionAnchor_ = -1;
    } else {
        selectedBinIndex_ = std::clamp(targets.back(), 0, static_cast<int>(mediaBin_.size()) - 1);
        selectedBinIndices_ = { selectedBinIndex_ };
        binSelectionAnchor_ = selectedBinIndex_;
    }
    sourcePositionMs_ = 0;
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
    selectedBinIndices_.clear();
    binSelectionAnchor_ = -1;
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

void AppController::addSelectedBinItemsToTimeline() {
    std::vector<int> targets = selectedBinIndices_;
    if (targets.empty() && selectedBinIndex_ >= 0) targets.push_back(selectedBinIndex_);
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    QStringList paths;
    for (int idx : targets) {
        if (idx >= 0 && idx < static_cast<int>(mediaBin_.size()) && !mediaBin_[static_cast<size_t>(idx)].missing) {
            paths.push_back(mediaBin_[static_cast<size_t>(idx)].filePath);
        }
    }
    if (paths.isEmpty()) return;
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    addPathsToTimelineAt(paths, 0, startMs);
}

void AppController::addPathsToTimelineAt(const QStringList& localPaths, int trackIndex, qint64 startMs) {
    QList<QUrl> urls;
    urls.reserve(localPaths.size());
    for (const QString& p : localPaths) {
        if (!p.isEmpty()) urls.push_back(QUrl::fromLocalFile(p));
    }
    if (!urls.isEmpty()) {
        dropExternalUrlsToTimelineAt(urls, trackIndex, startMs);
    }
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

void AppController::linkSelectedClips() {
    timelineModel_.linkSelectedClips();
}

void AppController::toggleLinkSelectedClips() {
    if (timelineModel_.selectedClipCount() >= 2) {
        if (!timelineModel_.linkSelectedClips()) {
            unlinkSelectedClip();
        }
        return;
    }
    unlinkSelectedClip();
}

QVariantList AppController::selectedKeyframesVariant() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(selectedKeyframes_.size()));
    for (const auto& item : selectedKeyframes_) {
        out.append(QVariantMap{
            {QStringLiteral("clipId"), item.clipId},
            {QStringLiteral("relMs"), item.relMs},
            {QStringLiteral("group"), item.group},
        });
    }
    return out;
}

bool AppController::isKeyframeSelected(int clipId, qint64 relMs) const {
    for (const auto& item : selectedKeyframes_) {
        if (item.clipId == clipId && std::abs(item.relMs - relMs) <= 15) return true;
    }
    return false;
}

void AppController::selectKeyframe(int clipId, qint64 relMs, int activeGroup) {
    selectedKeyframes_.clear();
    selectedKeyframes_.push_back(SelectedKfItem{clipId, relMs, activeGroup});
    selectedKfClipId_ = clipId;
    selectedKfRelMs_ = relMs;
    selectedKfGroup_ = activeGroup;
    emit selectedKeyframeChanged();
}

void AppController::toggleSelectKeyframe(int clipId, qint64 relMs, int activeGroup) {
    auto it = std::find_if(selectedKeyframes_.begin(), selectedKeyframes_.end(), [&](const SelectedKfItem& k) {
        return k.clipId == clipId && std::abs(k.relMs - relMs) <= 15;
    });
    if (it != selectedKeyframes_.end()) {
        selectedKeyframes_.erase(it);
        if (selectedKeyframes_.empty()) {
            selectedKfClipId_ = -1;
            selectedKfRelMs_ = -1;
            selectedKfGroup_ = 0;
        } else {
            selectedKfClipId_ = selectedKeyframes_.back().clipId;
            selectedKfRelMs_ = selectedKeyframes_.back().relMs;
            selectedKfGroup_ = selectedKeyframes_.back().group;
        }
    } else {
        selectedKeyframes_.push_back(SelectedKfItem{clipId, relMs, activeGroup});
        selectedKfClipId_ = clipId;
        selectedKfRelMs_ = relMs;
        selectedKfGroup_ = activeGroup;
    }
    emit selectedKeyframeChanged();
}

bool AppController::moveSelectedKeyframesBy(qint64 deltaMs) {
    if (selectedKeyframes_.empty() || deltaMs == 0) return false;
    const QVariantList batch = selectedKeyframesVariant();
    if (!timelineModel_.moveKeyframesBatch(batch, deltaMs)) return false;
    for (auto& item : selectedKeyframes_) {
        if (const auto* clip = timelineModel_.clipById(item.clipId)) {
            item.relMs = std::clamp<qint64>(item.relMs + deltaMs, 0, clip->durationMs);
        }
    }
    if (!selectedKeyframes_.empty()) {
        selectedKfClipId_ = selectedKeyframes_.back().clipId;
        selectedKfRelMs_ = selectedKeyframes_.back().relMs;
        selectedKfGroup_ = selectedKeyframes_.back().group;
    }
    emit selectedKeyframeChanged();
    return true;
}

void AppController::setClipVolumeById(int clipId, double volume, bool recordUndo) {
    if (clipId < 0) return;
    const double nVol = std::clamp(volume, 0.0, 2.0);
    audioMixer_.setClipVolume(clipId, static_cast<float>(nVol));
    if (const auto* clip = timelineModel_.clipById(clipId); clip && clip->linkGroupId > 0) {
        const int gid = clip->linkGroupId;
        for (const auto& other : timelineModel_.allClips()) {
            if (other.id != clipId && other.linkGroupId == gid) {
                audioMixer_.setClipVolume(other.id, static_cast<float>(nVol));
            }
        }
    }
    timelineModel_.updateClipVolume(clipId, nVol, recordUndo);
}

void AppController::clearSelectedKeyframe() {
    if (selectedKeyframes_.empty() && selectedKfClipId_ < 0 && selectedKfRelMs_ < 0 && selectedKfGroup_ == 0) return;
    selectedKeyframes_.clear();
    selectedKfClipId_ = -1;
    selectedKfRelMs_ = -1;
    selectedKfGroup_ = 0;
    emit selectedKeyframeChanged();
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

int AppController::addVectorClipAtPlayhead(
    const QString& shapeType,
    const QString& pathData,
    bool closed,
    double offsetX,
    double offsetY,
    const QString& fillMode,
    const QString& fillColor,
    const QString& strokeColor,
    int strokeWidth) {
    if (isPlaying_) pauseInternal(false);
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    const int id = timelineModel_.addVectorClipAt(
        shapeType,
        pathData,
        closed,
        offsetX,
        offsetY,
        fillMode,
        fillColor,
        strokeColor,
        strokeWidth,
        startMs,
        4000,
        sequenceAspectRatio());
    if (id <= 0) return -1;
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

int AppController::addNullLayerAtPlayhead() {
    if (isPlaying_) pauseInternal(false);
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    const int id = timelineModel_.addNullLayerAt(startMs, 4000);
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

int AppController::addCameraLayerAtPlayhead() {
    if (isPlaying_) pauseInternal(false);
    const qint64 startMs = timelineModel_.count() == 0 ? 0 : timelineModel_.positionMs();
    const int id = timelineModel_.addCameraLayerAt(startMs, 4000);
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

void AppController::splitAndDeleteLeft(int clipId, bool ripple) {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    setActivePane(QStringLiteral("timeline"));
    const int target = clipId >= 0 ? clipId : timelineModel_.selectedClipId();
    if (target >= 0) timelineModel_.splitAndDeleteLeft(target, timelineModel_.positionMs(), ripple, frameMs);
    else timelineModel_.splitAndDeleteAtPlayhead(true, ripple, frameMs);
}

void AppController::splitAndDeleteRight(int clipId, bool ripple) {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    setActivePane(QStringLiteral("timeline"));
    const int target = clipId >= 0 ? clipId : timelineModel_.selectedClipId();
    if (target >= 0) timelineModel_.splitAndDeleteRight(target, timelineModel_.positionMs(), ripple, frameMs);
    else timelineModel_.splitAndDeleteAtPlayhead(false, ripple, frameMs);
}

void AppController::splitAndDeleteAtPlayhead(bool deleteLeft, bool ripple) {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return;
    const qint64 frameMs = std::max<qint64>(16, static_cast<qint64>(std::llround(frameDurationMs())));
    setActivePane(QStringLiteral("timeline"));
    timelineModel_.splitAndDeleteAtPlayhead(deleteLeft, ripple, frameMs);
}

void AppController::addTimelineTrack() {
    timelineModel_.addTrack();
}

void AppController::removeTimelineTrack(int trackIndex) {
    timelineModel_.removeTrack(trackIndex);
}

void AppController::removeSelectedClip() {
    if (timelineModel_.selectedClipCount() > 1) {
        timelineModel_.removeSelectedClips();
        return;
    }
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

bool AppController::toggleMarkerAtPlayhead() {
    return timelineModel_.toggleMarkerAt(timelineModel_.positionMs());
}

bool AppController::removeMarkerById(int markerId) {
    return timelineModel_.removeMarkerById(markerId);
}

void AppController::jumpToPrevMarker() {
    const qint64 markerMs = timelineModel_.nextMarkerMs(timelineModel_.positionMs(), -1);
    if (markerMs >= 0) seekToMs(markerMs);
}

void AppController::jumpToNextMarker() {
    const qint64 markerMs = timelineModel_.nextMarkerMs(timelineModel_.positionMs(), 1);
    if (markerMs >= 0) seekToMs(markerMs);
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
                const QImage img = cachedStaticImage(c.sourcePath);
                if (img.isNull()) {
                    cachedClipFrames_.erase(c.id);
                } else {
                    const auto existing = cachedClipFrames_.find(c.id);
                    if (existing == cachedClipFrames_.end() ||
                        existing->second.frameId == 0 ||
                        existing->second.image.cacheKey() != img.cacheKey()) {
                        cachedClipFrames_[c.id] = CachedTrackFrame{img, sharedFrameId_->fetch_add(1)};
                    }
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
            const qint64 srcIn = integrateClipSourceMs(c, segStart);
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
            const qint64 srcIn = integrateClipSourceMs(c, segStart);
            const QByteArray u8 = c.sourcePath.toUtf8();
            const std::string pathUtf8(u8.constData(), static_cast<size_t>(u8.size()));
            audioMixer_.setClipVolume(c.id, static_cast<float>(c.volume));
            cernia::media::MixerAudioClip mac;
            mac.clipId = c.id;
            mac.trackIndex = c.trackIndex;
            mac.timelineStartMs = segStart;
            mac.timelineEndMs = clipEnd;
            mac.sourceInMs = srcIn;
            mac.utf8Path = pathUtf8;
            mac.volume = static_cast<float>(c.volume);
            mac.clipStartMs = c.startMs;
            mac.clipDurationMs = c.durationMs;
            mac.fadeInMs = c.fadeInMs;
            mac.fadeOutMs = c.fadeOutMs;
            mac.speed = c.speed;
            if (const auto vit = c.keyframes.find("volume"); vit != c.keyframes.end()) {
                mac.volumeKeyframes = vit->second;
            }
            if (const auto sit = c.keyframes.find("speed"); sit != c.keyframes.end()) {
                mac.speedKeyframes = sit->second;
            }
            mixJob.clipsByTrack[static_cast<size_t>(c.trackIndex)].push_back(std::move(mac));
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
            if (clip && (clip->fadeInMs > 0 || clip->fadeOutMs > 0 || clip->hasKeyframes() ||
                         cernia::media::hasTimeDrivenEffects(clip->effects))) {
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
    const qint64 posMs = timelineModel_.positionMs();
    if (!ramPreviewCache_.empty()) {
        const double fMs = std::max(8.0, frameDurationMs());
        const qint64 frameKey = static_cast<qint64>(std::llround(static_cast<double>(posMs) / fMs));
        const auto hit = ramPreviewCache_.find(frameKey);
        if (hit != ramPreviewCache_.end() && !hit->second.isNull()) {
            PreviewLayer cachedPreview;
            cachedPreview.layerId = -998;
            cachedPreview.frameId = sharedFrameId_->fetch_add(1);
            cachedPreview.image = hit->second;
            cachedPreview.useNativeSize = false;
            previewItem_->setLayers({ std::move(cachedPreview) });
            return;
        }
    }
    const auto stack = timelineModel_.clipStackAtPosition(posMs);
    if (stack.empty()) {
        previewItem_->clearFrame();
        return;
    }

    std::optional<TimelineClip> activeCam;
    const auto activeCameraClip = timelineModel_.activeCameraAtPosition(posMs);
    if (activeCameraClip) activeCam = evaluateClipAt(*activeCameraClip, posMs);

    bool needsCpuBlend = false;
    for (const auto& entry : stack) {
        if (entry.blendMode != QStringLiteral("normal") ||
            entry.maskMode != QStringLiteral("none") ||
            entry.groupMask) {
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
        layer.opacity = entry.opacity;
        const auto* clip = timelineModel_.clipById(entry.clipId);
        if (!clip) continue;
        const TimelineClip eval = evaluateClipAt(*clip, posMs);
        TimelineClip world = resolveLayerWorldTransform(timelineModel_.allClips(), eval, posMs);
        if (activeCam) applyCameraTransform(world, *activeCam);
        layer.scale = world.scale;
        layer.scaleY = world.scaleY;
        layer.offsetX = world.offsetX;
        layer.offsetY = world.offsetY;
        layer.rotationDeg = world.rotationDeg;
        layer.pivotX = world.pivotX;
        layer.pivotY = world.pivotY;
        layer.offsetZ = world.offsetZ;
        layer.skewX = world.skewX;
        layer.skewY = world.skewY;
        layer.flipH = world.flipH;
        layer.flipV = world.flipV;
        if (entry.isText || entry.isShape) {
            const auto& cached = ensureVectorFrame(eval);
            if (cached.image.isNull() || cached.frameId == 0) continue;
            layer.image = cached.image;
            layer.frameId = cached.frameId;
            layer.useNativeSize = true;
            layer.centerShiftX = cached.centerShiftX;
            layer.centerShiftY = cached.centerShiftY;
            if (!fxBypass_ && eval.hasActiveEffects()) {
                const double effectScale = std::max(0.25, previewScale());
                const bool timeDriven = cernia::media::hasTimeDrivenEffects(eval.effects);
                const double fxTimeSec = timeDriven ? std::max(0.0, static_cast<double>(posMs - clip->startMs) / 1000.0) : 0.0;
                CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                if (fx.srcFrameId != layer.frameId || fx.effects != eval.effects ||
                    fx.previewScale != effectScale || (timeDriven && std::abs(fx.timeSec - fxTimeSec) > 1e-4)) {
                    fx.srcFrameId = layer.frameId;
                    fx.effects = eval.effects;
                    fx.previewScale = effectScale;
                    fx.timeSec = fxTimeSec;
                    QImage processed = cernia::media::applyLayerEffectsScaled(layer.image, eval.effects, effectScale, fxTimeSec);
                    if (effectScale < 0.99 && !processed.isNull()) {
                        const int scaledInW = std::max(16, static_cast<int>(std::lround(layer.image.width() * effectScale)));
                        const int scaledInH = std::max(16, static_cast<int>(std::lround(layer.image.height() * effectScale)));
                        const int restoreW = (processed.width() == scaledInW)
                            ? layer.image.width()
                            : std::max(1, static_cast<int>(std::lround(processed.width() / effectScale)));
                        const int restoreH = (processed.height() == scaledInH)
                            ? layer.image.height()
                            : std::max(1, static_cast<int>(std::lround(processed.height() / effectScale)));
                        processed = processed.scaled(restoreW, restoreH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                    }
                    fx.image = std::move(processed);
                    fx.outFrameId = sharedFrameId_->fetch_add(1);
                    fx.mbSrcFrameId = 0;
                }
                layer.image = fx.image;
                layer.frameId = fx.outFrameId;
            }
            if (!skipMotionBlurPreview_) for (const auto& ef : eval.effects) {
                if (ef.enabled && ef.type == QStringLiteral("motion_blur")) {
                    CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                    const double mbScale = std::max(0.25, previewScale());
                    if (fx.mbSrcFrameId != layer.frameId || fx.mbPosMs != posMs || std::abs(fx.mbScale - mbScale) > 1e-4) {
                        const qint64 dt = std::max<qint64>(8, static_cast<qint64>(std::llround(frameDurationMs() * 0.5)));
                        const qint64 tPrev = std::max<qint64>(0, posMs - dt);
                        const qint64 tNext = posMs + dt;
                        TimelineClip wPrev = resolveLayerWorldTransform(timelineModel_.allClips(), evaluateClipAt(*clip, tPrev), tPrev);
                        TimelineClip wNext = resolveLayerWorldTransform(timelineModel_.allClips(), evaluateClipAt(*clip, tNext), tNext);
                        if (const auto camPrev = timelineModel_.activeCameraAtPosition(tPrev)) applyCameraTransform(wPrev, evaluateClipAt(*camPrev, tPrev));
                        if (const auto camNext = timelineModel_.activeCameraAtPosition(tNext)) applyCameraTransform(wNext, evaluateClipAt(*camNext, tNext));
                        cernia::media::MotionBlurVelocity vel{
                            wNext.offsetX - wPrev.offsetX,
                            wNext.offsetY - wPrev.offsetY,
                            wNext.rotationDeg - wPrev.rotationDeg,
                            (wNext.scale - wPrev.scale) / std::max(0.1, world.scale)
                        };
                        QImage blurred = cernia::media::applyMotionBlurVelocity(
                            layer.image, ef.param1, static_cast<int>(std::lround(ef.param2)), vel);
                        fx.mbSrcFrameId = layer.frameId;
                        fx.mbPosMs = posMs;
                        fx.mbScale = mbScale;
                        if (blurred.cacheKey() != layer.image.cacheKey()) {
                            fx.mbImage = std::move(blurred);
                            fx.mbOutFrameId = sharedFrameId_->fetch_add(1);
                        } else {
                            fx.mbImage = QImage();
                            fx.mbOutFrameId = 0;
                        }
                    }
                    if (!fx.mbImage.isNull() && fx.mbOutFrameId != 0) {
                        if (layer.image.width() > 0 && layer.image.height() > 0 && !layer.useNativeSize) {
                            layer.expandX *= static_cast<double>(fx.mbImage.width()) / static_cast<double>(layer.image.width());
                            layer.expandY *= static_cast<double>(fx.mbImage.height()) / static_cast<double>(layer.image.height());
                        }
                        layer.image = fx.mbImage;
                        layer.frameId = fx.mbOutFrameId;
                    }
                }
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
            const bool needFx = !fxBypass_ && eval.hasActiveEffects();
            if (needStyle || needFx) {
                const double effectScale = layer.useNativeSize ? 1.0 : previewScale();
                const bool timeDriven = needFx && cernia::media::hasTimeDrivenEffects(eval.effects);
                const double fxTimeSec = timeDriven ? std::max(0.0, static_cast<double>(posMs - clip->startMs) / 1000.0) : 0.0;
                CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                if (fx.srcFrameId != layer.frameId || !(fx.style == style) ||
                    fx.effects != eval.effects || fx.previewScale != effectScale ||
                    (timeDriven && std::abs(fx.timeSec - fxTimeSec) > 1e-4)) {
                    fx.srcFrameId = layer.frameId;
                    fx.style = style;
                    fx.effects = eval.effects;
                    fx.previewScale = effectScale;
                    fx.timeSec = fxTimeSec;
                    QImage img = layer.image;
                    fx.styleScaleFactor = 1.0;
                    fx.expandX = 1.0;
                    fx.expandY = 1.0;
                    fx.contentAspect = 0.0;
                    if (needStyle) {
                        auto styled = cernia::media::applyRasterLayerStyle(img, style);
                        img = std::move(styled.image);
                        fx.styleScaleFactor = styled.scaleFactor;
                    }
                    if (needFx) {
                        const int preW = (effectScale > 0.0 && effectScale < 0.99)
                            ? std::max(16, static_cast<int>(std::lround(img.width() * effectScale)))
                            : img.width();
                        const int preH = (effectScale > 0.0 && effectScale < 0.99)
                            ? std::max(16, static_cast<int>(std::lround(img.height() * effectScale)))
                            : img.height();
                        img = cernia::media::applyLayerEffectsScaled(img, eval.effects, effectScale, fxTimeSec);
                        if (!img.isNull() && preW > 0 && preH > 0) {
                            fx.contentAspect = static_cast<double>(preW) / static_cast<double>(preH);
                            fx.expandX = static_cast<double>(img.width()) / static_cast<double>(preW);
                            fx.expandY = static_cast<double>(img.height()) / static_cast<double>(preH);
                        }
                    }
                    fx.image = std::move(img);
                    fx.outFrameId = sharedFrameId_->fetch_add(1);
                    fx.mbSrcFrameId = 0;
                }
                layer.image = fx.image;
                layer.frameId = fx.outFrameId;
                layer.scale *= fx.styleScaleFactor;
                layer.scaleY *= fx.styleScaleFactor;
                layer.expandX = fx.expandX;
                layer.expandY = fx.expandY;
                layer.contentAspect = fx.contentAspect;
            }
            if (!skipMotionBlurPreview_) for (const auto& ef : eval.effects) {
                if (ef.enabled && ef.type == QStringLiteral("motion_blur")) {
                    CachedEffectFrame& fx = cachedEffectFrames_[entry.clipId];
                    const double mbScale = std::max(0.25, previewScale());
                    if (fx.mbSrcFrameId != layer.frameId || fx.mbPosMs != posMs || std::abs(fx.mbScale - mbScale) > 1e-4) {
                        const qint64 dt = std::max<qint64>(8, static_cast<qint64>(std::llround(frameDurationMs() * 0.5)));
                        const qint64 tPrev = std::max<qint64>(0, posMs - dt);
                        const qint64 tNext = posMs + dt;
                        TimelineClip wPrev = resolveLayerWorldTransform(timelineModel_.allClips(), evaluateClipAt(*clip, tPrev), tPrev);
                        TimelineClip wNext = resolveLayerWorldTransform(timelineModel_.allClips(), evaluateClipAt(*clip, tNext), tNext);
                        if (const auto camPrev = timelineModel_.activeCameraAtPosition(tPrev)) applyCameraTransform(wPrev, evaluateClipAt(*camPrev, tPrev));
                        if (const auto camNext = timelineModel_.activeCameraAtPosition(tNext)) applyCameraTransform(wNext, evaluateClipAt(*camNext, tNext));
                        const double scaleRatio = layer.image.width() > 0 && sequenceWidth_ > 0
                            ? static_cast<double>(layer.image.width()) / static_cast<double>(sequenceWidth_)
                            : 1.0;
                        cernia::media::MotionBlurVelocity vel{
                            (wNext.offsetX - wPrev.offsetX) * scaleRatio,
                            (wNext.offsetY - wPrev.offsetY) * scaleRatio,
                            wNext.rotationDeg - wPrev.rotationDeg,
                            (wNext.scale - wPrev.scale) / std::max(0.1, world.scale)
                        };
                        QImage blurred = cernia::media::applyMotionBlurVelocity(
                            layer.image, ef.param1, static_cast<int>(std::lround(ef.param2)), vel);
                        fx.mbSrcFrameId = layer.frameId;
                        fx.mbPosMs = posMs;
                        fx.mbScale = mbScale;
                        if (blurred.cacheKey() != layer.image.cacheKey()) {
                            fx.mbImage = std::move(blurred);
                            fx.mbOutFrameId = sharedFrameId_->fetch_add(1);
                        } else {
                            fx.mbImage = QImage();
                            fx.mbOutFrameId = 0;
                        }
                    }
                    if (!fx.mbImage.isNull() && fx.mbOutFrameId != 0) {
                        if (layer.image.width() > 0 && layer.image.height() > 0 && !layer.useNativeSize) {
                            layer.expandX *= static_cast<double>(fx.mbImage.width()) / static_cast<double>(layer.image.width());
                            layer.expandY *= static_cast<double>(fx.mbImage.height()) / static_cast<double>(layer.image.height());
                        }
                        layer.image = fx.mbImage;
                        layer.frameId = fx.mbOutFrameId;
                    }
                }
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
            composite.expandX = layer.expandX;
            composite.expandY = layer.expandY;
            composite.contentAspect = layer.contentAspect;
            composite.blendMode = entry.blendMode;
            composite.maskMode = eval.maskMode;
            composite.groupId = eval.groupId;
            composite.groupMask = eval.groupMask;
            blendLayers.push_back(std::move(composite));
        }
        layers.push_back(std::move(layer));
    }

    if (needsCpuBlend) {
        const int seqWidth = std::max(1, sequenceWidth_);
        const int seqHeight = std::max(1, sequenceHeight_);
        const double pScale = previewScale();
        int maxW = std::max(320, static_cast<int>(std::lround(1280.0 * pScale)));
        int maxH = std::max(180, static_cast<int>(std::lround(720.0 * pScale)));
        maxW -= maxW % 2;
        maxH -= maxH % 2;
        const double fit = std::min({
            1.0,
            static_cast<double>(maxW) / seqWidth,
            static_cast<double>(maxH) / seqHeight
        });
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
                const QImage img = cachedStaticImage(entry.sourcePath);
                if (img.isNull()) {
                    cachedClipFrames_.erase(clipId);
                } else {
                    const auto existing = cachedClipFrames_.find(clipId);
                    if (existing == cachedClipFrames_.end() ||
                        existing->second.frameId == 0 ||
                        existing->second.image.cacheKey() != img.cacheKey()) {
                        cachedClipFrames_[clipId] = CachedTrackFrame{img, sharedFrameId_->fetch_add(1)};
                    }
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
    if (!hwDecodeEnabled_) {
        decoderBackend_ = QStringLiteral("CPU (Disabled in Settings)");
    } else if (cernia::media::isD3D11VaAvailable()) {
        decoderBackend_ = QStringLiteral("D3D11VA (GPU)");
    } else {
        decoderBackend_ = QStringLiteral("CPU");
    }
    if (!gpuEffectsEnabled_) {
        fxBackendName_ = QStringLiteral("CPU (Disabled in Settings)");
    } else if (cernia::render::isGpuEffectsAvailable()) {
        fxBackendName_ = QStringLiteral("D3D11 HLSL (GPU)");
    } else {
        fxBackendName_ = QStringLiteral("CPU (Multi-Thread)");
    }
    nvencReady_ = enc.nvencAvailable;
    encoderDetail_ = QString::fromStdString(enc.detailMessage);
    emit hardwareChanged();
    QSettings fontSettings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    const QStringList customFonts = fontSettings.value(QStringLiteral("customFonts/paths")).toStringList();
    for (const QString& path : customFonts) {
        if (QFileInfo::exists(path)) {
            QFontDatabase::addApplicationFont(path);
        }
    }
}

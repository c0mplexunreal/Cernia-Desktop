#pragma once

#include "audio/WasapiAudioOutput.h"
#include "export/ExportCompositor.h"
#include "media/AudioMixerEngine.h"
#include "media/FilmstripWorker.h"
#include "media/FrameDecoder.h"
#include "media/LayerEffectProcessor.h"
#include "media/ThumbnailWorker.h"
#include "media/TextRenderer.h"
#include "media/WaveformWorker.h"
#include "project/ProjectStore.h"
#include "render/D3DRenderStub.h"
#include "timeline/TimelineModel.h"

#include <QImage>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>

class FilmstripImageProvider;
class ThumbnailImageProvider;
class VideoPreviewItem;

struct MediaBinEntry {
    int sourceId = 0;
    QString thumbId;
    QString pathKey;
    QString filePath;
    QString fileName;
    QString containerFormat;
    QString containerLongName;
    QString resolutionText;
    double aspectRatio = 16.0 / 9.0;
    double fps = 30.0;
    QString fpsText;
    qint64 durationMs = 0;
    QString durationText;
    QString videoCodecText;
    QString audioCodecText;
    QString bitrateText;
    QString fileSizeText;
    qint64 fileSizeBytes = 0;
    QString folderId;
    int addedOrder = 0;
    QString thumbnailUrl;
    int thumbnailRev = 0;
    bool hasVideo = false;
    bool hasAudio = false;
    bool missing = false;
};

class AppController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString appMode READ appMode NOTIFY appModeChanged)
    Q_PROPERTY(QString projectName READ projectName NOTIFY projectChanged)
    Q_PROPERTY(QString currentProjectId READ currentProjectId NOTIFY projectChanged)
    Q_PROPERTY(QString currentProjectPath READ currentProjectPath NOTIFY projectChanged)
    Q_PROPERTY(bool isDirty READ isDirty NOTIFY saveStateChanged)
    Q_PROPERTY(QString saveStatusText READ saveStatusText NOTIFY saveStateChanged)
    Q_PROPERTY(bool pendingAutosaveRecovery READ pendingAutosaveRecovery NOTIFY autosaveRecoveryChanged)
    Q_PROPERTY(QString autosaveRecoveryMessage READ autosaveRecoveryMessage NOTIFY autosaveRecoveryChanged)
    Q_PROPERTY(QString projectErrorText READ projectErrorText NOTIFY projectListChanged)
    Q_PROPERTY(QVariantList recentProjects READ recentProjects NOTIFY projectListChanged)
    Q_PROPERTY(QString defaultProjectsRoot READ defaultProjectsRoot NOTIFY projectListChanged)
    Q_PROPERTY(bool isExporting READ isExporting NOTIFY exportStatusChanged)
    Q_PROPERTY(QString exportStatusText READ exportStatusText NOTIFY exportStatusChanged)

    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY mediaChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY mediaChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY mediaChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY mediaChanged)
    Q_PROPERTY(QString containerFormat READ containerFormat NOTIFY mediaChanged)
    Q_PROPERTY(QString containerDetail READ containerDetail NOTIFY mediaChanged)
    Q_PROPERTY(QString resolutionText READ resolutionText NOTIFY mediaChanged)
    Q_PROPERTY(double aspectRatio READ aspectRatio NOTIFY mediaChanged)
    Q_PROPERTY(QString fpsText READ fpsText NOTIFY mediaChanged)
    Q_PROPERTY(QString durationText READ durationText NOTIFY mediaChanged)
    Q_PROPERTY(QString videoCodecText READ videoCodecText NOTIFY mediaChanged)
    Q_PROPERTY(QString audioCodecText READ audioCodecText NOTIFY mediaChanged)
    Q_PROPERTY(QString bitrateText READ bitrateText NOTIFY mediaChanged)
    Q_PROPERTY(QString fileSizeText READ fileSizeText NOTIFY mediaChanged)

    Q_PROPERTY(int sequenceWidth READ sequenceWidth NOTIFY sequenceChanged)
    Q_PROPERTY(int sequenceHeight READ sequenceHeight NOTIFY sequenceChanged)
    Q_PROPERTY(double sequenceFps READ sequenceFps NOTIFY sequenceChanged)
    Q_PROPERTY(double sequenceAspectRatio READ sequenceAspectRatio NOTIFY sequenceChanged)
    Q_PROPERTY(QString sequencePreset READ sequencePreset NOTIFY sequenceChanged)
    Q_PROPERTY(QString sequenceSummaryText READ sequenceSummaryText NOTIFY sequenceSettingsChanged)
    Q_PROPERTY(QString sequenceBackground READ sequenceBackground NOTIFY sequenceSettingsChanged)
    Q_PROPERTY(double frameDurationMs READ frameDurationMs NOTIFY sequenceSettingsChanged)
    Q_PROPERTY(double canvasAspectRatio READ canvasAspectRatio NOTIFY sequenceChanged)
    Q_PROPERTY(int filmstripRevision READ filmstripRevision NOTIFY filmstripRevisionChanged)

    Q_PROPERTY(QString activePane READ activePane NOTIFY focusChanged)
    Q_PROPERTY(QString previewMode READ previewMode NOTIFY previewModeChanged)
    Q_PROPERTY(QString previewQuality READ previewQuality WRITE setPreviewQuality NOTIFY previewQualityChanged)
    Q_PROPERTY(double previewScale READ previewScale NOTIFY previewQualityChanged)
    Q_PROPERTY(bool fxBypass READ fxBypass WRITE setFxBypass NOTIFY previewOptionsChanged)
    Q_PROPERTY(bool skipMotionBlurPreview READ skipMotionBlurPreview WRITE setSkipMotionBlurPreview NOTIFY previewOptionsChanged)
    Q_PROPERTY(bool ramPreviewRunning READ ramPreviewRunning NOTIFY ramPreviewChanged)
    Q_PROPERTY(int ramPreviewProgress READ ramPreviewProgress NOTIFY ramPreviewChanged)
    Q_PROPERTY(int ramPreviewFrameCount READ ramPreviewFrameCount NOTIFY ramPreviewChanged)
    Q_PROPERTY(QString previewErrorText READ previewErrorText NOTIFY previewStatusChanged)
    Q_PROPERTY(QString editTool READ editTool NOTIFY editToolChanged)
    Q_PROPERTY(QString previewDrawMode READ previewDrawMode WRITE setPreviewDrawMode NOTIFY previewDrawModeChanged)

    Q_PROPERTY(QVariantList mediaBinItems READ mediaBinItems NOTIFY mediaBinChanged)
    Q_PROPERTY(QVariantList mediaFolders READ mediaFolders NOTIFY mediaFoldersChanged)
    Q_PROPERTY(int selectedBinIndex READ selectedBinIndex NOTIFY mediaBinChanged)
    Q_PROPERTY(QVariantList selectedBinIndices READ selectedBinIndices NOTIFY mediaBinChanged)
    Q_PROPERTY(int selectedBinCount READ selectedBinCount NOTIFY mediaBinChanged)
    Q_PROPERTY(TimelineModel* timelineModel READ timelineModel CONSTANT)

    Q_PROPERTY(int selectedClipTrack READ selectedClipTrack NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipIsAudio READ selectedClipIsAudio NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipLinked READ selectedClipLinked NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedKeyframeClipId READ selectedKeyframeClipId NOTIFY selectedKeyframeChanged)
    Q_PROPERTY(qint64 selectedKeyframeRelMs READ selectedKeyframeRelMs NOTIFY selectedKeyframeChanged)
    Q_PROPERTY(QString selectedClipStartText READ selectedClipStartText NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipDurationText READ selectedClipDurationText NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipName READ selectedClipName NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipScale READ selectedClipScale NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipOffsetX READ selectedClipOffsetX NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipOffsetY READ selectedClipOffsetY NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipOpacity READ selectedClipOpacity NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipVolume READ selectedClipVolume NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipFadeInPct READ selectedClipFadeInPct NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipFadeOutPct READ selectedClipFadeOutPct NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipFadeSummaryText READ selectedClipFadeSummaryText NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipAspectRatio READ selectedClipAspectRatio NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipVisibleAtPlayhead READ selectedClipVisibleAtPlayhead NOTIFY selectedClipOverlayChanged)
    Q_PROPERTY(bool selectedClipIsText READ selectedClipIsText NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipText READ selectedClipText NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipFontFamily READ selectedClipFontFamily NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipFontSize READ selectedClipFontSize NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipFontBold READ selectedClipFontBold NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipFontItalic READ selectedClipFontItalic NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipLetterSpacing READ selectedClipLetterSpacing NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipLineHeight READ selectedClipLineHeight NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QStringList availableFonts READ availableFonts NOTIFY availableFontsChanged)
    Q_PROPERTY(QString selectedClipTextColor READ selectedClipTextColor NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipOutlineColor READ selectedClipOutlineColor NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipOutlineWidth READ selectedClipOutlineWidth NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipBgColor READ selectedClipBgColor NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipTextAlign READ selectedClipTextAlign NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipIsShape READ selectedClipIsShape NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipShapeType READ selectedClipShapeType NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipShapeWidth READ selectedClipShapeWidth NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipShapeHeight READ selectedClipShapeHeight NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipCornerRadius READ selectedClipCornerRadius NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipPolygonSides READ selectedClipPolygonSides NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipVectorPathData READ selectedClipVectorPathData NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipVectorClosed READ selectedClipVectorClosed NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipTrimStart READ selectedClipTrimStart NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipTrimEnd READ selectedClipTrimEnd NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipTrimOffset READ selectedClipTrimOffset NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipScaleY READ selectedClipScaleY NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipScaleLinked READ selectedClipScaleLinked NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipRotationDeg READ selectedClipRotationDeg NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipPivotX READ selectedClipPivotX NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipPivotY READ selectedClipPivotY NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipOffsetZ READ selectedClipOffsetZ NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipSkewX READ selectedClipSkewX NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipSkewY READ selectedClipSkewY NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipSpeed READ selectedClipSpeed NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipFlipH READ selectedClipFlipH NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipFlipV READ selectedClipFlipV NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipFillMode READ selectedClipFillMode NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipFillColor2 READ selectedClipFillColor2 NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipFillGradientType READ selectedClipFillGradientType NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipFillGradientAngle READ selectedClipFillGradientAngle NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipFillEnabled READ selectedClipFillEnabled NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipStrokeEnabled READ selectedClipStrokeEnabled NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipStrokeStyle READ selectedClipStrokeStyle NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipStrokeCap READ selectedClipStrokeCap NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipStrokeJoin READ selectedClipStrokeJoin NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipStrokeStartMarker READ selectedClipStrokeStartMarker NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipStrokeEndMarker READ selectedClipStrokeEndMarker NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipBorderEnabled READ selectedClipBorderEnabled NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipBorderColor READ selectedClipBorderColor NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipBorderWidth READ selectedClipBorderWidth NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipBorderAlign READ selectedClipBorderAlign NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipShadowEnabled READ selectedClipShadowEnabled NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipShadowColor READ selectedClipShadowColor NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipShadowAlpha READ selectedClipShadowAlpha NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipShadowBlur READ selectedClipShadowBlur NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipShadowOffsetX READ selectedClipShadowOffsetX NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(double selectedClipShadowOffsetY READ selectedClipShadowOffsetY NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipBlendMode READ selectedClipBlendMode NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipIsNull READ selectedClipIsNull NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipIsCamera READ selectedClipIsCamera NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipParentId READ selectedClipParentId NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QString selectedClipMaskMode READ selectedClipMaskMode NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipGroupId READ selectedClipGroupId NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QVariantList parentCandidateLayers READ parentCandidateLayers NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QVariantList rigLayers READ rigLayers NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QVariantList selectedClipEffects READ selectedClipEffects NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipLayerVisible READ selectedClipLayerVisible NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipLayerLocked READ selectedClipLayerLocked NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool selectedClipLayerMuted READ selectedClipLayerMuted NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipNativeWidth READ selectedClipNativeWidth NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipNativeHeight READ selectedClipNativeHeight NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QVariantList orderedLayerIds READ orderedLayerIds NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(QVariantMap selectedClipWorldTransform READ selectedClipWorldTransform NOTIFY selectedClipOverlayChanged)
    Q_PROPERTY(QVariantList selectedClipsOverlay READ selectedClipsOverlay NOTIFY selectedClipOverlayChanged)
    Q_PROPERTY(QString selectedClipTypeName READ selectedClipTypeName NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int selectedClipLayerNumber READ selectedClipLayerNumber NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool hasCopiedEasing READ hasCopiedEasing NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool hasCopiedEffects READ hasCopiedEffects NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(bool hasCopiedStyle READ hasCopiedStyle NOTIFY selectedClipInfoChanged)
    Q_PROPERTY(int waveformRevision READ waveformRevision NOTIFY waveformRevisionChanged)

    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY playbackChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY playbackChanged)
    Q_PROPERTY(qint64 activeDurationMs READ activeDurationMs NOTIFY playbackChanged)
    Q_PROPERTY(QString activeDurationText READ activeDurationText NOTIFY playbackChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY playbackChanged)
    Q_PROPERTY(double playbackRate READ playbackRate NOTIFY playbackChanged)

    Q_PROPERTY(QString encoderBackend READ encoderBackend NOTIFY hardwareChanged)
    Q_PROPERTY(QString decoderBackend READ decoderBackend NOTIFY hardwareChanged)
    Q_PROPERTY(QString fxBackendName READ fxBackendName NOTIFY hardwareChanged)
    Q_PROPERTY(bool nvencReady READ nvencReady NOTIFY hardwareChanged)
    Q_PROPERTY(QString encoderDetail READ encoderDetail NOTIFY hardwareChanged)
    Q_PROPERTY(QString gpuAdapterName READ gpuAdapterName NOTIFY hardwareChanged)
    Q_PROPERTY(QString renderBackendName READ renderBackendName NOTIFY hardwareChanged)
    Q_PROPERTY(QString audioBackendName READ audioBackendName NOTIFY hardwareChanged)

    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(bool hwDecodeEnabled READ hwDecodeEnabled WRITE setHwDecodeEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool gpuEffectsEnabled READ gpuEffectsEnabled WRITE setGpuEffectsEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoSaveEnabled READ autoSaveEnabled WRITE setAutoSaveEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(int autoSaveIntervalSec READ autoSaveIntervalSec WRITE setAutoSaveIntervalSec NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoCheckUpdates READ autoCheckUpdates WRITE setAutoCheckUpdates NOTIFY preferencesChanged)
    Q_PROPERTY(QString cacheStatusText READ cacheStatusText NOTIFY preferencesChanged)

    Q_PROPERTY(QString updateCheckState READ updateCheckState NOTIFY updateStatusChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateStatusChanged)
    Q_PROPERTY(QString latestReleaseTag READ latestReleaseTag NOTIFY updateStatusChanged)
    Q_PROPERTY(QString latestReleaseUrl READ latestReleaseUrl NOTIFY updateStatusChanged)
    Q_PROPERTY(QString updateStatusText READ updateStatusText NOTIFY updateStatusChanged)

    Q_PROPERTY(QVariantList selectedKeyframes READ selectedKeyframesVariant NOTIFY selectedKeyframeChanged)
    Q_PROPERTY(int selectedKeyframeCount READ selectedKeyframeCount NOTIFY selectedKeyframeChanged)

    Q_PROPERTY(QVariantMap hardwareReport READ hardwareReport NOTIFY hardwareCheckChanged)
    Q_PROPERTY(bool hardwareCheckRunning READ hardwareCheckRunning NOTIFY hardwareCheckChanged)
    Q_PROPERTY(bool hardwareCheckDone READ hardwareCheckDone NOTIFY hardwareCheckChanged)
    Q_PROPERTY(bool shouldShowHardwareCheck READ shouldShowHardwareCheck NOTIFY hardwareCheckChanged)

    Q_PROPERTY(QString themePreset READ themePreset NOTIFY themeChanged)
    Q_PROPERTY(QString themeCustomCanvas READ themeCustomCanvas NOTIFY themeChanged)
    Q_PROPERTY(QString themeCustomSurface READ themeCustomSurface NOTIFY themeChanged)
    Q_PROPERTY(QString themeCustomAccent READ themeCustomAccent NOTIFY themeChanged)
    Q_PROPERTY(QString themeCustomText READ themeCustomText NOTIFY themeChanged)
    Q_PROPERTY(QString hubWallpaperPath READ hubWallpaperPath NOTIFY themeChanged)
    Q_PROPERTY(QString editorWallpaperPath READ editorWallpaperPath NOTIFY themeChanged)
    Q_PROPERTY(double wallpaperOpacity READ wallpaperOpacity NOTIFY themeChanged)
    Q_PROPERTY(double wallpaperBlur READ wallpaperBlur NOTIFY themeChanged)
    Q_PROPERTY(double wallpaperDim READ wallpaperDim NOTIFY themeChanged)

public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    void setThumbnailProvider(ThumbnailImageProvider* provider);
    void detachThumbnailProvider();
    void setFilmstripProvider(FilmstripImageProvider* provider);
    void detachFilmstripProvider();

    QString appMode() const { return appMode_; }
    QString projectName() const { return projectName_; }
    QString currentProjectId() const { return currentProjectId_; }
    QString currentProjectPath() const { return currentProjectPath_; }
    bool isDirty() const { return isDirty_; }
    QString saveStatusText() const { return saveStatusText_; }
    bool pendingAutosaveRecovery() const { return !pendingAutosavePath_.isEmpty(); }
    QString autosaveRecoveryMessage() const { return autosaveRecoveryMessage_; }
    QString projectErrorText() const { return projectErrorText_; }
    QVariantList recentProjects() const { return recentProjects_; }
    QString defaultProjectsRoot() const { return projectStore_.defaultSaveDir(); }
    bool isExporting() const { return isExporting_; }
    QString exportStatusText() const { return exportStatusText_; }

    bool hasMedia() const { return hasMedia_; }
    QString errorMessage() const { return errorMessage_; }
    QString fileName() const { return fileName_; }
    QString filePath() const { return filePath_; }
    QString containerFormat() const { return containerFormat_; }
    QString containerDetail() const { return containerDetail_; }
    QString resolutionText() const { return resolutionText_; }
    double aspectRatio() const { return aspectRatio_; }
    QString fpsText() const { return fpsText_; }
    QString durationText() const { return durationText_; }
    QString videoCodecText() const { return videoCodecText_; }
    QString audioCodecText() const { return audioCodecText_; }
    QString bitrateText() const { return bitrateText_; }
    QString fileSizeText() const { return fileSizeText_; }

    int sequenceWidth() const { return sequenceWidth_; }
    int sequenceHeight() const { return sequenceHeight_; }
    double sequenceFps() const { return sequenceFps_; }
    double sequenceAspectRatio() const { return sequenceHeight_ > 0 ? static_cast<double>(sequenceWidth_) / static_cast<double>(sequenceHeight_) : (16.0 / 9.0); }
    QString sequencePreset() const { return sequencePreset_; }
    QString sequenceSummaryText() const;
    QString sequenceBackground() const { return sequenceBackground_; }
    double frameDurationMs() const;
    double canvasAspectRatio() const { return previewMode_ == QStringLiteral("program") ? sequenceAspectRatio() : aspectRatio_; }
    int filmstripRevision() const { return filmstripRevision_; }

    QString activePane() const { return activePane_; }
    QString previewMode() const { return previewMode_; }
    QString previewQuality() const { return previewQuality_; }
    double previewScale() const;
    bool fxBypass() const { return fxBypass_; }
    bool skipMotionBlurPreview() const { return skipMotionBlurPreview_; }
    bool ramPreviewRunning() const { return ramPreviewRunning_; }
    int ramPreviewProgress() const { return ramPreviewProgress_; }
    int ramPreviewFrameCount() const { return static_cast<int>(ramPreviewCache_.size()); }
    QString previewErrorText() const { return previewErrorText_; }
    QString editTool() const { return editTool_; }
    QString previewDrawMode() const { return previewDrawMode_; }

    QVariantList mediaBinItems() const;
    QVariantList mediaFolders() const;
    int selectedBinIndex() const { return selectedBinIndex_; }
    QVariantList selectedBinIndices() const;
    int selectedBinCount() const { return static_cast<int>(selectedBinIndices_.size()); }
    TimelineModel* timelineModel() { return &timelineModel_; }

    int selectedClipTrack() const;
    bool selectedClipIsAudio() const;
    bool selectedClipLinked() const;
    QString selectedClipStartText() const;
    QString selectedClipDurationText() const;
    QString selectedClipName() const;
    double selectedClipScale() const;
    double selectedClipOffsetX() const;
    double selectedClipOffsetY() const;
    double selectedClipOpacity() const;
    double selectedClipVolume() const;
    double selectedClipFadeInPct() const;
    double selectedClipFadeOutPct() const;
    QString selectedClipFadeSummaryText() const;
    double selectedClipAspectRatio() const;
    bool selectedClipVisibleAtPlayhead() const;
    bool selectedClipIsText() const;
    QString selectedClipText() const;
    QString selectedClipFontFamily() const;
    int selectedClipFontSize() const;
    bool selectedClipFontBold() const;
    bool selectedClipFontItalic() const;
    double selectedClipLetterSpacing() const;
    double selectedClipLineHeight() const;
    QStringList availableFonts() const;
    QString selectedClipTextColor() const;
    QString selectedClipOutlineColor() const;
    int selectedClipOutlineWidth() const;
    QString selectedClipBgColor() const;
    int selectedClipTextAlign() const;
    bool selectedClipIsShape() const;
    QString selectedClipShapeType() const;
    double selectedClipShapeWidth() const;
    double selectedClipShapeHeight() const;
    double selectedClipCornerRadius() const;
    int selectedClipPolygonSides() const;
    QString selectedClipVectorPathData() const;
    bool selectedClipVectorClosed() const;
    double selectedClipTrimStart() const;
    double selectedClipTrimEnd() const;
    double selectedClipTrimOffset() const;
    double selectedClipScaleY() const;
    bool selectedClipScaleLinked() const;
    double selectedClipRotationDeg() const;
    double selectedClipPivotX() const;
    double selectedClipPivotY() const;
    double selectedClipOffsetZ() const;
    double selectedClipSkewX() const;
    double selectedClipSkewY() const;
    double selectedClipSpeed() const;
    bool selectedClipFlipH() const;
    bool selectedClipFlipV() const;
    QString selectedClipFillMode() const;
    QString selectedClipFillColor2() const;
    QString selectedClipFillGradientType() const;
    double selectedClipFillGradientAngle() const;
    bool selectedClipFillEnabled() const;
    bool selectedClipStrokeEnabled() const;
    QString selectedClipStrokeStyle() const;
    QString selectedClipStrokeCap() const;
    QString selectedClipStrokeJoin() const;
    QString selectedClipStrokeStartMarker() const;
    QString selectedClipStrokeEndMarker() const;
    bool selectedClipBorderEnabled() const;
    QString selectedClipBorderColor() const;
    int selectedClipBorderWidth() const;
    QString selectedClipBorderAlign() const;
    bool selectedClipShadowEnabled() const;
    QString selectedClipShadowColor() const;
    double selectedClipShadowAlpha() const;
    int selectedClipShadowBlur() const;
    double selectedClipShadowOffsetX() const;
    double selectedClipShadowOffsetY() const;
    QString selectedClipBlendMode() const;
    bool selectedClipIsNull() const;
    bool selectedClipIsCamera() const;
    int selectedClipParentId() const;
    QString selectedClipMaskMode() const;
    int selectedClipGroupId() const;
    QVariantList parentCandidateLayers() const;
    QVariantList rigLayers() const;
    QVariantList selectedClipEffects() const;
    bool selectedClipLayerVisible() const;
    bool selectedClipLayerLocked() const;
    bool selectedClipLayerMuted() const;
    int selectedClipNativeWidth();
    int selectedClipNativeHeight();
    QVariantList orderedLayerIds() const;
    QVariantMap selectedClipWorldTransform() const;
    QVariantList selectedClipsOverlay();
    QString selectedClipTypeName() const;
    int selectedClipLayerNumber() const;
    int waveformRevision() const { return waveformRevision_; }
    bool hasCopiedEasing() const { return !copiedEasing_.isEmpty(); }
    bool hasCopiedEffects() const { return !copiedEffects_.empty(); }
    bool hasCopiedStyle() const { return copiedLayerStyle_.has_value(); }

    qint64 positionMs() const;
    QString positionText() const;
    qint64 activeDurationMs() const;
    QString activeDurationText() const;
    bool isPlaying() const { return isPlaying_; }
    bool canPlay() const;
    double playbackRate() const { return playbackRate_; }

    QString encoderBackend() const { return encoderBackend_; }
    QString decoderBackend() const { return decoderBackend_; }
    QString fxBackendName() const { return fxBackendName_; }
    bool nvencReady() const { return nvencReady_; }
    QString encoderDetail() const { return encoderDetail_; }
    QString gpuAdapterName() const { return gpuAdapterName_; }
    QString renderBackendName() const { return renderBackendName_; }
    QString audioBackendName() const { return audioBackendName_; }

    QString appVersion() const { return QStringLiteral("1.2.0-tester"); }
    bool hwDecodeEnabled() const { return hwDecodeEnabled_; }
    bool gpuEffectsEnabled() const { return gpuEffectsEnabled_; }
    bool autoSaveEnabled() const { return autoSaveEnabled_; }
    int autoSaveIntervalSec() const { return autoSaveIntervalSec_; }
    bool autoCheckUpdates() const { return autoCheckUpdates_; }
    QString cacheStatusText() const { return cacheStatusText_; }

    QString updateCheckState() const { return updateCheckState_; }
    bool updateAvailable() const { return updateAvailable_; }
    QString latestReleaseTag() const { return latestReleaseTag_; }
    QString latestReleaseUrl() const { return latestReleaseUrl_; }
    QString updateStatusText() const { return updateStatusText_; }

    QVariantList selectedKeyframesVariant() const;
    int selectedKeyframeCount() const { return static_cast<int>(selectedKeyframes_.size()); }

    QVariantMap hardwareReport() const { return hardwareReport_; }
    bool hardwareCheckRunning() const { return hardwareCheckRunning_; }
    bool hardwareCheckDone() const { return hardwareCheckDone_; }
    bool shouldShowHardwareCheck() const { return !hardwareCheckDone_; }

    QString themePreset() const { return themePreset_; }
    QString themeCustomCanvas() const { return themeCustomCanvas_; }
    QString themeCustomSurface() const { return themeCustomSurface_; }
    QString themeCustomAccent() const { return themeCustomAccent_; }
    QString themeCustomText() const { return themeCustomText_; }
    QString hubWallpaperPath() const { return hubWallpaperPath_; }
    QString editorWallpaperPath() const { return editorWallpaperPath_; }
    double wallpaperOpacity() const { return wallpaperOpacity_; }
    double wallpaperBlur() const { return wallpaperBlur_; }
    double wallpaperDim() const { return wallpaperDim_; }

    Q_INVOKABLE QString formatTimecode(qint64 ms) const;
    Q_INVOKABLE QString formatRulerTimecode(qint64 ms, bool includeHours, bool includeFrames) const;
    Q_INVOKABLE void refreshProjectList();
    Q_INVOKABLE void setDefaultProjectsRoot(const QUrl& folderUrl);
    Q_INVOKABLE bool createNewProject(
        const QString& name,
        int width,
        int height,
        double fps,
        const QString& background = QStringLiteral("#000000"),
        const QString& saveDir = QString(),
        bool rememberDefault = false);
    Q_INVOKABLE bool openProjectFile(const QString& projectFilePath);
    Q_INVOKABLE bool openProjectUrl(const QUrl& projectFileUrl);
    Q_INVOKABLE bool saveCurrentProject();
    Q_INVOKABLE bool saveCurrentProjectAs(const QUrl& targetFileUrl);
    Q_INVOKABLE void acceptAutosaveRecovery();
    Q_INVOKABLE void discardAutosaveRecovery();
    Q_INVOKABLE void goHome();
    Q_INVOKABLE bool renameHubProject(const QString& projectId, const QString& newName);
    Q_INVOKABLE bool duplicateHubProject(const QString& projectId);
    Q_INVOKABLE bool deleteHubProject(const QString& projectId, bool deleteFiles = true);
    Q_INVOKABLE void exportHubProject(const QString& projectId, const QUrl& targetDirUrl, bool portableBundle);
    Q_INVOKABLE void openProjectFolder(const QString& projectId);
    Q_INVOKABLE bool relinkMediaItem(int index, const QUrl& newFileUrl);
    Q_INVOKABLE void flushBeforeExit();
    Q_INVOKABLE void setSequencePreset(const QString& preset);
    Q_INVOKABLE bool setSequenceSettings(int width, int height, double fps, const QString& background = QString());
    Q_INVOKABLE int sourceIdForPath(const QString& localPath) const;
    Q_INVOKABLE QString filmstripUrlForKey(const QString& key) const;
    Q_INVOKABLE void requestFilmstripTiles(const QVariantList& requests);
    Q_INVOKABLE QVariantList waveformBars(int sourceId, qint64 inMs, qint64 durationMs, int barCount) const;
    Q_INVOKABLE QVariantList clipVolumeEnvelope(int clipId, double visRelStartMs, double visDurMs, int sampleCount = 32) const;

    Q_INVOKABLE void setActivePane(const QString& pane);
    Q_INVOKABLE void setPreviewMode(const QString& mode);
    Q_INVOKABLE void setPreviewQuality(const QString& quality);
    Q_INVOKABLE void setFxBypass(bool bypass);
    Q_INVOKABLE void setSkipMotionBlurPreview(bool skip);
    Q_INVOKABLE void renderRamPreview();
    Q_INVOKABLE void clearRamPreview();
    Q_INVOKABLE void setEditTool(const QString& tool);
    Q_INVOKABLE void setPreviewDrawMode(const QString& mode);
    Q_INVOKABLE void deleteActiveSelection();
    Q_INVOKABLE void rippleDeleteSelected();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void copySelectedClip();
    Q_INVOKABLE void pasteAtPlayhead();
    Q_INVOKABLE void duplicateSelectedClip();
    Q_INVOKABLE void selectTimelineLayer(int clipId, bool ctrlHeld, bool shiftHeld);

    Q_INVOKABLE void openFileUrl(const QUrl& fileUrl);
    Q_INVOKABLE void openFilePath(const QString& localPath);
    Q_INVOKABLE void selectBinItem(int index);
    Q_INVOKABLE void selectBinItemEx(int index, bool ctrlHeld, bool shiftHeld);
    Q_INVOKABLE void selectAllBinItems();
    Q_INVOKABLE void setSelectedBinIndices(const QVariantList& indices);
    Q_INVOKABLE void removeBinItem(int index);
    Q_INVOKABLE void removeSelectedBinItems();
    Q_INVOKABLE void clearMedia();
    Q_INVOKABLE QString createMediaFolder(const QString& name);
    Q_INVOKABLE bool renameMediaFolder(const QString& folderId, const QString& newName);
    Q_INVOKABLE bool deleteMediaFolder(const QString& folderId);
    Q_INVOKABLE bool moveBinItemsToFolder(const QVariantList& indices, const QString& folderId);

    Q_INVOKABLE void addBinItemToTimeline(int index);
    Q_INVOKABLE void addSelectedBinItemsToTimeline();
    Q_INVOKABLE void addPathToTimelineAt(const QString& localPath, int trackIndex, qint64 startMs);
    Q_INVOKABLE void addPathsToTimelineAt(const QStringList& localPaths, int trackIndex, qint64 startMs);
    Q_INVOKABLE void dropExternalUrlsToTimelineAt(const QList<QUrl>& urls, int trackIndex, qint64 startMs);
    Q_INVOKABLE void addAudioPathToTimelineAt(const QString& localPath, int audioTrackIndex, qint64 startMs);
    Q_INVOKABLE void dropExternalUrlsToAudioTrackAt(const QList<QUrl>& urls, int audioTrackIndex, qint64 startMs);
    int selectedKeyframeClipId() const { return selectedKfClipId_; }
    qint64 selectedKeyframeRelMs() const { return selectedKfRelMs_; }
    Q_INVOKABLE void unlinkSelectedClip();
    Q_INVOKABLE void linkSelectedClips();
    Q_INVOKABLE void toggleLinkSelectedClips();
    Q_INVOKABLE void selectKeyframe(int clipId, qint64 relMs, int activeGroup = 0);
    Q_INVOKABLE void toggleSelectKeyframe(int clipId, qint64 relMs, int activeGroup = 0);
    Q_INVOKABLE bool isKeyframeSelected(int clipId, qint64 relMs) const;
    Q_INVOKABLE bool moveSelectedKeyframesBy(qint64 deltaMs);
    Q_INVOKABLE void clearSelectedKeyframe();
    Q_INVOKABLE void addAudioTrack();
    Q_INVOKABLE void removeAudioTrack(int trackIndex);
    Q_INVOKABLE void toggleAudioTrackMuted(int trackIndex);
    Q_INVOKABLE void moveTimelineClip(int clipId, int targetTrackIndex, qint64 targetStartMs);
    Q_INVOKABLE void trimTimelineClipLeft(int clipId, qint64 newStartMs);
    Q_INVOKABLE void trimTimelineClipRight(int clipId, qint64 newEndMs);
    Q_INVOKABLE void splitAtPlayhead();
    Q_INVOKABLE void splitClipByIdAt(int clipId, qint64 posMs);
    Q_INVOKABLE void splitAndDeleteLeft(int clipId = -1, bool ripple = false);
    Q_INVOKABLE void splitAndDeleteRight(int clipId = -1, bool ripple = false);
    Q_INVOKABLE void splitAndDeleteAtPlayhead(bool deleteLeft, bool ripple = false);
    Q_INVOKABLE int freezeFrameAtPlayhead(int clipId = -1);
    Q_INVOKABLE int extractAudioFromClip(int clipId = -1);
    Q_INVOKABLE void setSelectedClipTransform(double scale, double offsetX, double offsetY, double opacity, double volume, bool recordUndo = true);
    Q_INVOKABLE void setClipVolumeById(int clipId, double volume, bool recordUndo = true);
    Q_INVOKABLE void setSelectedClipFadePcts(double fadeInPct, double fadeOutPct, bool recordUndo = true);
    Q_INVOKABLE int addTextClipAtPlayhead(const QString& initialText = QStringLiteral("Title"));
    Q_INVOKABLE void setSelectedClipText(const QString& textContent, const QString& fontFamily, int fontSize, bool fontBold, const QString& textColor, const QString& outlineColor, int outlineWidth, const QString& bgColor, int textAlign, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedClipTypography(bool fontItalic, double letterSpacing, double lineHeight, bool recordUndo = true);
    Q_INVOKABLE QString importCustomFont(const QUrl& fileUrl);
    Q_INVOKABLE bool exportCurrentFramePng(const QUrl& targetFileUrl);
    Q_INVOKABLE int addShapeClipAtPlayhead(const QString& shapeType = QStringLiteral("roundedRect"));
    Q_INVOKABLE int addVectorClipAtPlayhead(
        const QString& shapeType,
        const QString& pathData,
        bool closed,
        double offsetX,
        double offsetY,
        const QString& fillMode,
        const QString& fillColor,
        const QString& strokeColor,
        int strokeWidth);
    Q_INVOKABLE int addNullLayerAtPlayhead();
    Q_INVOKABLE int addCameraLayerAtPlayhead();
    Q_INVOKABLE bool setSelectedLayerParent(int parentClipId);
    Q_INVOKABLE bool setSelectedLayerMaskMode(const QString& maskMode);
    Q_INVOKABLE int groupSelectedLayers(bool asMaskGroup = false);
    Q_INVOKABLE bool ungroupSelectedLayers();
    Q_INVOKABLE bool moveLayerOrder(int clipId, int delta);
    Q_INVOKABLE bool setLayerOrderTo(int clipId, int targetVisualIndex);
    Q_INVOKABLE bool setLayerVisible(int clipId, bool visible);
    Q_INVOKABLE bool setLayerLocked(int clipId, bool locked);
    Q_INVOKABLE bool setLayerMuted(int clipId, bool muted);
    Q_INVOKABLE bool moveLayerStart(int clipId, qint64 targetStartMs);
    Q_INVOKABLE bool trimLayerLeft(int clipId, qint64 newStartMs);
    Q_INVOKABLE bool trimLayerRight(int clipId, qint64 newEndMs);
    Q_INVOKABLE bool setSelectedLayerTransform(double scaleX, double scaleY, bool scaleLinked, double offsetX, double offsetY, double rotationDeg, double pivotX, double pivotY, double opacity, const QString& blendMode, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerExtraTransform(double offsetZ, double skewX, double skewY, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedClipSpeed(double speed, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerStyle(bool fillEnabled, const QString& fillColor, bool strokeEnabled, const QString& outlineColor, int outlineWidth, bool shadowEnabled, const QString& shadowColor, int shadowBlur, double shadowOffsetX, double shadowOffsetY, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerFill(const QString& fillMode, const QString& fillColor, const QString& fillColor2, const QString& gradientType, double gradientAngle, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerStroke(bool enabled, const QString& color, int width, const QString& style, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerStrokeStyleEx(const QString& cap, const QString& join, const QString& startMarker, const QString& endMarker, bool recordUndo = true);
    Q_INVOKABLE bool moveSelectedLayersBy(double dx, double dy, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerBorder(bool enabled, const QString& color, int width, const QString& align, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerShadow(bool enabled, const QString& color, double alpha, int blur, double offsetX, double offsetY, bool recordUndo = true);
    Q_INVOKABLE bool replaceSelectedClipMedia(const QUrl& fileUrl);
    Q_INVOKABLE bool setSelectedLayerShape(const QString& shapeType, double width, double height, double cornerRadius, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerPolygonSides(int sides, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerVectorPath(const QString& pathData, bool closed, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerTrimPath(double trimStart, double trimEnd, double trimOffset, bool recordUndo = true);
    Q_INVOKABLE bool flipLayer(int clipId, bool horizontal);
    Q_INVOKABLE bool fillLayerToCanvas(int clipId, bool stretch = false);
    Q_INVOKABLE QVariantList effectCategories() const;
    Q_INVOKABLE QVariantList effectCatalog() const;
    Q_INVOKABLE void addSelectedLayerEffect(const QString& type);
    Q_INVOKABLE bool removeSelectedLayerEffect(int effectId);
    Q_INVOKABLE bool setSelectedLayerEffectEnabled(int effectId, bool enabled);
    Q_INVOKABLE bool moveSelectedLayerEffectOrder(int effectId, int delta);
    Q_INVOKABLE bool setSelectedLayerEffectParams(int effectId, double param1, double param2, bool recordUndo = true);
    Q_INVOKABLE bool setSelectedLayerEffectParamsEx(int effectId, double param1, double param2, double param3, double param4, const QString& colorParam, bool recordUndo = true);
    Q_INVOKABLE bool crossDissolveSelectedWithPrevious(qint64 overlapMs = 500);
    Q_INVOKABLE bool toggleSelectedKeyframe(const QString& propName);
    Q_INVOKABLE bool selectedHasKeyframeAt(const QString& propName) const;
    Q_INVOKABLE bool selectedHasAnyKeyframe(const QString& propName) const;
    Q_INVOKABLE void jumpSelectedPrevKeyframe(const QString& propName);
    Q_INVOKABLE void jumpSelectedNextKeyframe(const QString& propName);
    Q_INVOKABLE QVariantMap selectedKeyframeEasing(const QString& propName) const;
    Q_INVOKABLE bool setSelectedKeyframeEasing(
        const QString& propName,
        double x1,
        double y1,
        double x2,
        double y2);
    Q_INVOKABLE bool setSelectedKeyframeEasingSpec(
        const QString& propName,
        const QString& easeType,
        double x1,
        double y1,
        double x2,
        double y2,
        double p1,
        double p2,
        bool reversed);
    Q_INVOKABLE bool copyKeyframeEasing(const QString& propName);
    Q_INVOKABLE bool pasteKeyframeEasing(const QString& propName);
    Q_INVOKABLE bool pasteKeyframeEasingToAll(const QString& propName);
    Q_INVOKABLE bool copySelectedEffects();
    Q_INVOKABLE bool pasteEffectsToSelected();
    Q_INVOKABLE bool copySelectedLayerStyle();
    Q_INVOKABLE bool pasteLayerStyleToSelected();
    Q_INVOKABLE bool toggleMarkerAtPlayhead();
    Q_INVOKABLE bool removeMarkerById(int markerId);
    Q_INVOKABLE void jumpToPrevMarker();
    Q_INVOKABLE void jumpToNextMarker();
    Q_INVOKABLE QVariantList evalEasingPreview(
        const QString& easeType,
        double x1,
        double y1,
        double x2,
        double y2,
        double p1,
        double p2,
        bool reversed,
        int samples = 64) const;
    Q_INVOKABLE bool moveLayerKeyframeTime(int clipId, qint64 oldRelMs, qint64 newRelMs);
    Q_INVOKABLE QVariantMap loadWorkspaceLayout() const;
    Q_INVOKABLE void saveWorkspaceLayout(const QVariantMap& layout);
    Q_INVOKABLE void resetSelectedClipProp(const QString& propName);
    Q_INVOKABLE void resetSelectedClipTransform();
    Q_INVOKABLE void addTimelineTrack();
    Q_INVOKABLE void removeTimelineTrack(int trackIndex);
    Q_INVOKABLE void removeSelectedClip();
    Q_INVOKABLE void clearTimeline();

    Q_INVOKABLE void seekToMs(qint64 posMs);
    Q_INVOKABLE void jumpToStart();
    Q_INVOKABLE void jumpToEnd();
    Q_INVOKABLE void jumpToPrevClipEdge();
    Q_INVOKABLE void jumpToNextClipEdge();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void stopPlayback();
    Q_INVOKABLE void shuttleReverse();
    Q_INVOKABLE void shuttlePause();
    Q_INVOKABLE void shuttleForward();
    Q_INVOKABLE void stepFrames(int deltaFrames);
    Q_INVOKABLE void toggleMuteActive();

    Q_INVOKABLE void attachPreviewItem(QObject* item);
    Q_INVOKABLE void reprobeHardware();
    Q_INVOKABLE void setHwDecodeEnabled(bool enabled);
    Q_INVOKABLE void setGpuEffectsEnabled(bool enabled);
    Q_INVOKABLE void setAutoSaveEnabled(bool enabled);
    Q_INVOKABLE void setAutoSaveIntervalSec(int seconds);
    Q_INVOKABLE void setAutoCheckUpdates(bool enabled);
    Q_INVOKABLE void clearRenderCache();
    Q_INVOKABLE void checkForUpdates(bool userInitiated = false);
    Q_INVOKABLE void openLatestReleasePage();

    Q_INVOKABLE void runHardwareCheck(bool includeBenchmark = true);
    Q_INVOKABLE void applyRecommendedHardwareSettings();
    Q_INVOKABLE void dismissHardwareCheck();

    Q_INVOKABLE void setThemePreset(const QString& preset);
    Q_INVOKABLE void setThemeCustomColor(const QString& role, const QString& hex);
    Q_INVOKABLE void resetThemeToPreset();
    Q_INVOKABLE void setHubWallpaper(const QUrl& url);
    Q_INVOKABLE void clearHubWallpaper();
    Q_INVOKABLE void setEditorWallpaper(const QUrl& url);
    Q_INVOKABLE void clearEditorWallpaper();
    Q_INVOKABLE void setWallpaperParams(double opacity, double blur, double dim);
    Q_INVOKABLE void syncWindowTitleBarColor(const QString& bgHex, bool isDark);

signals:
    void appModeChanged();
    void projectChanged();
    void projectListChanged();
    void exportStatusChanged();
    void saveStateChanged();
    void autosaveRecoveryChanged();
    void mediaChanged();
    void sequenceChanged();
    void sequenceSettingsChanged();
    void filmstripRevisionChanged();
    void focusChanged();
    void previewModeChanged();
    void previewQualityChanged();
    void previewOptionsChanged();
    void ramPreviewChanged();
    void previewStatusChanged();
    void editToolChanged();
    void previewDrawModeChanged();
    void mediaBinChanged();
    void mediaFoldersChanged();
    void selectedClipInfoChanged();
    void selectedKeyframeChanged();
    void playbackChanged();
    void waveformRevisionChanged();
    void availableFontsChanged();
    void selectedClipOverlayChanged();
    void hardwareChanged();
    void preferencesChanged();
    void updateStatusChanged();
    void hardwareCheckChanged();
    void themeChanged();

private:
    static constexpr int kMaxTracks = cernia::timeline::LiveTrackFlags::kMaxTracks;

    struct CachedTrackFrame {
        QImage image;
        uint64_t frameId = 0;
    };
    struct CachedTextFrame {
        cernia::media::TextRenderSpec spec;
        QImage image;
        uint64_t frameId = 0;
        double centerShiftX = 0.0;
        double centerShiftY = 0.0;
        double logicalW = 0.0;
        double logicalH = 0.0;
    };
    struct CachedEffectFrame {
        uint64_t srcFrameId = 0;
        std::vector<cernia::media::LayerEffect> effects;
        cernia::media::LayerStyleSpec style;
        double styleScaleFactor = 1.0;
        double expandX = 1.0;
        double expandY = 1.0;
        double contentAspect = 0.0;
        double previewScale = 1.0;
        double timeSec = -1.0;
        QImage image;
        uint64_t outFrameId = 0;
        uint64_t mbSrcFrameId = 0;
        qint64 mbPosMs = -1;
        double mbScale = 1.0;
        QImage mbImage;
        uint64_t mbOutFrameId = 0;
    };

    cernia::media::FrameDecoder& ensureClipDecoder(int key);
    QImage cachedStaticImage(const QString& sourcePath);
    const CachedTextFrame& ensureVectorFrame(const TimelineClip& clip);
    std::optional<TimelineClip> evaluatedSelectedClip() const;
    int ensureBinEntry(const QString& localPath, bool selectAdded);
    void applyInspectorFromBinIndex(int index);
    void maybeAdoptSequenceFps(double fps);
    void setPreviewError(const QString& text);
    qint64 safeSeekMs(qint64 targetMs, qint64 durationMs, double fps) const;
    void refreshScrubPreview();
    void pushProgramLayersToPreview();
    void clearPreview(const QString& errorText = {});
    void startForwardPlayback(double rate, qint64 explicitStartMs = -1);
    void resyncLivePlayback();
    void pauseInternal(bool refreshFrame);
    void onPlaybackTick();
    void markDirty();
    bool writeAutosaveBackup();
    void removeAutosaveBackup(const QString& projectFilePath);
    bool loadDocumentIntoEditor(const cernia::project::ProjectDocument& doc, const QString& projectFilePath, bool fromAutosave);
    void teardownEditorSession();
    void savePosterForCurrentProject(const QString& projectFilePath, const QString& posterFile);
    cernia::project::ProjectDocument buildCurrentDocument() const;

    QString appMode_ = QStringLiteral("hub");
    QString projectName_ = QStringLiteral("Untitled Project");
    QString currentProjectId_;
    QString currentProjectPath_;
    QString currentCreatedAt_;
    QString currentPosterFile_ = QStringLiteral("poster.jpg");
    bool isDirty_ = false;
    bool loadingProject_ = false;
    bool isExporting_ = false;
    QString exportStatusText_;
    std::thread exportThread_;
    QString saveStatusText_;
    QString pendingAutosavePath_;
    QString pendingAutosaveMainPath_;
    QString autosaveRecoveryMessage_;
    QString projectErrorText_;
    QVariantList recentProjects_;
    cernia::project::ProjectStore projectStore_;
    QTimer autoSaveTimer_;

    bool hasMedia_ = false;
    QString errorMessage_;
    QString fileName_;
    QString filePath_;
    QString containerFormat_ = QStringLiteral("-");
    QString containerDetail_;
    QString resolutionText_ = QStringLiteral("-");
    double aspectRatio_ = 16.0 / 9.0;
    double selectedFps_ = 30.0;
    QString fpsText_ = QStringLiteral("-");
    qint64 selectedDurationMs_ = 0;
    QString durationText_ = QStringLiteral("00:00:00:00");
    QString videoCodecText_ = QStringLiteral("-");
    QString audioCodecText_ = QStringLiteral("-");
    QString bitrateText_ = QStringLiteral("-");
    QString fileSizeText_ = QStringLiteral("-");

    int sequenceWidth_ = 1920;
    int sequenceHeight_ = 1080;
    double sequenceFps_ = 30.0;
    QString sequenceBackground_ = QStringLiteral("#000000");
    QString sequencePreset_ = QStringLiteral("16:9");
    bool sequenceFpsAutoSet_ = false;

    QString activePane_ = QStringLiteral("mediaBin");
    QString previewMode_ = QStringLiteral("source");
    QString previewQuality_ = QStringLiteral("full");
    bool fxBypass_ = false;
    bool skipMotionBlurPreview_ = false;
    std::map<qint64, QImage> ramPreviewCache_;
    bool ramPreviewRunning_ = false;
    int ramPreviewProgress_ = 0;
    qint64 ramPreviewStartMs_ = 0;
    int ramPreviewTotalFrames_ = 0;
    int ramPreviewDoneFrames_ = 0;
    QTimer ramPreviewTimer_;
    QString previewErrorText_;
    QString editTool_ = QStringLiteral("select");
    QString previewDrawMode_;

    std::vector<MediaBinEntry> mediaBin_;
    std::vector<cernia::project::MediaFolder> mediaFolders_;
    int nextBinOrder_ = 1;
    QVariantMap copiedEasing_;
    std::vector<cernia::media::LayerEffect> copiedEffects_;
    std::unordered_map<std::string, std::vector<cernia::timeline::Keyframe>> copiedEffectKeyframes_;
    std::optional<TimelineClip> copiedLayerStyle_;
    int nextThumbId_ = 1;
    int selectedBinIndex_ = -1;
    std::vector<int> selectedBinIndices_;
    int binSelectionAnchor_ = -1;
    int selectedKfClipId_ = -1;
    qint64 selectedKfRelMs_ = -1;
    int selectedKfGroup_ = 0;
    struct SelectedKfItem {
        int clipId = -1;
        qint64 relMs = -1;
        int group = 0;
    };
    std::vector<SelectedKfItem> selectedKeyframes_;
    ThumbnailImageProvider* thumbnailProvider_ = nullptr;
    FilmstripImageProvider* filmstripProvider_ = nullptr;
    int filmstripRevision_ = 0;
    uint64_t filmstripBatchGen_ = 0;
    QTimer filmstripNotifyTimer_;

    TimelineModel timelineModel_;
    QPointer<VideoPreviewItem> previewItem_;

    std::shared_ptr<std::atomic<uint64_t>> sharedFrameId_ = std::make_shared<std::atomic<uint64_t>>(1);
    std::unordered_map<int, std::unique_ptr<cernia::media::FrameDecoder>> clipDecoders_;
    std::unordered_map<int, uint64_t> activeScrubGens_;
    std::unordered_map<int, uint64_t> activePlaybackGens_;
    std::unordered_map<int, CachedTrackFrame> cachedClipFrames_;
    std::unordered_map<int, CachedTextFrame> cachedTextFrames_;
    std::unordered_map<int, CachedEffectFrame> cachedEffectFrames_;
    std::unordered_map<QString, QImage> cachedStaticImages_;
    std::unique_ptr<cernia::exporter::ExportCompositor> previewBlendCompositor_;
    int previewBlendSeqWidth_ = 0;
    int previewBlendSeqHeight_ = 0;
    QString previewBlendBackground_;
    std::vector<int> lastProgramClipIds_;
    QTimer vectorRefreshTimer_;
    bool throttleVectorRefresh_ = false;

    bool isPlaying_ = false;
    double playbackRate_ = 0.0;
    bool usingAudioClock_ = false;
    qint64 sourcePositionMs_ = 0;

    cernia::audio::WasapiAudioOutput audioOutput_;
    cernia::media::AudioMixerEngine audioMixer_;
    cernia::media::ThumbnailWorker thumbnailWorker_;
    cernia::media::FilmstripWorker filmstripWorker_;
    cernia::media::WaveformWorker waveformWorker_;
    std::unordered_map<int, std::vector<float>> waveformPeaks_;
    int waveformRevision_ = 0;

    QTimer playbackTimer_;
    std::chrono::steady_clock::time_point playStartClock_{};
    qint64 playStartPosMs_ = 0;

    QString encoderBackend_ = QStringLiteral("CPU");
    QString decoderBackend_ = QStringLiteral("CPU");
    QString fxBackendName_ = QStringLiteral("CPU (Multi-Thread)");
    bool nvencReady_ = false;
    QString encoderDetail_;
    QString gpuAdapterName_;
    QString renderBackendName_;
    QString audioBackendName_;

    bool hwDecodeEnabled_ = true;
    bool gpuEffectsEnabled_ = true;
    bool autoSaveEnabled_ = true;
    int autoSaveIntervalSec_ = 5;
    bool autoCheckUpdates_ = true;
    QString cacheStatusText_;

    QNetworkAccessManager updateNam_;
    QString updateCheckState_ = QStringLiteral("idle");
    bool updateAvailable_ = false;
    QString latestReleaseTag_;
    QString latestReleaseUrl_;
    QString updateStatusText_;

    QVariantMap hardwareReport_;
    bool hardwareCheckRunning_ = false;
    bool hardwareCheckDone_ = false;

    QString themePreset_ = QStringLiteral("obsidian");
    QString themeCustomCanvas_;
    QString themeCustomSurface_;
    QString themeCustomAccent_;
    QString themeCustomText_;
    QString hubWallpaperPath_;
    QString editorWallpaperPath_;
    double wallpaperOpacity_ = 0.24;
    double wallpaperBlur_ = 6.0;
    double wallpaperDim_ = 0.55;

    cernia::render::D3DRenderStub renderer_;
};

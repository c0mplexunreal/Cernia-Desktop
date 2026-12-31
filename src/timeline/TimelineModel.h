#pragma once

#include "timeline/LiveTrackFlags.h"
#include "timeline/KeyframeTrack.h"
#include "media/LayerEffectProcessor.h"

#include <QAbstractListModel>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

struct TimelineClip {
    int id = 0;
    int trackIndex = 0;
    QString sourcePath;
    QString fileName;
    qint64 startMs = 0;
    qint64 inMs = 0;
    qint64 outMs = 0;
    qint64 durationMs = 0;
    qint64 sourceDurationMs = 0;
    double aspectRatio = 16.0 / 9.0;
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double opacity = 1.0;
    double volume = 1.0;
    qint64 fadeInMs = 0;
    qint64 fadeOutMs = 0;
    bool missing = false;
    bool isAudio = false;
    bool isText = false;
    int linkGroupId = 0;
    QString textContent = QStringLiteral("Title");
    QString fontFamily = QStringLiteral("Segoe UI");
    int fontSize = 64;
    bool fontBold = true;
    bool fontItalic = false;
    double letterSpacing = 0.0;
    double lineHeight = 1.18;
    QString textColor = QStringLiteral("#ffffff");
    QString outlineColor = QStringLiteral("#000000");
    int outlineWidth = 4;
    QString bgColor = QStringLiteral("transparent");
    int textAlign = 1;
    int layerOrder = 0;
    bool layerVisible = true;
    bool layerLocked = false;
    bool layerMuted = false;
    bool isShape = false;
    QString shapeType = QStringLiteral("roundedRect");
    double shapeWidth = 360.0;
    double shapeHeight = 360.0;
    double cornerRadius = 32.0;
    int polygonSides = 6;
    QString vectorPathData;
    bool vectorClosed = true;
    double trimStart = 0.0;
    double trimEnd = 1.0;
    double trimOffset = 0.0;
    double scaleY = 1.0;
    bool scaleLinked = true;
    double rotationDeg = 0.0;
    double pivotX = 0.0;
    double pivotY = 0.0;
    double offsetZ = 0.0;
    double skewX = 0.0;
    double skewY = 0.0;
    double speed = 1.0;
    bool flipH = false;
    bool flipV = false;
    bool fillEnabled = true;
    bool strokeEnabled = true;
    bool shadowEnabled = false;
    QString shadowColor = QStringLiteral("#99000000");
    int shadowBlur = 12;
    double shadowOffsetX = 6.0;
    double shadowOffsetY = 6.0;
    QString fillMode = QStringLiteral("default");
    QString fillColor2 = QStringLiteral("#71717a");
    QString fillGradientType = QStringLiteral("linear");
    double fillGradientAngle = 90.0;
    QString strokeStyle = QStringLiteral("square");
    QString strokeCap = QStringLiteral("square");
    QString strokeJoin = QStringLiteral("miter");
    QString strokeStartMarker = QStringLiteral("none");
    QString strokeEndMarker = QStringLiteral("none");
    bool borderEnabled = false;
    QString borderColor = QStringLiteral("#ffffff");
    int borderWidth = 4;
    QString borderAlign = QStringLiteral("inside");
    double shadowAlpha = 0.6;
    QString blendMode = QStringLiteral("normal");
    int parentClipId = -1;
    bool isNull = false;
    bool isCamera = false;
    QString maskMode = QStringLiteral("none");
    int groupId = 0;
    bool groupMask = false;
    std::vector<cernia::media::LayerEffect> effects;
    int nextEffectId = 1;
    std::unordered_map<std::string, std::vector<cernia::timeline::Keyframe>> keyframes;

    bool hasKeyframes() const { return !keyframes.empty(); }
    bool hasActiveEffects() const { return cernia::media::hasEnabledEffects(effects); }
    bool hasVectorStyleKeyframes() const {
        for (const auto& entry : keyframes) {
            if (!entry.second.empty() && cernia::timeline::isVectorStyleKeyframeProp(entry.first)) return true;
        }
        return false;
    }
};

TimelineClip evaluateClipAt(const TimelineClip& clip, qint64 timelineMs);
qint64 integrateClipSourceMs(const TimelineClip& clip, qint64 timelineMs);
TimelineClip resolveLayerWorldTransform(const std::vector<TimelineClip>& allClips, const TimelineClip& evalClip, qint64 timelineMs);
void applyCameraTransform(TimelineClip& worldClip, const TimelineClip& evalCamera);

struct TimelineMarker {
    int id = 0;
    qint64 timeMs = 0;
    QString label;
    QString color = QStringLiteral("#ef4444");
    bool operator==(const TimelineMarker&) const = default;
};

struct TrackState {
    bool visible = true;
    bool muted = false;
    bool solo = false;
};

struct ActiveClipLookup {
    bool found = false;
    int clipId = -1;
    int trackIndex = -1;
    QString sourcePath;
    qint64 localPtsMs = 0;
    double aspectRatio = 16.0 / 9.0;
    bool audioMuted = false;
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double opacity = 1.0;
    double volume = 1.0;
    bool missing = false;
    bool isText = false;
    int layerOrder = 0;
    bool isShape = false;
    double scaleY = 1.0;
    double rotationDeg = 0.0;
    double pivotX = 0.0;
    double pivotY = 0.0;
    double offsetZ = 0.0;
    double skewX = 0.0;
    double skewY = 0.0;
    double speed = 1.0;
    bool flipH = false;
    bool flipV = false;
    QString blendMode = QStringLiteral("normal");
    QString maskMode = QStringLiteral("none");
    int groupId = 0;
    bool groupMask = false;
};

struct PlaybackSegment {
    qint64 timelineStartMs = 0;
    qint64 timelineEndMs = 0;
    int clipId = -1;
    int trackIndex = -1;
    QString sourcePath;
    qint64 sourceInMs = 0;
    double aspectRatio = 16.0 / 9.0;
    bool audioMuted = false;
    double volume = 1.0;
    qint64 fadeInMs = 0;
    qint64 fadeOutMs = 0;
    qint64 clipStartMs = 0;
    qint64 clipDurationMs = 0;
    double speed = 1.0;
};

double normalizeSequenceFps(double fps);
QString formatSmpteTimecode(qint64 ms, double fps);
QString formatRulerTimecode(qint64 ms, double fps, bool includeHours, bool includeFrames);
qint64 snapMsToFrameGrid(qint64 ms, double fps);

inline double computeFadeFactor(qint64 relMs, qint64 durationMs, qint64 fadeInMs, qint64 fadeOutMs) {
    if (durationMs <= 0) return 1.0;
    const qint64 sIn = std::clamp<qint64>(fadeInMs, 0, durationMs);
    const qint64 sOut = std::clamp<qint64>(fadeOutMs, 0, durationMs);
    double f = 1.0;
    if (sIn > 0 && relMs < sIn) f = std::min(f, static_cast<double>(std::max<qint64>(0, relMs)) / static_cast<double>(sIn));
    const qint64 rem = durationMs - relMs;
    if (sOut > 0 && rem < sOut) f = std::min(f, static_cast<double>(std::max<qint64>(0, rem)) / static_cast<double>(sOut));
    return std::clamp(f, 0.0, 1.0);
}

class TimelineModel final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int logicalClipCount READ logicalClipCount NOTIFY countChanged)
    Q_PROPERTY(int trackCount READ trackCount NOTIFY trackCountChanged)
    Q_PROPERTY(int audioTrackCount READ audioTrackCount NOTIFY trackCountChanged)
    Q_PROPERTY(qint64 totalDurationMs READ totalDurationMs NOTIFY totalDurationChanged)
    Q_PROPERTY(int selectedClipId READ selectedClipId WRITE setSelectedClipId NOTIFY selectedClipIdChanged)
    Q_PROPERTY(QVariantList selectedClipIds READ selectedClipIdsVariant NOTIFY selectedClipIdChanged)
    Q_PROPERTY(int selectedClipCount READ selectedClipCount NOTIFY selectedClipIdChanged)
    Q_PROPERTY(QVariantList markers READ markersVariant NOTIFY markersChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs WRITE setPositionMs NOTIFY positionMsChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(int trackStateVersion READ trackStateVersion NOTIFY trackStateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool hasClipboard READ hasClipboard NOTIFY clipboardChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        TrackIndexRole,
        SourcePathRole,
        FileNameRole,
        StartMsRole,
        InMsRole,
        OutMsRole,
        DurationMsRole,
        SourceDurationMsRole,
        AspectRatioRole,
        ScaleRole,
        OffsetXRole,
        OffsetYRole,
        OpacityRole,
        VolumeRole,
        MissingRole,
        IsAudioRole,
        LinkGroupIdRole,
        FadeInMsRole,
        FadeOutMsRole,
        IsTextRole,
        TextContentRole,
        LayerOrderRole,
        LayerVisibleRole,
        LayerLockedRole,
        LayerMutedRole,
        IsShapeRole,
        ShapeTypeRole,
        KeyframeTimesRole,
        KeyframeEntriesRole,
        ParentClipIdRole,
        IsNullRole,
        IsCameraRole,
        MaskModeRole,
        GroupIdRole,
        GroupMaskRole,
        EffectCountRole
    };

    explicit TimelineModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(clips_.size()); }
    int logicalClipCount() const;
    int trackCount() const { return static_cast<int>(tracks_.size()); }
    int audioTrackCount() const { return static_cast<int>(audioTracks_.size()); }
    qint64 totalDurationMs() const { return totalDurationMs_; }
    int selectedClipId() const { return selectedClipId_; }
    QVariantList selectedClipIdsVariant() const;
    int selectedClipCount() const { return static_cast<int>(selectedClipIds_.size()); }
    QVariantList markersVariant() const;
    qint64 positionMs() const { return positionMs_; }
    bool isPlaying() const { return isPlaying_; }
    int trackStateVersion() const { return trackStateVersion_; }
    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }
    bool hasClipboard() const { return !clipboard_.empty(); }

    std::shared_ptr<cernia::timeline::LiveTrackFlags> liveTrackFlags() const { return liveFlags_; }

    Q_INVOKABLE int addTrack();
    Q_INVOKABLE bool removeTrack(int trackIndex);
    Q_INVOKABLE bool isTrackEmpty(int trackIndex) const;
    Q_INVOKABLE bool hasClipsOnTrack(int trackIndex) const;
    Q_INVOKABLE bool isTrackVisible(int trackIndex) const;
    Q_INVOKABLE void setTrackVisible(int trackIndex, bool visible);
    Q_INVOKABLE void toggleTrackVisible(int trackIndex);
    Q_INVOKABLE bool isTrackSolo(int trackIndex) const;
    Q_INVOKABLE void setTrackSolo(int trackIndex, bool solo);
    Q_INVOKABLE void toggleTrackSolo(int trackIndex);
    Q_INVOKABLE bool isTrackVisibleEffective(int trackIndex) const;
    Q_INVOKABLE bool hasAnySolo() const;
    Q_INVOKABLE bool isTrackMuted(int trackIndex) const;
    Q_INVOKABLE void setTrackMuted(int trackIndex, bool muted);
    Q_INVOKABLE void toggleTrackMuted(int trackIndex);
    Q_INVOKABLE int addAudioTrack();
    Q_INVOKABLE bool removeAudioTrack(int trackIndex);
    Q_INVOKABLE bool isAudioTrackEmpty(int trackIndex) const;
    Q_INVOKABLE bool hasClipsOnAudioTrack(int trackIndex) const;
    Q_INVOKABLE bool isAudioTrackMuted(int trackIndex) const;
    Q_INVOKABLE void setAudioTrackMuted(int trackIndex, bool muted);
    Q_INVOKABLE void toggleAudioTrackMuted(int trackIndex);
    Q_INVOKABLE bool isAudioTrackSolo(int trackIndex) const;
    Q_INVOKABLE void setAudioTrackSolo(int trackIndex, bool solo);
    Q_INVOKABLE void toggleAudioTrackSolo(int trackIndex);

    Q_INVOKABLE int appendClip(
        const QString& sourcePath,
        const QString& fileName,
        qint64 durationMs,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addClipAt(
        const QString& sourcePath,
        const QString& fileName,
        qint64 durationMs,
        int trackIndex,
        qint64 desiredStartMs,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addLinkedVideoAudioClip(
        const QString& sourcePath,
        const QString& fileName,
        qint64 durationMs,
        int videoTrackIndex,
        int audioTrackIndex,
        qint64 desiredStartMs,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addAudioClipAt(
        const QString& sourcePath,
        const QString& fileName,
        qint64 durationMs,
        int audioTrackIndex,
        qint64 desiredStartMs);
    Q_INVOKABLE int addTextClipAt(
        const QString& text,
        int trackIndex,
        qint64 desiredStartMs,
        qint64 durationMs = 4000,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addShapeClipAt(
        const QString& shapeType,
        qint64 desiredStartMs,
        qint64 durationMs = 4000,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addVectorClipAt(
        const QString& shapeType,
        const QString& pathData,
        bool closed,
        double offsetX,
        double offsetY,
        const QString& fillMode,
        const QString& fillColor,
        const QString& strokeColor,
        int strokeWidth,
        qint64 desiredStartMs,
        qint64 durationMs = 4000,
        double aspectRatio = 16.0 / 9.0);
    Q_INVOKABLE int addNullLayerAt(qint64 startMs, qint64 durationMs = 4000);
    Q_INVOKABLE int addCameraLayerAt(qint64 startMs, qint64 durationMs = 4000);
    Q_INVOKABLE bool setLayerParent(int clipId, int parentClipId);
    Q_INVOKABLE bool setLayerMaskMode(int clipId, const QString& maskMode);
    Q_INVOKABLE bool moveLayerOrder(int clipId, int delta);
    Q_INVOKABLE bool setLayerOrderTo(int clipId, int targetVisualIndex);
    Q_INVOKABLE bool setLayerVisible(int clipId, bool visible);
    Q_INVOKABLE bool setLayerLocked(int clipId, bool locked);
    Q_INVOKABLE bool setLayerMuted(int clipId, bool muted);
    Q_INVOKABLE bool moveLayerStart(int clipId, qint64 targetStartMs);
    Q_INVOKABLE bool trimLayerLeft(int clipId, qint64 newStartMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool trimLayerRight(int clipId, qint64 newEndMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool updateLayerTransform(
        int clipId,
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
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerExtraTransform(
        int clipId,
        double offsetZ,
        double skewX,
        double skewY,
        bool recordUndo = true);
    Q_INVOKABLE bool updateClipSpeed(int clipId, double newSpeed, bool recordUndo = true);
    Q_INVOKABLE bool updateLayerStyle(
        int clipId,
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
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerFill(
        int clipId,
        const QString& fillMode,
        const QString& fillColor,
        const QString& fillColor2,
        const QString& gradientType,
        double gradientAngle,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerStroke(
        int clipId,
        bool enabled,
        const QString& color,
        int width,
        const QString& style,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerStrokeStyleEx(
        int clipId,
        const QString& cap,
        const QString& join,
        const QString& startMarker,
        const QString& endMarker,
        bool recordUndo = true);
    Q_INVOKABLE bool moveSelectedLayersBy(
        double dx,
        double dy,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerBorder(
        int clipId,
        bool enabled,
        const QString& color,
        int width,
        const QString& align,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerShadow(
        int clipId,
        bool enabled,
        const QString& color,
        double alpha,
        int blur,
        double offsetX,
        double offsetY,
        bool recordUndo = true);
    Q_INVOKABLE bool replaceClipMediaSource(
        int clipId,
        const QString& newSourcePath,
        const QString& newFileName,
        qint64 newSourceDurationMs,
        double newAspectRatio);
    Q_INVOKABLE bool updateLayerShape(
        int clipId,
        const QString& shapeType,
        double width,
        double height,
        double cornerRadius,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerPolygonSides(
        int clipId,
        int sides,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerVectorPath(
        int clipId,
        const QString& pathData,
        bool closed,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerTrimPath(
        int clipId,
        double trimStart,
        double trimEnd,
        double trimOffset,
        bool recordUndo = true);
    Q_INVOKABLE bool flipLayer(int clipId, bool horizontal);
    Q_INVOKABLE bool fillLayerToCanvas(int clipId, int seqWidth, int seqHeight, bool stretch = false);
    Q_INVOKABLE int addLayerEffect(int clipId, const QString& type);
    Q_INVOKABLE bool removeLayerEffect(int clipId, int effectId);
    Q_INVOKABLE bool setLayerEffectEnabled(int clipId, int effectId, bool enabled);
    Q_INVOKABLE bool moveLayerEffectOrder(int clipId, int effectId, int delta);
    Q_INVOKABLE bool updateLayerEffectParams(
        int clipId,
        int effectId,
        double param1,
        double param2,
        bool recordUndo = true);
    Q_INVOKABLE bool updateLayerEffectParamsEx(
        int clipId,
        int effectId,
        double param1,
        double param2,
        double param3,
        double param4,
        const QString& colorParam,
        bool recordUndo = true);
    QVariantList orderedLayerIds() const;
    Q_INVOKABLE bool unlinkClip(int clipId);
    Q_INVOKABLE bool linkSelectedClips();
    Q_INVOKABLE int selectedLinkGroupId() const;
    Q_INVOKABLE bool moveClip(int clipId, int targetTrackIndex, qint64 targetStartMs);
    Q_INVOKABLE bool trimClipLeft(int clipId, qint64 newStartMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool trimClipRight(int clipId, qint64 newEndMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool rippleTrimClipRight(int clipId, qint64 newEndMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool rollingEditClipEdge(int clipId, bool isRightEdge, qint64 newEdgeMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool rateStretchClipRight(int clipId, qint64 newEndMs, qint64 minClipMs = 80);
    Q_INVOKABLE bool slipClip(int clipId, qint64 deltaMs);
    Q_INVOKABLE int selectClipsFrom(int clipId, bool forward, bool sameTrackOnly = false);
    Q_INVOKABLE bool splitClipAt(qint64 posMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool splitClipByIdAt(int clipId, qint64 posMs, qint64 minClipMs = 40);
    Q_INVOKABLE bool splitAndDeleteLeft(int clipId, qint64 posMs, bool ripple = false, qint64 minClipMs = 40);
    Q_INVOKABLE bool splitAndDeleteRight(int clipId, qint64 posMs, bool ripple = false, qint64 minClipMs = 40);
    Q_INVOKABLE bool splitAndDeleteAtPlayhead(bool deleteLeft, bool ripple = false, qint64 minClipMs = 40);
    Q_INVOKABLE int extractAudioFromClip(int clipId);
    Q_INVOKABLE bool rippleDeleteClip(int clipId);
    Q_INVOKABLE bool updateClipProperties(
        int clipId,
        double scale,
        double offsetX,
        double offsetY,
        double opacity,
        double volume,
        bool recordUndo = true);
    Q_INVOKABLE bool updateClipVolume(int clipId, double volume, bool recordUndo = true);
    Q_INVOKABLE bool updateClipFades(int clipId, qint64 fadeInMs, qint64 fadeOutMs, bool recordUndo = true);
    Q_INVOKABLE bool updateClipText(
        int clipId,
        const QString& textContent,
        const QString& fontFamily,
        int fontSize,
        bool fontBold,
        const QString& textColor,
        const QString& outlineColor,
        int outlineWidth,
        const QString& bgColor,
        int textAlign,
        bool recordUndo = true);
    Q_INVOKABLE bool updateClipTypography(
        int clipId,
        bool fontItalic,
        double letterSpacing,
        double lineHeight,
        bool recordUndo = true);
    Q_INVOKABLE bool applyCrossDissolveWithPrevious(int clipId, qint64 overlapMs = 500);
    Q_INVOKABLE bool copySelectedClip();
    Q_INVOKABLE int pasteClipAt(qint64 posMs);
    Q_INVOKABLE int duplicateSelectedClip();
    Q_INVOKABLE qint64 nextClipEdgeMs(qint64 fromMs, int direction) const;

    bool replaceLayerEffects(
        int clipId,
        const std::vector<cernia::media::LayerEffect>& effects,
        const std::unordered_map<std::string, std::vector<cernia::timeline::Keyframe>>& effectKeyframes);
    bool applyLayerStyleFrom(int clipId, const TimelineClip& styleSource);

    Q_INVOKABLE bool toggleMarkerAt(qint64 timeMs, qint64 toleranceMs = 80);
    Q_INVOKABLE bool removeMarkerById(int markerId);
    Q_INVOKABLE void clearMarkers();
    Q_INVOKABLE qint64 nextMarkerMs(qint64 fromMs, int direction) const;
    Q_INVOKABLE bool hasMarkerNear(qint64 timeMs, qint64 toleranceMs = 80) const;
    const std::vector<TimelineMarker>& markers() const { return markers_; }
    void setMarkers(std::vector<TimelineMarker> markers);

    Q_INVOKABLE void toggleSelectClipId(int clipId);
    Q_INVOKABLE void selectClipRangeTo(int clipId);
    Q_INVOKABLE void selectClipsByIds(const QVariantList& ids);
    Q_INVOKABLE void selectAllClips();
    Q_INVOKABLE bool isClipSelected(int clipId) const;
    Q_INVOKABLE int removeSelectedClips();
    Q_INVOKABLE int duplicateSelectedClips();

    Q_INVOKABLE bool toggleKeyframe(int clipId, const QString& propName, qint64 timelineMs);
    Q_INVOKABLE bool hasKeyframeAt(int clipId, const QString& propName, qint64 timelineMs) const;
    Q_INVOKABLE bool hasAnyKeyframe(int clipId, const QString& propName) const;
    Q_INVOKABLE qint64 prevKeyframeMs(int clipId, const QString& propName, qint64 timelineMs) const;
    Q_INVOKABLE qint64 nextKeyframeMs(int clipId, const QString& propName, qint64 timelineMs) const;
    Q_INVOKABLE QVariantMap keyframeEasingAt(int clipId, const QString& propName, qint64 timelineMs) const;
    Q_INVOKABLE bool setKeyframeEasing(
        int clipId,
        const QString& propName,
        qint64 timelineMs,
        double x1,
        double y1,
        double x2,
        double y2);
    Q_INVOKABLE bool setKeyframeEasingSpec(
        int clipId,
        const QString& propName,
        qint64 timelineMs,
        const QString& easeType,
        double x1,
        double y1,
        double x2,
        double y2,
        double p1,
        double p2,
        bool reversed);
    Q_INVOKABLE bool applyEasingToAllKeyframes(
        int clipId,
        const QString& propName,
        const QString& easeType,
        double x1,
        double y1,
        double x2,
        double y2,
        double p1,
        double p2,
        bool reversed);
    Q_INVOKABLE bool moveKeyframeTime(int clipId, qint64 oldRelMs, qint64 newRelMs);
    Q_INVOKABLE bool moveKeyframesBatch(const QVariantList& items, qint64 deltaMs);
    Q_INVOKABLE bool removeKeyframeAt(int clipId, qint64 relMs, int activeGroup = 0);
    Q_INVOKABLE bool removeKeyframesBatch(const QVariantList& items);

    Q_INVOKABLE void beginUndoGroup();
    Q_INVOKABLE void endUndoGroup();
    Q_INVOKABLE bool undo();
    Q_INVOKABLE bool redo();

    Q_INVOKABLE QVariantMap snapStartMs(
        qint64 desiredStartMs,
        qint64 clipDurationMs,
        qint64 thresholdMs,
        int ignoreClipId = -1) const;
    Q_INVOKABLE bool removeClipById(int clipId);
    Q_INVOKABLE int groupSelectedClips(bool asMaskGroup = false);
    Q_INVOKABLE bool ungroupSelectedClips();
    Q_INVOKABLE int removeClipsBySourcePath(const QString& sourcePath);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void setSelectedClipId(int clipId);
    Q_INVOKABLE void setPositionMs(qint64 posMs);

    void setPlaying(bool playing);
    void loadProjectState(
        const std::vector<TrackState>& tracks,
        const std::vector<TimelineClip>& clips,
        qint64 positionMs,
        int nextClipId,
        const std::vector<TrackState>& audioTracks = {});
    int relinkSourcePath(
        const QString& oldPath,
        const QString& newPath,
        const QString& newFileName,
        qint64 newSourceDurationMs = -1,
        double newAspectRatio = -1.0);
    void setClipMissingBySourcePath(const QString& sourcePath, bool missing);
    const std::vector<TrackState>& trackStates() const { return tracks_; }
    const std::vector<TrackState>& audioTrackStates() const { return audioTracks_; }
    const std::vector<TimelineClip>& allClips() const { return clips_; }
    int nextClipId() const { return nextClipId_; }
    bool hasAudioClips() const;

    ActiveClipLookup clipAtPosition(qint64 posMs) const;
    std::vector<ActiveClipLookup> clipStackAtPosition(qint64 posMs) const;
    std::optional<TimelineClip> activeCameraAtPosition(qint64 posMs) const;
    const TimelineClip* clipById(int clipId) const;
    std::vector<PlaybackSegment> buildPlaybackSegments(qint64 fromMs) const;
    std::vector<PlaybackSegment> buildTrackVideoSegments(int trackIndex, qint64 fromMs) const;
    std::vector<PlaybackSegment> buildTrackAudioSegments(int audioTrackIndex, qint64 fromMs) const;

signals:
    void countChanged();
    void trackCountChanged();
    void trackStateChanged();
    void totalDurationChanged();
    void selectedClipIdChanged();
    void positionMsChanged();
    void isPlayingChanged();
    void undoRedoChanged();
    void clipboardChanged();
    void clipVisualPropsChanged();
    void markersChanged();
    void timelineChanged();

private:
    struct Snapshot {
        std::vector<TimelineClip> clips;
        std::vector<TrackState> tracks;
        std::vector<TrackState> audioTracks;
        int selectedClipId = -1;
        int nextClipId = 1;
        int nextLinkGroupId = 1;
        int nextGroupId = 1;
        std::vector<TimelineMarker> markers;
        int nextMarkerId = 1;
    };

    Snapshot captureSnapshot() const;
    void pushUndoSnapshot(const Snapshot& snap);
    void applySnapshot(const Snapshot& snap);
    void syncLiveFlags();
    qint64 trackEndMs(bool isAudio, int trackIndex) const;
    bool hasOverlap(bool isAudio, int trackIndex, qint64 startMs, qint64 durationMs, int ignoreClipId) const;
    qint64 resolveNonOverlappingStart(bool isAudio, int trackIndex, qint64 desiredStartMs, qint64 durationMs, int ignoreClipId) const;
    void recomputeTotalDuration();
    int indexOfClip(int clipId) const;
    int partnerIndexOfClip(int clipId) const;
    void fillClipboardFromClip(int clipId);
    int nextLayerOrder() const;
    void normalizeLayerOrders();
    void pruneSelectedClipIds();

    std::vector<TimelineClip> clips_;
    std::vector<TrackState> tracks_ = { TrackState{}, TrackState{} };
    std::vector<TrackState> audioTracks_ = { TrackState{}, TrackState{} };
    std::shared_ptr<cernia::timeline::LiveTrackFlags> liveFlags_ = std::make_shared<cernia::timeline::LiveTrackFlags>();
    int trackStateVersion_ = 0;
    int nextClipId_ = 1;
    int nextLinkGroupId_ = 1;
    int nextGroupId_ = 1;
    qint64 totalDurationMs_ = 0;
    int selectedClipId_ = -1;
    std::vector<int> selectedClipIds_;
    std::vector<TimelineMarker> markers_;
    int nextMarkerId_ = 1;
    qint64 positionMs_ = 0;
    bool isPlaying_ = false;

    std::vector<Snapshot> undoStack_;
    std::vector<Snapshot> redoStack_;
    bool inUndoGroup_ = false;
    std::optional<Snapshot> pendingGroupSnapshot_;
    std::vector<TimelineClip> clipboard_;
};

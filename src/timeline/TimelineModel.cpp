#include "timeline/TimelineModel.h"

#include <QDir>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace {

constexpr size_t kMaxUndoSteps = 50;

QString normalizePathKey(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

}

double normalizeSequenceFps(double fps) {
    if (!std::isfinite(fps) || fps <= 0.5) return 30.0;
    const double clamped = std::clamp(fps, 1.0, 240.0);
    if (std::abs(clamped - 23.976) < 0.015) return 24000.0 / 1001.0;
    if (std::abs(clamped - 29.97) < 0.015) return 30000.0 / 1001.0;
    if (std::abs(clamped - 59.94) < 0.015) return 60000.0 / 1001.0;
    return clamped;
}

QString formatSmpteTimecode(qint64 ms, double fps) {
    const double safeFps = normalizeSequenceFps(fps);
    const int64_t nominalFps = std::max<int64_t>(1, static_cast<int64_t>(std::llround(safeFps)));
    const int64_t safeMs = std::max<int64_t>(0, ms);
    const int64_t totalFrames = static_cast<int64_t>(std::llround((static_cast<double>(safeMs) / 1000.0) * safeFps));
    const int64_t ff = totalFrames % nominalFps;
    const int64_t totalSec = totalFrames / nominalFps;
    const int64_t sec = totalSec % 60;
    const int64_t min = (totalSec / 60) % 60;
    const int64_t hrs = totalSec / 3600;
    return QStringLiteral("%1:%2:%3:%4")
        .arg(hrs, 2, 10, QLatin1Char('0'))
        .arg(min, 2, 10, QLatin1Char('0'))
        .arg(sec, 2, 10, QLatin1Char('0'))
        .arg(ff, 2, 10, QLatin1Char('0'));
}

QString formatRulerTimecode(qint64 ms, double fps, bool includeHours, bool includeFrames) {
    const double safeFps = normalizeSequenceFps(fps);
    const int64_t nominalFps = std::max<int64_t>(1, static_cast<int64_t>(std::llround(safeFps)));
    const int64_t safeMs = std::max<int64_t>(0, ms);
    const int64_t totalFrames = static_cast<int64_t>(std::llround((static_cast<double>(safeMs) / 1000.0) * safeFps));
    const int64_t ff = totalFrames % nominalFps;
    const int64_t totalSec = totalFrames / nominalFps;
    const int64_t sec = totalSec % 60;
    const int64_t min = (totalSec / 60) % 60;
    const int64_t hrs = totalSec / 3600;

    QString out;
    if (includeHours || hrs > 0) {
        out = QStringLiteral("%1:%2:%3")
                  .arg(hrs, 2, 10, QLatin1Char('0'))
                  .arg(min, 2, 10, QLatin1Char('0'))
                  .arg(sec, 2, 10, QLatin1Char('0'));
    } else {
        out = QStringLiteral("%1:%2")
                  .arg(min, 2, 10, QLatin1Char('0'))
                  .arg(sec, 2, 10, QLatin1Char('0'));
    }
    if (includeFrames) {
        out += QStringLiteral(":%1").arg(ff, 2, 10, QLatin1Char('0'));
    }
    return out;
}

qint64 snapMsToFrameGrid(qint64 ms, double fps) {
    const double safeFps = normalizeSequenceFps(fps);
    const qint64 safeMs = std::max<qint64>(0, ms);
    const double frame = std::llround((static_cast<double>(safeMs) / 1000.0) * safeFps);
    return std::max<qint64>(0, static_cast<qint64>(std::llround((frame * 1000.0) / safeFps)));
}

TimelineModel::TimelineModel(QObject* parent)
    : QAbstractListModel(parent) {
    syncLiveFlags();
}

int TimelineModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(clips_.size());
}

QVariant TimelineModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(clips_.size())) {
        return {};
    }
    const TimelineClip& clip = clips_[static_cast<size_t>(index.row())];
    switch (role) {
    case IdRole: return clip.id;
    case TrackIndexRole: return clip.trackIndex;
    case SourcePathRole: return clip.sourcePath;
    case FileNameRole: return clip.fileName;
    case StartMsRole: return clip.startMs;
    case InMsRole: return clip.inMs;
    case OutMsRole: return clip.outMs;
    case DurationMsRole: return clip.durationMs;
    case SourceDurationMsRole: return clip.sourceDurationMs;
    case AspectRatioRole: return clip.aspectRatio;
    case ScaleRole: return clip.scale;
    case OffsetXRole: return clip.offsetX;
    case OffsetYRole: return clip.offsetY;
    case OpacityRole: return clip.opacity;
    case VolumeRole: return clip.volume;
    case MissingRole: return clip.missing;
    default: return {};
    }
}

QHash<int, QByteArray> TimelineModel::roleNames() const {
    return {
        {IdRole, "clipId"},
        {TrackIndexRole, "trackIndex"},
        {SourcePathRole, "sourcePath"},
        {FileNameRole, "fileName"},
        {StartMsRole, "startMs"},
        {InMsRole, "inMs"},
        {OutMsRole, "outMs"},
        {DurationMsRole, "durationMs"},
        {SourceDurationMsRole, "sourceDurationMs"},
        {AspectRatioRole, "aspectRatio"},
        {ScaleRole, "scale"},
        {OffsetXRole, "offsetX"},
        {OffsetYRole, "offsetY"},
        {OpacityRole, "opacity"},
        {VolumeRole, "volume"},
        {MissingRole, "missing"},
    };
}

TimelineModel::Snapshot TimelineModel::captureSnapshot() const {
    return Snapshot{clips_, tracks_, selectedClipId_, nextClipId_};
}

void TimelineModel::pushUndoSnapshot(const Snapshot& snap) {
    if (inUndoGroup_) {
        if (!pendingGroupSnapshot_.has_value()) {
            pendingGroupSnapshot_ = snap;
        }
        return;
    }
    if (undoStack_.size() >= kMaxUndoSteps) {
        undoStack_.erase(undoStack_.begin());
    }
    undoStack_.push_back(snap);
    redoStack_.clear();
    emit undoRedoChanged();
}

void TimelineModel::applySnapshot(const Snapshot& snap) {
    beginResetModel();
    clips_ = snap.clips;
    tracks_ = snap.tracks;
    selectedClipId_ = snap.selectedClipId;
    nextClipId_ = std::max(nextClipId_, snap.nextClipId);
    recomputeTotalDuration();
    endResetModel();

    syncLiveFlags();
    ++trackStateVersion_;
    setPositionMs(positionMs_);
    emit countChanged();
    emit trackCountChanged();
    emit trackStateChanged();
    emit totalDurationChanged();
    emit selectedClipIdChanged();
    emit clipVisualPropsChanged();
    emit undoRedoChanged();
    emit timelineChanged();
}

void TimelineModel::syncLiveFlags() {
    for (int i = 0; i < cernia::timeline::LiveTrackFlags::kMaxTracks; ++i) {
        const bool vis = i < static_cast<int>(tracks_.size()) ? tracks_[static_cast<size_t>(i)].visible : true;
        const bool mut = i < static_cast<int>(tracks_.size()) ? tracks_[static_cast<size_t>(i)].muted : false;
        liveFlags_->visible[static_cast<size_t>(i)].store(vis, std::memory_order_release);
        liveFlags_->muted[static_cast<size_t>(i)].store(mut, std::memory_order_release);
    }
}

void TimelineModel::beginUndoGroup() {
    inUndoGroup_ = true;
    pendingGroupSnapshot_.reset();
}

void TimelineModel::endUndoGroup() {
    inUndoGroup_ = false;
    if (pendingGroupSnapshot_.has_value()) {
        if (undoStack_.size() >= kMaxUndoSteps) {
            undoStack_.erase(undoStack_.begin());
        }
        undoStack_.push_back(std::move(*pendingGroupSnapshot_));
        pendingGroupSnapshot_.reset();
        redoStack_.clear();
        emit undoRedoChanged();
    }
}

bool TimelineModel::undo() {
    if (undoStack_.empty()) return false;
    redoStack_.push_back(captureSnapshot());
    Snapshot prev = std::move(undoStack_.back());
    undoStack_.pop_back();
    applySnapshot(prev);
    return true;
}

bool TimelineModel::redo() {
    if (redoStack_.empty()) return false;
    undoStack_.push_back(captureSnapshot());
    Snapshot next = std::move(redoStack_.back());
    redoStack_.pop_back();
    applySnapshot(next);
    return true;
}

int TimelineModel::indexOfClip(int clipId) const {
    for (size_t i = 0; i < clips_.size(); ++i) {
        if (clips_[i].id == clipId) return static_cast<int>(i);
    }
    return -1;
}

int TimelineModel::addTrack() {
    if (static_cast<int>(tracks_.size()) >= cernia::timeline::LiveTrackFlags::kMaxTracks) return -1;
    tracks_.push_back(TrackState{});
    syncLiveFlags();
    ++trackStateVersion_;
    emit trackCountChanged();
    emit trackStateChanged();
    return static_cast<int>(tracks_.size()) - 1;
}

bool TimelineModel::removeTrack(int trackIndex) {
    if (tracks_.size() <= 1 || trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return false;
    if (!isTrackEmpty(trackIndex)) return false;

    pushUndoSnapshot(captureSnapshot());
    bool shifted = false;
    for (auto& clip : clips_) {
        if (clip.trackIndex > trackIndex) {
            clip.trackIndex -= 1;
            shifted = true;
        }
    }
    tracks_.erase(tracks_.begin() + trackIndex);
    syncLiveFlags();
    ++trackStateVersion_;
    if (shifted && !clips_.empty()) {
        emit dataChanged(index(0), index(static_cast<int>(clips_.size()) - 1), {TrackIndexRole});
    }
    emit trackCountChanged();
    emit trackStateChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::isTrackEmpty(int trackIndex) const {
    for (const auto& clip : clips_) {
        if (clip.trackIndex == trackIndex) return false;
    }
    return true;
}

bool TimelineModel::isTrackVisible(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return false;
    return tracks_[static_cast<size_t>(trackIndex)].visible;
}

void TimelineModel::setTrackVisible(int trackIndex, bool visible) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return;
    if (tracks_[static_cast<size_t>(trackIndex)].visible == visible) return;
    tracks_[static_cast<size_t>(trackIndex)].visible = visible;
    liveFlags_->visible[static_cast<size_t>(trackIndex)].store(visible, std::memory_order_release);
    ++trackStateVersion_;
    emit trackStateChanged();
    emit clipVisualPropsChanged();
}

void TimelineModel::toggleTrackVisible(int trackIndex) {
    setTrackVisible(trackIndex, !isTrackVisible(trackIndex));
}

bool TimelineModel::isTrackMuted(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return false;
    return tracks_[static_cast<size_t>(trackIndex)].muted;
}

void TimelineModel::setTrackMuted(int trackIndex, bool muted) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return;
    if (tracks_[static_cast<size_t>(trackIndex)].muted == muted) return;
    tracks_[static_cast<size_t>(trackIndex)].muted = muted;
    liveFlags_->muted[static_cast<size_t>(trackIndex)].store(muted, std::memory_order_release);
    ++trackStateVersion_;
    emit trackStateChanged();
}

void TimelineModel::toggleTrackMuted(int trackIndex) {
    setTrackMuted(trackIndex, !isTrackMuted(trackIndex));
}

int TimelineModel::appendClip(
    const QString& sourcePath,
    const QString& fileName,
    qint64 durationMs,
    double aspectRatio) {
    return addClipAt(sourcePath, fileName, durationMs, 0, -1, aspectRatio);
}

int TimelineModel::addClipAt(
    const QString& sourcePath,
    const QString& fileName,
    qint64 durationMs,
    int trackIndex,
    qint64 desiredStartMs,
    double aspectRatio) {
    if (sourcePath.isEmpty() || durationMs <= 0) return -1;

    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = std::clamp(trackIndex, 0, static_cast<int>(tracks_.size()) - 1);
    const qint64 startMs = desiredStartMs < 0
        ? trackEndMs(safeTrack)
        : resolveNonOverlappingStart(safeTrack, desiredStartMs, durationMs, -1);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath = sourcePath;
    clip.fileName = fileName;
    clip.startMs = startMs;
    clip.inMs = 0;
    clip.outMs = durationMs;
    clip.durationMs = durationMs;
    clip.sourceDurationMs = durationMs;
    clip.aspectRatio = aspectRatio > 0.0 ? aspectRatio : (16.0 / 9.0);
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

bool TimelineModel::moveClip(int clipId, int targetTrackIndex, qint64 targetStartMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    auto& clip = clips_[static_cast<size_t>(row)];
    const int safeTrack = std::clamp(targetTrackIndex, 0, static_cast<int>(tracks_.size()) - 1);
    const qint64 clampedTarget = std::max<qint64>(0, targetStartMs);
    const qint64 resolvedStart = resolveNonOverlappingStart(safeTrack, clampedTarget, clip.durationMs, clipId);

    if (clip.trackIndex == safeTrack && clip.startMs == resolvedStart) return false;

    pushUndoSnapshot(captureSnapshot());
    clip.trackIndex = safeTrack;
    clip.startMs = resolvedStart;
    recomputeTotalDuration();

    emit dataChanged(index(row), index(row), {TrackIndexRole, StartMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::trimClipLeft(int clipId, qint64 newStartMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 origEnd = clip.startMs + clip.durationMs;

    qint64 minStart = std::max<qint64>(0, clip.startMs - clip.inMs);
    for (const auto& other : clips_) {
        if (other.id == clipId || other.trackIndex != clip.trackIndex) continue;
        const qint64 oEnd = other.startMs + other.durationMs;
        if (oEnd <= clip.startMs) {
            minStart = std::max(minStart, oEnd);
        }
    }

    const qint64 maxStart = origEnd - safeMin;
    const qint64 clampedStart = std::clamp(newStartMs, minStart, maxStart);
    if (clampedStart == clip.startMs) return false;

    pushUndoSnapshot(captureSnapshot());
    const qint64 delta = clampedStart - clip.startMs;
    clip.startMs = clampedStart;
    clip.inMs += delta;
    clip.durationMs = origEnd - clampedStart;
    recomputeTotalDuration();

    emit dataChanged(index(row), index(row), {StartMsRole, InMsRole, DurationMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::trimClipRight(int clipId, qint64 newEndMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 srcLimit = clip.sourceDurationMs > 0 ? clip.sourceDurationMs : clip.outMs;
    qint64 maxEnd = clip.startMs + (srcLimit - clip.inMs);

    for (const auto& other : clips_) {
        if (other.id == clipId || other.trackIndex != clip.trackIndex) continue;
        if (other.startMs >= clip.startMs + clip.durationMs) {
            maxEnd = std::min(maxEnd, other.startMs);
        }
    }

    const qint64 minEnd = clip.startMs + safeMin;
    const qint64 clampedEnd = std::clamp(newEndMs, minEnd, maxEnd);
    const qint64 newDur = clampedEnd - clip.startMs;
    if (newDur == clip.durationMs) return false;

    pushUndoSnapshot(captureSnapshot());
    clip.durationMs = newDur;
    clip.outMs = clip.inMs + newDur;
    recomputeTotalDuration();

    emit dataChanged(index(row), index(row), {OutMsRole, DurationMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::splitClipAt(qint64 posMs, qint64 minClipMs) {
    if (clips_.empty()) return false;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);

    if (selectedClipId_ >= 0) {
        const int idx = indexOfClip(selectedClipId_);
        if (idx >= 0) {
            const auto& c = clips_[static_cast<size_t>(idx)];
            if (posMs >= c.startMs + safeMin && posMs <= c.startMs + c.durationMs - safeMin) {
                return splitClipByIdAt(c.id, posMs, safeMin);
            }
        }
    }

    int bestClipId = -1;
    int bestTrack = -1;
    for (const auto& c : clips_) {
        if (!isTrackVisible(c.trackIndex)) continue;
        if (posMs >= c.startMs + safeMin && posMs <= c.startMs + c.durationMs - safeMin && c.trackIndex > bestTrack) {
            bestTrack = c.trackIndex;
            bestClipId = c.id;
        }
    }
    return bestClipId >= 0 ? splitClipByIdAt(bestClipId, posMs, safeMin) : false;
}

bool TimelineModel::splitClipByIdAt(int clipId, qint64 posMs, qint64 minClipMs) {
    const int targetIdx = indexOfClip(clipId);
    if (targetIdx < 0) return false;

    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const TimelineClip& check = clips_[static_cast<size_t>(targetIdx)];
    if (posMs < check.startMs + safeMin || posMs > check.startMs + check.durationMs - safeMin) {
        return false;
    }

    pushUndoSnapshot(captureSnapshot());

    TimelineClip& left = clips_[static_cast<size_t>(targetIdx)];
    const qint64 leftDur = posMs - left.startMs;
    const qint64 rightDur = left.durationMs - leftDur;

    TimelineClip right = left;
    right.id = nextClipId_++;
    right.startMs = posMs;
    right.inMs = left.inMs + leftDur;
    right.durationMs = rightDur;

    left.outMs = left.inMs + leftDur;
    left.durationMs = leftDur;

    emit dataChanged(index(targetIdx), index(targetIdx), {OutMsRole, DurationMsRole});

    const int insertRow = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), insertRow, insertRow);
    clips_.push_back(right);
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(right.id);
    emit timelineChanged();
    return true;
}

bool TimelineModel::rippleDeleteClip(int clipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    pushUndoSnapshot(captureSnapshot());
    const TimelineClip removed = clips_[static_cast<size_t>(row)];

    beginRemoveRows(QModelIndex(), row, row);
    clips_.erase(clips_.begin() + row);
    endRemoveRows();

    for (size_t i = 0; i < clips_.size(); ++i) {
        if (clips_[i].trackIndex == removed.trackIndex && clips_[i].startMs > removed.startMs) {
            clips_[i].startMs = std::max<qint64>(0, clips_[i].startMs - removed.durationMs);
            emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {StartMsRole});
        }
    }

    recomputeTotalDuration();
    if (clips_.empty()) {
        setPlaying(false);
        setSelectedClipId(-1);
    } else if (selectedClipId_ == clipId) {
        setSelectedClipId(clips_[static_cast<size_t>(std::min(row, static_cast<int>(clips_.size()) - 1))].id);
    }

    emit countChanged();
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::updateClipProperties(
    int clipId,
    double scale,
    double offsetX,
    double offsetY,
    double opacity,
    double volume,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const double nScale = std::clamp(scale, 0.1, 4.0);
    const double nX = std::clamp(offsetX, -1920.0, 1920.0);
    const double nY = std::clamp(offsetY, -1080.0, 1080.0);
    const double nOp = std::clamp(opacity, 0.0, 1.0);
    const double nVol = std::clamp(volume, 0.0, 2.0);

    if (std::abs(c.scale - nScale) < 0.0005 &&
        std::abs(c.offsetX - nX) < 0.1 &&
        std::abs(c.offsetY - nY) < 0.1 &&
        std::abs(c.opacity - nOp) < 0.0005 &&
        std::abs(c.volume - nVol) < 0.0005) {
        return false;
    }

    if (recordUndo) {
        pushUndoSnapshot(captureSnapshot());
    }

    c.scale = nScale;
    c.offsetX = nX;
    c.offsetY = nY;
    c.opacity = nOp;
    c.volume = nVol;
    emit dataChanged(index(row), index(row), {ScaleRole, OffsetXRole, OffsetYRole, OpacityRole, VolumeRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::copySelectedClip() {
    const TimelineClip* c = clipById(selectedClipId_);
    if (!c) return false;
    clipboard_ = *c;
    emit clipboardChanged();
    return true;
}

int TimelineModel::pasteClipAt(qint64 posMs) {
    if (!clipboard_.has_value()) return -1;

    pushUndoSnapshot(captureSnapshot());
    TimelineClip copy = *clipboard_;
    copy.id = nextClipId_++;
    copy.trackIndex = std::clamp(copy.trackIndex, 0, static_cast<int>(tracks_.size()) - 1);
    copy.startMs = resolveNonOverlappingStart(copy.trackIndex, std::max<qint64>(0, posMs), copy.durationMs, -1);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);
    clips_.push_back(copy);
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(copy.id);
    emit timelineChanged();
    return copy.id;
}

int TimelineModel::duplicateSelectedClip() {
    const TimelineClip* c = clipById(selectedClipId_);
    if (!c) return -1;
    const qint64 pastePos = c->startMs + c->durationMs;
    clipboard_ = *c;
    emit clipboardChanged();
    return pasteClipAt(pastePos);
}

qint64 TimelineModel::nextClipEdgeMs(qint64 fromMs, int direction) const {
    std::set<qint64> edges;
    edges.insert(0);
    edges.insert(totalDurationMs_);
    for (const auto& c : clips_) {
        edges.insert(c.startMs);
        edges.insert(c.startMs + c.durationMs);
    }

    if (direction < 0) {
        qint64 best = 0;
        for (qint64 e : edges) {
            if (e < fromMs) best = e;
            else break;
        }
        return best;
    }

    for (qint64 e : edges) {
        if (e > fromMs) return e;
    }
    return totalDurationMs_;
}

QVariantMap TimelineModel::snapStartMs(
    qint64 desiredStartMs,
    qint64 clipDurationMs,
    qint64 thresholdMs,
    int ignoreClipId) const {
    QVariantMap result;
    const qint64 clamped = std::max<qint64>(0, desiredStartMs);
    if (thresholdMs <= 0) {
        result.insert(QStringLiteral("snappedMs"), clamped);
        result.insert(QStringLiteral("guideMs"), -1);
        result.insert(QStringLiteral("snapped"), false);
        return result;
    }

    std::vector<qint64> anchors;
    anchors.reserve(clips_.size() * 2 + 2);
    anchors.push_back(0);
    if (positionMs_ > 0) anchors.push_back(positionMs_);
    for (const auto& c : clips_) {
        if (c.id == ignoreClipId) continue;
        anchors.push_back(c.startMs);
        anchors.push_back(c.startMs + c.durationMs);
    }

    qint64 bestDist = std::numeric_limits<qint64>::max();
    qint64 bestStart = clamped;
    qint64 bestGuide = -1;

    for (qint64 anchor : anchors) {
        const qint64 dStart = std::abs(clamped - anchor);
        if (dStart <= thresholdMs && dStart < bestDist) {
            bestDist = dStart;
            bestStart = std::max<qint64>(0, anchor);
            bestGuide = anchor;
        }
        if (clipDurationMs > 0) {
            const qint64 dEnd = std::abs((clamped + clipDurationMs) - anchor);
            if (dEnd <= thresholdMs && dEnd < bestDist && anchor >= clipDurationMs) {
                bestDist = dEnd;
                bestStart = anchor - clipDurationMs;
                bestGuide = anchor;
            }
        }
    }

    result.insert(QStringLiteral("snappedMs"), bestStart);
    result.insert(QStringLiteral("guideMs"), bestGuide);
    result.insert(QStringLiteral("snapped"), bestGuide >= 0);
    return result;
}

bool TimelineModel::removeClipById(int clipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    pushUndoSnapshot(captureSnapshot());
    beginRemoveRows(QModelIndex(), row, row);
    clips_.erase(clips_.begin() + row);
    endRemoveRows();

    recomputeTotalDuration();
    if (clips_.empty()) {
        setPlaying(false);
        setSelectedClipId(-1);
    } else if (selectedClipId_ == clipId) {
        setSelectedClipId(clips_[static_cast<size_t>(std::min(row, static_cast<int>(clips_.size()) - 1))].id);
    }

    emit countChanged();
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

int TimelineModel::removeClipsBySourcePath(const QString& sourcePath) {
    const QString key = normalizePathKey(sourcePath);
    if (key.isEmpty()) return 0;

    bool anyMatch = false;
    for (const auto& c : clips_) {
        if (normalizePathKey(c.sourcePath) == key) {
            anyMatch = true;
            break;
        }
    }
    if (!anyMatch) return 0;

    pushUndoSnapshot(captureSnapshot());
    int removed = 0;
    for (int i = static_cast<int>(clips_.size()) - 1; i >= 0; --i) {
        if (normalizePathKey(clips_[static_cast<size_t>(i)].sourcePath) == key) {
            const int clipId = clips_[static_cast<size_t>(i)].id;
            beginRemoveRows(QModelIndex(), i, i);
            clips_.erase(clips_.begin() + i);
            endRemoveRows();
            if (selectedClipId_ == clipId) selectedClipId_ = -1;
            ++removed;
        }
    }

    recomputeTotalDuration();
    if (clips_.empty()) {
        setPlaying(false);
        emit selectedClipIdChanged();
    } else if (selectedClipId_ < 0) {
        setSelectedClipId(clips_.front().id);
    }

    emit countChanged();
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return removed;
}

void TimelineModel::clear() {
    if (clips_.empty() && totalDurationMs_ == 0 && positionMs_ == 0 && selectedClipId_ == -1) {
        setPlaying(false);
        return;
    }
    pushUndoSnapshot(captureSnapshot());
    beginResetModel();
    clips_.clear();
    totalDurationMs_ = 0;
    endResetModel();

    setPlaying(false);
    setSelectedClipId(-1);
    setPositionMs(0);
    emit countChanged();
    emit totalDurationChanged();
    emit timelineChanged();
}

void TimelineModel::setSelectedClipId(int clipId) {
    if (selectedClipId_ == clipId) return;
    selectedClipId_ = clipId;
    emit selectedClipIdChanged();
}

void TimelineModel::setPositionMs(qint64 posMs) {
    const qint64 clamped = std::clamp<qint64>(posMs, 0, totalDurationMs_);
    if (positionMs_ == clamped) return;
    positionMs_ = clamped;
    emit positionMsChanged();
}

void TimelineModel::setPlaying(bool playing) {
    const bool next = playing && !clips_.empty();
    if (isPlaying_ == next) return;
    isPlaying_ = next;
    emit isPlayingChanged();
}

void TimelineModel::loadProjectState(
    const std::vector<TrackState>& tracks,
    const std::vector<TimelineClip>& clips,
    qint64 positionMs,
    int nextClipId) {
    beginResetModel();
    tracks_ = tracks;
    if (tracks_.empty()) {
        tracks_ = { TrackState{}, TrackState{} };
    }
    if (static_cast<int>(tracks_.size()) > cernia::timeline::LiveTrackFlags::kMaxTracks) {
        tracks_.resize(static_cast<size_t>(cernia::timeline::LiveTrackFlags::kMaxTracks));
    }

    clips_ = clips;
    int maxId = 0;
    for (auto& c : clips_) {
        c.trackIndex = std::clamp(c.trackIndex, 0, static_cast<int>(tracks_.size()) - 1);
        maxId = std::max(maxId, c.id);
    }
    nextClipId_ = std::max(nextClipId, maxId + 1);
    selectedClipId_ = -1;
    isPlaying_ = false;
    undoStack_.clear();
    redoStack_.clear();
    inUndoGroup_ = false;
    pendingGroupSnapshot_.reset();
    clipboard_.reset();
    recomputeTotalDuration();
    positionMs_ = std::clamp<qint64>(positionMs, 0, totalDurationMs_);
    endResetModel();

    syncLiveFlags();
    emit countChanged();
    emit trackCountChanged();
    emit trackStateChanged();
    emit totalDurationChanged();
    emit selectedClipIdChanged();
    emit positionMsChanged();
    emit isPlayingChanged();
    emit undoRedoChanged();
    emit clipboardChanged();
    emit timelineChanged();
}

int TimelineModel::relinkSourcePath(
    const QString& oldPath,
    const QString& newPath,
    const QString& newFileName,
    qint64 newSourceDurationMs,
    double newAspectRatio) {
    const QString oldKey = normalizePathKey(oldPath);
    int updated = 0;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        TimelineClip& c = clips_[static_cast<size_t>(i)];
        if (normalizePathKey(c.sourcePath) != oldKey) continue;
        c.sourcePath = newPath;
        if (!newFileName.isEmpty()) c.fileName = newFileName;
        c.missing = false;
        if (newAspectRatio > 0.05 && std::isfinite(newAspectRatio)) {
            c.aspectRatio = newAspectRatio;
        }
        if (newSourceDurationMs > 0) {
            c.sourceDurationMs = newSourceDurationMs;
            if (c.inMs >= newSourceDurationMs) {
                c.inMs = 0;
            }
            if (c.outMs > newSourceDurationMs || c.outMs <= c.inMs) {
                c.outMs = newSourceDurationMs;
            }
            c.durationMs = std::max<qint64>(1, c.outMs - c.inMs);
        }
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx);
        ++updated;
    }
    if (updated > 0) {
        recomputeTotalDuration();
        setPositionMs(positionMs_);
        emit totalDurationChanged();
        emit timelineChanged();
    }
    return updated;
}

void TimelineModel::setClipMissingBySourcePath(const QString& sourcePath, bool missing) {
    const QString key = normalizePathKey(sourcePath);
    bool changed = false;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        TimelineClip& c = clips_[static_cast<size_t>(i)];
        if (normalizePathKey(c.sourcePath) != key || c.missing == missing) continue;
        c.missing = missing;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {MissingRole});
        changed = true;
    }
    if (changed) {
        emit timelineChanged();
    }
}

ActiveClipLookup TimelineModel::clipAtPosition(qint64 posMs) const {
    const auto stack = clipStackAtPosition(posMs);
    return stack.empty() ? ActiveClipLookup{} : stack.back();
}

std::vector<ActiveClipLookup> TimelineModel::clipStackAtPosition(qint64 posMs) const {
    std::vector<ActiveClipLookup> stack;
    if (clips_.empty() || totalDurationMs_ <= 0) return stack;

    qint64 probeMs = std::clamp<qint64>(posMs, 0, totalDurationMs_);
    if (probeMs >= totalDurationMs_) {
        probeMs = std::max<qint64>(0, totalDurationMs_ - 1);
    }

    for (const auto& clip : clips_) {
        if (clip.missing || !isTrackVisible(clip.trackIndex)) continue;
        if (probeMs >= clip.startMs && probeMs < clip.startMs + clip.durationMs) {
            ActiveClipLookup entry;
            entry.found = true;
            entry.clipId = clip.id;
            entry.trackIndex = clip.trackIndex;
            entry.sourcePath = clip.sourcePath;
            entry.localPtsMs = (probeMs - clip.startMs) + clip.inMs;
            entry.aspectRatio = clip.aspectRatio;
            entry.audioMuted = isTrackMuted(clip.trackIndex);
            entry.scale = clip.scale;
            entry.offsetX = clip.offsetX;
            entry.offsetY = clip.offsetY;
            entry.opacity = clip.opacity;
            entry.volume = clip.volume;
            stack.push_back(std::move(entry));
        }
    }

    std::sort(stack.begin(), stack.end(), [](const ActiveClipLookup& a, const ActiveClipLookup& b) {
        return a.trackIndex < b.trackIndex;
    });
    return stack;
}

const TimelineClip* TimelineModel::clipById(int clipId) const {
    for (const auto& clip : clips_) {
        if (clip.id == clipId) return &clip;
    }
    return nullptr;
}

std::vector<PlaybackSegment> TimelineModel::buildPlaybackSegments(qint64 fromMs) const {
    std::vector<PlaybackSegment> segments;
    if (clips_.empty() || totalDurationMs_ <= 0) return segments;

    const qint64 start = std::clamp<qint64>(fromMs, 0, totalDurationMs_);
    if (start >= totalDurationMs_) return segments;

    std::set<qint64> cuts;
    cuts.insert(start);
    cuts.insert(totalDurationMs_);
    for (const auto& clip : clips_) {
        const qint64 cStart = clip.startMs;
        const qint64 cEnd = clip.startMs + clip.durationMs;
        if (cStart > start && cStart < totalDurationMs_) cuts.insert(cStart);
        if (cEnd > start && cEnd < totalDurationMs_) cuts.insert(cEnd);
    }

    std::vector<qint64> points(cuts.begin(), cuts.end());
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const qint64 segStart = points[i];
        const qint64 segEnd = points[i + 1];
        if (segEnd <= segStart) continue;

        const auto winner = clipAtPosition(segStart);
        PlaybackSegment seg;
        seg.timelineStartMs = segStart;
        seg.timelineEndMs = segEnd;
        if (winner.found) {
            seg.clipId = winner.clipId;
            seg.trackIndex = winner.trackIndex;
            seg.sourcePath = winner.sourcePath;
            seg.sourceInMs = winner.localPtsMs;
            seg.aspectRatio = winner.aspectRatio;
            seg.audioMuted = winner.audioMuted;
            seg.volume = winner.volume;
        }
        segments.push_back(std::move(seg));
    }
    return segments;
}

std::vector<PlaybackSegment> TimelineModel::buildTrackVideoSegments(int trackIndex, qint64 fromMs) const {
    std::vector<PlaybackSegment> segments;
    if (clips_.empty() || totalDurationMs_ <= 0 || trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) {
        return segments;
    }

    const qint64 start = std::clamp<qint64>(fromMs, 0, totalDurationMs_);
    if (start >= totalDurationMs_) return segments;

    std::vector<const TimelineClip*> trackClips;
    for (const auto& c : clips_) {
        if (!c.missing && c.trackIndex == trackIndex && c.startMs + c.durationMs > start) {
            trackClips.push_back(&c);
        }
    }
    std::sort(trackClips.begin(), trackClips.end(), [](const TimelineClip* a, const TimelineClip* b) {
        return a->startMs < b->startMs;
    });

    qint64 cursor = start;
    for (const TimelineClip* c : trackClips) {
        const qint64 cStart = std::max(start, c->startMs);
        const qint64 cEnd = c->startMs + c->durationMs;
        if (cStart > cursor) {
            segments.push_back(PlaybackSegment{cursor, cStart, -1, trackIndex, {}, 0, 16.0 / 9.0, false, 1.0});
        }
        const qint64 srcIn = (cStart - c->startMs) + c->inMs;
        segments.push_back(PlaybackSegment{cStart, cEnd, c->id, trackIndex, c->sourcePath, srcIn, c->aspectRatio, false, c->volume});
        cursor = cEnd;
    }
    if (cursor < totalDurationMs_) {
        segments.push_back(PlaybackSegment{cursor, totalDurationMs_, -1, trackIndex, {}, 0, 16.0 / 9.0, false, 1.0});
    }
    return segments;
}

qint64 TimelineModel::trackEndMs(int trackIndex) const {
    qint64 end = 0;
    for (const auto& clip : clips_) {
        if (clip.trackIndex == trackIndex) end = std::max(end, clip.startMs + clip.durationMs);
    }
    return end;
}

bool TimelineModel::hasOverlap(int trackIndex, qint64 startMs, qint64 durationMs, int ignoreClipId) const {
    const qint64 endMs = startMs + durationMs;
    for (const auto& clip : clips_) {
        if (clip.id == ignoreClipId || clip.trackIndex != trackIndex) continue;
        if (startMs < clip.startMs + clip.durationMs && endMs > clip.startMs) return true;
    }
    return false;
}

qint64 TimelineModel::resolveNonOverlappingStart(
    int trackIndex,
    qint64 desiredStartMs,
    qint64 durationMs,
    int ignoreClipId) const {
    const qint64 clamped = std::max<qint64>(0, desiredStartMs);
    if (!hasOverlap(trackIndex, clamped, durationMs, ignoreClipId)) return clamped;

    std::vector<std::pair<qint64, qint64>> intervals;
    for (const auto& clip : clips_) {
        if (clip.id == ignoreClipId || clip.trackIndex != trackIndex) continue;
        intervals.emplace_back(clip.startMs, clip.startMs + clip.durationMs);
    }
    std::sort(intervals.begin(), intervals.end());

    qint64 candidate = 0;
    for (const auto& [iStart, iEnd] : intervals) {
        if (candidate + durationMs <= iStart && clamped <= iStart) {
            return std::min(clamped, iStart - durationMs);
        }
        candidate = std::max(candidate, iEnd);
    }
    return candidate;
}

void TimelineModel::recomputeTotalDuration() {
    qint64 maxEnd = 0;
    for (const auto& clip : clips_) {
        maxEnd = std::max(maxEnd, clip.startMs + clip.durationMs);
    }
    totalDurationMs_ = maxEnd;
}

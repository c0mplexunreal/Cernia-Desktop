#include "timeline/TimelineModel.h"

#include <QDir>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <set>

namespace {

constexpr size_t kMaxUndoSteps = 50;

QString normalizePathKey(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

QString makeTextDisplayName(const QString& text) {
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        return line.left(32);
    }
    return QStringLiteral("Text");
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
    case IsAudioRole: return clip.isAudio;
    case LinkGroupIdRole: return clip.linkGroupId;
    case FadeInMsRole: return clip.fadeInMs;
    case FadeOutMsRole: return clip.fadeOutMs;
    case IsTextRole: return clip.isText;
    case TextContentRole: return clip.textContent;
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
        {IsAudioRole, "isAudio"},
        {LinkGroupIdRole, "linkGroupId"},
        {FadeInMsRole, "fadeInMs"},
        {FadeOutMsRole, "fadeOutMs"},
        {IsTextRole, "isText"},
        {TextContentRole, "textContent"},
    };
}

TimelineModel::Snapshot TimelineModel::captureSnapshot() const {
    return Snapshot{clips_, tracks_, audioTracks_, selectedClipId_, nextClipId_, nextLinkGroupId_};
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
    audioTracks_ = snap.audioTracks;
    selectedClipId_ = snap.selectedClipId;
    nextClipId_ = std::max(nextClipId_, snap.nextClipId);
    nextLinkGroupId_ = std::max(nextLinkGroupId_, snap.nextLinkGroupId);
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
        const bool audioMut = i < static_cast<int>(audioTracks_.size()) ? audioTracks_[static_cast<size_t>(i)].muted : false;
        liveFlags_->audioMuted[static_cast<size_t>(i)].store(audioMut, std::memory_order_release);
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

int TimelineModel::partnerIndexOfClip(int clipId) const {
    const TimelineClip* clip = clipById(clipId);
    if (!clip || clip->linkGroupId <= 0) return -1;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        if (clips_[static_cast<size_t>(i)].id != clipId &&
            clips_[static_cast<size_t>(i)].linkGroupId == clip->linkGroupId) {
            return i;
        }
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
        if (!clip.isAudio && clip.trackIndex > trackIndex) {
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
        if (!clip.isAudio && clip.trackIndex == trackIndex) return false;
    }
    return true;
}

bool TimelineModel::hasClipsOnTrack(int trackIndex) const {
    for (const auto& clip : clips_) {
        if (!clip.isAudio && clip.trackIndex == trackIndex) return true;
    }
    return false;
}

int TimelineModel::addAudioTrack() {
    if (static_cast<int>(audioTracks_.size()) >= cernia::timeline::LiveTrackFlags::kMaxTracks) return -1;
    audioTracks_.push_back(TrackState{});
    syncLiveFlags();
    ++trackStateVersion_;
    emit trackCountChanged();
    emit trackStateChanged();
    return static_cast<int>(audioTracks_.size()) - 1;
}

bool TimelineModel::removeAudioTrack(int trackIndex) {
    if (audioTracks_.size() <= 1 || trackIndex < 0 || trackIndex >= static_cast<int>(audioTracks_.size())) return false;
    if (!isAudioTrackEmpty(trackIndex)) return false;

    pushUndoSnapshot(captureSnapshot());
    bool shifted = false;
    for (auto& clip : clips_) {
        if (clip.isAudio && clip.trackIndex > trackIndex) {
            clip.trackIndex -= 1;
            shifted = true;
        }
    }
    audioTracks_.erase(audioTracks_.begin() + trackIndex);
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

bool TimelineModel::isAudioTrackEmpty(int trackIndex) const {
    for (const auto& clip : clips_) {
        if (clip.isAudio && clip.trackIndex == trackIndex) return false;
    }
    return true;
}

bool TimelineModel::hasClipsOnAudioTrack(int trackIndex) const {
    return !isAudioTrackEmpty(trackIndex);
}

bool TimelineModel::isAudioTrackMuted(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(audioTracks_.size())) return false;
    return audioTracks_[static_cast<size_t>(trackIndex)].muted;
}

void TimelineModel::setAudioTrackMuted(int trackIndex, bool muted) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(audioTracks_.size())) return;
    if (audioTracks_[static_cast<size_t>(trackIndex)].muted == muted) return;
    audioTracks_[static_cast<size_t>(trackIndex)].muted = muted;
    liveFlags_->audioMuted[static_cast<size_t>(trackIndex)].store(muted, std::memory_order_release);
    ++trackStateVersion_;
    emit trackStateChanged();
}

void TimelineModel::toggleAudioTrackMuted(int trackIndex) {
    setAudioTrackMuted(trackIndex, !isAudioTrackMuted(trackIndex));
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
        ? trackEndMs(false, safeTrack)
        : resolveNonOverlappingStart(false, safeTrack, desiredStartMs, durationMs, -1);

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

int TimelineModel::addLinkedVideoAudioClip(
    const QString& sourcePath,
    const QString& fileName,
    qint64 durationMs,
    int videoTrackIndex,
    int audioTrackIndex,
    qint64 desiredStartMs,
    double aspectRatio) {
    if (sourcePath.isEmpty() || durationMs <= 0) return -1;

    pushUndoSnapshot(captureSnapshot());
    const int safeVTrack = std::clamp(videoTrackIndex, 0, static_cast<int>(tracks_.size()) - 1);
    const int safeATrack = std::clamp(audioTrackIndex, 0, static_cast<int>(audioTracks_.size()) - 1);
    const qint64 startMs = desiredStartMs < 0
        ? trackEndMs(false, safeVTrack)
        : resolveNonOverlappingStart(false, safeVTrack, desiredStartMs, durationMs, -1);

    int chosenATrack = -1;
    if (!hasOverlap(true, safeATrack, startMs, durationMs, -1)) {
        chosenATrack = safeATrack;
    } else {
        for (int a = 0; a < static_cast<int>(audioTracks_.size()); ++a) {
            if (a != safeATrack && !hasOverlap(true, a, startMs, durationMs, -1)) {
                chosenATrack = a;
                break;
            }
        }
    }
    bool addedAudioTrack = false;
    if (chosenATrack < 0 && static_cast<int>(audioTracks_.size()) < cernia::timeline::LiveTrackFlags::kMaxTracks) {
        audioTracks_.push_back(TrackState{});
        chosenATrack = static_cast<int>(audioTracks_.size()) - 1;
        addedAudioTrack = true;
    }
    qint64 audioStartMs = startMs;
    if (chosenATrack < 0) {
        chosenATrack = safeATrack;
        audioStartMs = resolveNonOverlappingStart(true, safeATrack, startMs, durationMs, -1);
    }

    const int gid = nextLinkGroupId_++;
    TimelineClip videoClip;
    videoClip.id = nextClipId_++;
    videoClip.trackIndex = safeVTrack;
    videoClip.sourcePath = sourcePath;
    videoClip.fileName = fileName;
    videoClip.startMs = startMs;
    videoClip.inMs = 0;
    videoClip.outMs = durationMs;
    videoClip.durationMs = durationMs;
    videoClip.sourceDurationMs = durationMs;
    videoClip.aspectRatio = aspectRatio > 0.0 ? aspectRatio : (16.0 / 9.0);
    videoClip.linkGroupId = gid;

    TimelineClip audioClip = videoClip;
    audioClip.id = nextClipId_++;
    audioClip.trackIndex = chosenATrack;
    audioClip.startMs = audioStartMs;
    audioClip.isAudio = true;

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row + 1);
    clips_.push_back(videoClip);
    clips_.push_back(audioClip);
    endInsertRows();

    if (addedAudioTrack) {
        syncLiveFlags();
        ++trackStateVersion_;
        emit trackCountChanged();
        emit trackStateChanged();
    }
    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(videoClip.id);
    emit timelineChanged();
    return videoClip.id;
}

int TimelineModel::addAudioClipAt(
    const QString& sourcePath,
    const QString& fileName,
    qint64 durationMs,
    int audioTrackIndex,
    qint64 desiredStartMs) {
    if (sourcePath.isEmpty() || durationMs <= 0) return -1;

    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = std::clamp(audioTrackIndex, 0, static_cast<int>(audioTracks_.size()) - 1);
    const qint64 startMs = desiredStartMs < 0
        ? trackEndMs(true, safeTrack)
        : resolveNonOverlappingStart(true, safeTrack, desiredStartMs, durationMs, -1);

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
    clip.isAudio = true;
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

int TimelineModel::addTextClipAt(
    const QString& text,
    int trackIndex,
    qint64 desiredStartMs,
    qint64 durationMs,
    double aspectRatio) {
    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = std::clamp(trackIndex, 0, static_cast<int>(tracks_.size()) - 1);
    const qint64 dur = std::max<qint64>(200, durationMs);
    const qint64 startMs = resolveNonOverlappingStart(false, safeTrack, desiredStartMs, dur, -1);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath.clear();
    clip.fileName = makeTextDisplayName(text);
    clip.startMs = startMs;
    clip.inMs = 0;
    clip.outMs = dur;
    clip.durationMs = dur;
    clip.sourceDurationMs = std::max<qint64>(3600000, dur);
    clip.aspectRatio = aspectRatio > 0.0 ? aspectRatio : (16.0 / 9.0);
    clip.isText = true;
    clip.isAudio = false;
    clip.textContent = text;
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

    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    const int trackLimit = clip.isAudio
        ? static_cast<int>(audioTracks_.size()) - 1
        : static_cast<int>(tracks_.size()) - 1;
    const int safeTrack = std::clamp(targetTrackIndex, 0, trackLimit);
    const qint64 clampedTarget = std::max<qint64>(0, targetStartMs);
    const qint64 resolvedStart = resolveNonOverlappingStart(clip.isAudio, safeTrack, clampedTarget, clip.durationMs, clipId);

    const int partnerRow = clip.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    qint64 partnerStart = 0;
    bool partnerChanged = false;
    if (partnerRow >= 0) {
        const TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partnerStart = hasOverlap(partner.isAudio, partner.trackIndex, resolvedStart, partner.durationMs, partner.id)
            ? resolveNonOverlappingStart(partner.isAudio, partner.trackIndex, resolvedStart, partner.durationMs, partner.id)
            : resolvedStart;
        partnerChanged = partner.startMs != partnerStart;
    }

    if (clip.trackIndex == safeTrack && clip.startMs == resolvedStart && !partnerChanged) return false;

    pushUndoSnapshot(captureSnapshot());
    clip.trackIndex = safeTrack;
    clip.startMs = resolvedStart;
    if (partnerRow >= 0 && partnerChanged) {
        clips_[static_cast<size_t>(partnerRow)].startMs = partnerStart;
        emit dataChanged(index(partnerRow), index(partnerRow), {StartMsRole});
    }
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
    if (clip.isText) minStart = 0;
    for (const auto& other : clips_) {
        if (other.id == clipId || other.isAudio != clip.isAudio || other.trackIndex != clip.trackIndex) continue;
        const qint64 oEnd = other.startMs + other.durationMs;
        if (oEnd <= clip.startMs) {
            minStart = std::max(minStart, oEnd);
        }
    }

    const qint64 maxStart = origEnd - safeMin;
    const qint64 clampedStart = std::clamp(newStartMs, minStart, maxStart);
    if (clampedStart == clip.startMs) return false;

    const qint64 delta = clampedStart - clip.startMs;
    const int partnerRow = clip.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool applyPartner = false;
    qint64 partnerStart = 0;
    qint64 partnerIn = 0;
    qint64 partnerDur = 0;
    if (partnerRow >= 0) {
        const TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partnerStart = partner.startMs + delta;
        partnerIn = partner.inMs + delta;
        partnerDur = partner.durationMs - delta;
        applyPartner = partnerStart >= 0 && partnerIn >= 0 && partnerDur >= safeMin &&
            !hasOverlap(partner.isAudio, partner.trackIndex, partnerStart, partnerDur, partner.id);
    }

    pushUndoSnapshot(captureSnapshot());
    clip.startMs = clampedStart;
    clip.inMs += delta;
    clip.durationMs = origEnd - clampedStart;
    if (clip.isText) {
        clip.inMs = 0;
        clip.outMs = clip.durationMs;
        clip.sourceDurationMs = std::max<qint64>(clip.sourceDurationMs, clip.durationMs);
    }
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.startMs = partnerStart;
        partner.inMs = partnerIn;
        partner.durationMs = partnerDur;
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        emit dataChanged(index(partnerRow), index(partnerRow), {StartMsRole, InMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    }
    recomputeTotalDuration();

    emit dataChanged(index(row), index(row), {StartMsRole, InMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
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
    if (clip.isText) maxEnd = clip.startMs + 3600000;

    for (const auto& other : clips_) {
        if (other.id == clipId || other.isAudio != clip.isAudio || other.trackIndex != clip.trackIndex) continue;
        if (other.startMs >= clip.startMs + clip.durationMs) {
            maxEnd = std::min(maxEnd, other.startMs);
        }
    }

    const qint64 minEnd = clip.startMs + safeMin;
    const qint64 clampedEnd = std::clamp(newEndMs, minEnd, maxEnd);
    const qint64 newDur = clampedEnd - clip.startMs;
    if (newDur == clip.durationMs) return false;

    const qint64 delta = newDur - clip.durationMs;
    const int partnerRow = clip.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool applyPartner = false;
    qint64 partnerDur = 0;
    if (partnerRow >= 0) {
        const TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partnerDur = partner.durationMs + delta;
        const qint64 partnerSrcLimit = partner.sourceDurationMs > 0 ? partner.sourceDurationMs : partner.outMs;
        applyPartner = partnerDur >= safeMin && partner.inMs + partnerDur <= partnerSrcLimit &&
            !hasOverlap(partner.isAudio, partner.trackIndex, partner.startMs, partnerDur, partner.id);
    }

    pushUndoSnapshot(captureSnapshot());
    clip.durationMs = newDur;
    clip.outMs = clip.inMs + newDur;
    if (clip.isText) clip.sourceDurationMs = std::max<qint64>(clip.sourceDurationMs, clip.durationMs);
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.durationMs = partnerDur;
        partner.outMs = partner.inMs + partnerDur;
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        emit dataChanged(index(partnerRow), index(partnerRow), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    }
    recomputeTotalDuration();

    emit dataChanged(index(row), index(row), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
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
        if (!c.isAudio && !isTrackVisible(c.trackIndex)) continue;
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
    const TimelineClip check = clips_[static_cast<size_t>(targetIdx)];
    if (posMs < check.startMs + safeMin || posMs > check.startMs + check.durationMs - safeMin) {
        return false;
    }

    const int partnerIdx = check.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool splitPartner = false;
    if (partnerIdx >= 0) {
        const TimelineClip& partner = clips_[static_cast<size_t>(partnerIdx)];
        splitPartner = posMs >= partner.startMs + safeMin &&
            posMs <= partner.startMs + partner.durationMs - safeMin;
    }

    pushUndoSnapshot(captureSnapshot());

    const int newGroupId = (splitPartner && check.linkGroupId > 0)
        ? nextLinkGroupId_++
        : check.linkGroupId;
    auto makeRight = [&](int row) {
        TimelineClip& left = clips_[static_cast<size_t>(row)];
        TimelineClip right = left;
        const qint64 leftDur = posMs - left.startMs;
        right.id = nextClipId_++;
        right.startMs = posMs;
        right.inMs = left.inMs + leftDur;
        right.durationMs = left.durationMs - leftDur;
        right.outMs = right.inMs + right.durationMs;
        right.linkGroupId = newGroupId;
        left.outMs = left.inMs + leftDur;
        left.durationMs = leftDur;
        left.fadeInMs = std::min(left.fadeInMs, left.durationMs);
        left.fadeOutMs = 0;
        right.fadeInMs = 0;
        right.fadeOutMs = std::min(right.fadeOutMs, right.durationMs);
        return right;
    };

    std::vector<TimelineClip> newRights;
    newRights.push_back(makeRight(targetIdx));
    emit dataChanged(index(targetIdx), index(targetIdx), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    if (splitPartner) {
        newRights.push_back(makeRight(partnerIdx));
        emit dataChanged(index(partnerIdx), index(partnerIdx), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    }

    const int insertRow = static_cast<int>(clips_.size());
    const int rightClipId = newRights.front().id;
    beginInsertRows(QModelIndex(), insertRow, insertRow + static_cast<int>(newRights.size()) - 1);
    for (auto& right : newRights) {
        clips_.push_back(std::move(right));
    }
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(rightClipId);
    emit timelineChanged();
    return true;
}

bool TimelineModel::rippleDeleteClip(int clipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    pushUndoSnapshot(captureSnapshot());
    const TimelineClip removed = clips_[static_cast<size_t>(row)];
    const int partnerRow = removed.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    std::vector<TimelineClip> removedClips{ removed };
    if (partnerRow >= 0) {
        removedClips.push_back(clips_[static_cast<size_t>(partnerRow)]);
    }

    std::vector<int> removeRows{ row };
    if (partnerRow >= 0) removeRows.push_back(partnerRow);
    std::sort(removeRows.begin(), removeRows.end(), std::greater<int>());
    for (const int r : removeRows) {
        beginRemoveRows(QModelIndex(), r, r);
        clips_.erase(clips_.begin() + r);
        endRemoveRows();
    }

    for (size_t i = 0; i < clips_.size(); ++i) {
        for (const auto& r : removedClips) {
            if (clips_[i].isAudio == r.isAudio && clips_[i].trackIndex == r.trackIndex &&
                clips_[i].startMs > r.startMs) {
                clips_[i].startMs = std::max<qint64>(0, clips_[i].startMs - r.durationMs);
                emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {StartMsRole});
                break;
            }
        }
    }

    recomputeTotalDuration();
    if (clips_.empty()) {
        setPlaying(false);
        setSelectedClipId(-1);
    } else if (!clipById(selectedClipId_)) {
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

    if (recordUndo || inUndoGroup_) {
        pushUndoSnapshot(captureSnapshot());
    }

    c.scale = nScale;
    c.offsetX = nX;
    c.offsetY = nY;
    c.opacity = nOp;
    c.volume = nVol;
    emit dataChanged(index(row), index(row), {ScaleRole, OffsetXRole, OffsetYRole, OpacityRole, VolumeRole});
    if (c.linkGroupId > 0) {
        const int partnerRow = partnerIndexOfClip(clipId);
        if (partnerRow >= 0) {
            clips_[static_cast<size_t>(partnerRow)].volume = nVol;
            emit dataChanged(index(partnerRow), index(partnerRow), {VolumeRole});
        }
    }
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateClipFades(int clipId, qint64 fadeInMs, qint64 fadeOutMs, bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const qint64 maxFade = std::max<qint64>(0, c.durationMs);
    const qint64 nIn = std::clamp<qint64>(fadeInMs, 0, maxFade);
    const qint64 nOut = std::clamp<qint64>(fadeOutMs, 0, maxFade);
    if (c.fadeInMs == nIn && c.fadeOutMs == nOut) return false;

    if (recordUndo || inUndoGroup_) {
        pushUndoSnapshot(captureSnapshot());
    }

    c.fadeInMs = nIn;
    c.fadeOutMs = nOut;
    emit dataChanged(index(row), index(row), {FadeInMsRole, FadeOutMsRole});
    if (c.linkGroupId > 0) {
        const int partnerRow = partnerIndexOfClip(clipId);
        if (partnerRow >= 0) {
            TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
            const qint64 partnerMax = std::max<qint64>(0, partner.durationMs);
            partner.fadeInMs = std::clamp<qint64>(nIn, 0, partnerMax);
            partner.fadeOutMs = std::clamp<qint64>(nOut, 0, partnerMax);
            emit dataChanged(index(partnerRow), index(partnerRow), {FadeInMsRole, FadeOutMsRole});
        }
    }
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateClipText(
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
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isText) return false;
    const int nSize = std::clamp(fontSize, 16, 240);
    const int nOutline = std::clamp(outlineWidth, 0, 16);
    const int nAlign = std::clamp(textAlign, 0, 2);
    if (c.textContent == textContent && c.fontFamily == fontFamily && c.fontSize == nSize &&
        c.fontBold == fontBold && c.textColor == textColor && c.outlineColor == outlineColor &&
        c.outlineWidth == nOutline && c.bgColor == bgColor && c.textAlign == nAlign) {
        return false;
    }

    if (recordUndo || inUndoGroup_) {
        pushUndoSnapshot(captureSnapshot());
    }

    c.textContent = textContent;
    c.fontFamily = fontFamily;
    c.fontSize = nSize;
    c.fontBold = fontBold;
    c.textColor = textColor;
    c.outlineColor = outlineColor;
    c.outlineWidth = nOutline;
    c.bgColor = bgColor;
    c.textAlign = nAlign;
    c.fileName = makeTextDisplayName(textContent);
    emit dataChanged(index(row), index(row), {FileNameRole, TextContentRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::applyCrossDissolveWithPrevious(int clipId, qint64 overlapMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    int mainRow = row;
    if (clips_[static_cast<size_t>(row)].isAudio) {
        const int videoRow = partnerIndexOfClip(clipId);
        if (videoRow >= 0 && !clips_[static_cast<size_t>(videoRow)].isAudio) {
            mainRow = videoRow;
        }
    }
    TimelineClip& mainClip = clips_[static_cast<size_t>(mainRow)];
    if (mainClip.isAudio) return false;

    int prevRow = -1;
    qint64 bestEnd = -1;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        const TimelineClip& p = clips_[static_cast<size_t>(i)];
        if (p.id == mainClip.id || p.isAudio || p.trackIndex != mainClip.trackIndex) continue;
        const qint64 pEnd = p.startMs + p.durationMs;
        if (pEnd <= mainClip.startMs + 40 && pEnd > bestEnd) {
            bestEnd = pEnd;
            prevRow = i;
        }
    }
    if (prevRow < 0) return false;

    const TimelineClip prevCopy = clips_[static_cast<size_t>(prevRow)];
    if (prevCopy.durationMs < 200 || mainClip.durationMs < 200) return false;
    const qint64 ov = std::min<qint64>({overlapMs, prevCopy.durationMs / 2, mainClip.durationMs / 2});
    if (ov < 40) return false;

    const int maxTracks = cernia::timeline::LiveTrackFlags::kMaxTracks;
    int dstV = mainClip.trackIndex + 1;
    if (mainClip.trackIndex + 1 >= maxTracks) dstV = mainClip.trackIndex - 1;
    if (dstV < 0 || dstV >= maxTracks) return false;

    const qint64 newStart = std::max<qint64>(0, prevCopy.startMs + prevCopy.durationMs - ov);
    if (hasOverlap(false, dstV, newStart, mainClip.durationMs, mainClip.id)) {
        int alt = -1;
        for (int ti = 0; ti < maxTracks; ++ti) {
            if (ti == mainClip.trackIndex || ti == dstV) continue;
            if (isTrackEmpty(ti) && !hasOverlap(false, ti, newStart, mainClip.durationMs, mainClip.id)) {
                alt = ti;
                break;
            }
        }
        if (alt < 0) return false;
        dstV = alt;
    }

    pushUndoSnapshot(captureSnapshot());
    while (static_cast<int>(tracks_.size()) <= dstV) {
        if (addTrack() < 0) return false;
    }

    mainClip.trackIndex = dstV;
    mainClip.startMs = newStart;
    mainClip.fadeInMs = ov;
    emit dataChanged(index(mainRow), index(mainRow), {TrackIndexRole, StartMsRole, FadeInMsRole});

    const int cAudRow = partnerIndexOfClip(mainClip.id);
    const int prevAudRow = partnerIndexOfClip(prevCopy.id);
    if (cAudRow >= 0 && prevAudRow >= 0 &&
        clips_[static_cast<size_t>(cAudRow)].isAudio && clips_[static_cast<size_t>(prevAudRow)].isAudio) {
        clips_[static_cast<size_t>(prevAudRow)].fadeOutMs = std::max(clips_[static_cast<size_t>(prevAudRow)].fadeOutMs, ov);
        TimelineClip& cAud = clips_[static_cast<size_t>(cAudRow)];
        const int prevAudioTrack = clips_[static_cast<size_t>(prevAudRow)].trackIndex;
        int dstA = -1;
        const int aCount = static_cast<int>(audioTracks_.size());
        for (int ti = 0; ti < aCount; ++ti) {
            if (ti == prevAudioTrack) continue;
            if (!hasOverlap(true, ti, newStart, cAud.durationMs, cAud.id)) {
                dstA = ti;
                break;
            }
        }
        if (dstA < 0 && aCount < maxTracks) {
            dstA = addAudioTrack();
        }
        if (dstA >= 0) {
            cAud.trackIndex = dstA;
            cAud.startMs = newStart;
            cAud.fadeInMs = ov;
            emit dataChanged(index(cAudRow), index(cAudRow), {TrackIndexRole, StartMsRole, FadeInMsRole});
        }
        emit dataChanged(index(prevAudRow), index(prevAudRow), {FadeOutMsRole});
    }

    recomputeTotalDuration();
    emit trackCountChanged();
    emit timelineChanged();
    return true;
}

void TimelineModel::fillClipboardFromClip(int clipId) {
    clipboard_.clear();
    const int row = indexOfClip(clipId);
    if (row < 0) return;
    clipboard_.push_back(clips_[static_cast<size_t>(row)]);
    if (clips_[static_cast<size_t>(row)].linkGroupId > 0) {
        const int partnerRow = partnerIndexOfClip(clipId);
        if (partnerRow >= 0) clipboard_.push_back(clips_[static_cast<size_t>(partnerRow)]);
    }
}

bool TimelineModel::copySelectedClip() {
    if (!clipById(selectedClipId_)) return false;
    fillClipboardFromClip(selectedClipId_);
    emit clipboardChanged();
    return true;
}

int TimelineModel::pasteClipAt(qint64 posMs) {
    if (clipboard_.empty()) return -1;

    pushUndoSnapshot(captureSnapshot());
    const qint64 basePos = std::max<qint64>(0, posMs);
    bool hasLink = false;
    for (const auto& c : clipboard_) {
        if (c.linkGroupId > 0) hasLink = true;
    }
    const int newGroupId = hasLink ? nextLinkGroupId_++ : 0;
    qint64 baseStart = -1;
    std::vector<TimelineClip> copies;
    copies.reserve(clipboard_.size());
    for (TimelineClip copy : clipboard_) {
        copy.id = nextClipId_++;
        copy.linkGroupId = copy.linkGroupId > 0 ? newGroupId : 0;
        const int trackLimit = copy.isAudio
            ? static_cast<int>(audioTracks_.size()) - 1
            : static_cast<int>(tracks_.size()) - 1;
        copy.trackIndex = std::clamp(copy.trackIndex, 0, trackLimit);
        if (baseStart < 0) {
            baseStart = resolveNonOverlappingStart(copy.isAudio, copy.trackIndex, basePos, copy.durationMs, -1);
            copy.startMs = baseStart;
        } else {
            copy.startMs = hasOverlap(copy.isAudio, copy.trackIndex, baseStart, copy.durationMs, -1)
                ? resolveNonOverlappingStart(copy.isAudio, copy.trackIndex, baseStart, copy.durationMs, -1)
                : baseStart;
        }
        copies.push_back(std::move(copy));
    }

    const int row = static_cast<int>(clips_.size());
    const int firstClipId = copies.front().id;
    beginInsertRows(QModelIndex(), row, row + static_cast<int>(copies.size()) - 1);
    for (auto& copy : copies) {
        clips_.push_back(std::move(copy));
    }
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(firstClipId);
    emit timelineChanged();
    return firstClipId;
}

int TimelineModel::duplicateSelectedClip() {
    const TimelineClip* c = clipById(selectedClipId_);
    if (!c) return -1;
    const qint64 pastePos = c->startMs + c->durationMs;
    fillClipboardFromClip(selectedClipId_);
    emit clipboardChanged();
    return pasteClipAt(pastePos);
}

bool TimelineModel::unlinkClip(int clipId) {
    const TimelineClip* clip = clipById(clipId);
    if (!clip || clip->linkGroupId <= 0) return false;

    const int gid = clip->linkGroupId;
    pushUndoSnapshot(captureSnapshot());
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        if (clips_[static_cast<size_t>(i)].linkGroupId != gid) continue;
        clips_[static_cast<size_t>(i)].linkGroupId = 0;
        emit dataChanged(index(i), index(i), {LinkGroupIdRole});
    }
    emit countChanged();
    emit timelineChanged();
    return true;
}

int TimelineModel::logicalClipCount() const {
    int total = 0;
    for (const auto& c : clips_) {
        if (!c.isAudio) {
            ++total;
            continue;
        }
        if (c.linkGroupId <= 0) {
            ++total;
            continue;
        }
        bool hasLinkedVideo = false;
        for (const auto& other : clips_) {
            if (!other.isAudio && other.linkGroupId == c.linkGroupId) {
                hasLinkedVideo = true;
                break;
            }
        }
        if (!hasLinkedVideo) {
            ++total;
        }
    }
    return total;
}

int TimelineModel::selectedLinkGroupId() const {
    const TimelineClip* clip = clipById(selectedClipId_);
    return clip ? clip->linkGroupId : 0;
}

bool TimelineModel::hasAudioClips() const {
    for (const auto& clip : clips_) {
        if (clip.isAudio) return true;
    }
    return false;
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
    const TimelineClip removed = clips_[static_cast<size_t>(row)];
    const int partnerRow = removed.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    std::vector<int> removeRows{ row };
    if (partnerRow >= 0) removeRows.push_back(partnerRow);
    std::sort(removeRows.begin(), removeRows.end(), std::greater<int>());
    for (const int r : removeRows) {
        beginRemoveRows(QModelIndex(), r, r);
        clips_.erase(clips_.begin() + r);
        endRemoveRows();
    }

    recomputeTotalDuration();
    if (clips_.empty()) {
        setPlaying(false);
        setSelectedClipId(-1);
    } else if (!clipById(selectedClipId_)) {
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
        if (c.isText) continue;
        if (normalizePathKey(c.sourcePath) == key) {
            anyMatch = true;
            break;
        }
    }
    if (!anyMatch) return 0;

    pushUndoSnapshot(captureSnapshot());
    int removed = 0;
    for (int i = static_cast<int>(clips_.size()) - 1; i >= 0; --i) {
        if (clips_[static_cast<size_t>(i)].isText) continue;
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
    int nextClipId,
    const std::vector<TrackState>& audioTracks) {
    beginResetModel();
    tracks_ = tracks;
    if (tracks_.empty()) {
        tracks_ = { TrackState{}, TrackState{} };
    }
    if (static_cast<int>(tracks_.size()) > cernia::timeline::LiveTrackFlags::kMaxTracks) {
        tracks_.resize(static_cast<size_t>(cernia::timeline::LiveTrackFlags::kMaxTracks));
    }
    audioTracks_ = audioTracks;
    if (audioTracks_.empty()) {
        audioTracks_ = { TrackState{}, TrackState{} };
    }
    if (static_cast<int>(audioTracks_.size()) > cernia::timeline::LiveTrackFlags::kMaxTracks) {
        audioTracks_.resize(static_cast<size_t>(cernia::timeline::LiveTrackFlags::kMaxTracks));
    }

    clips_ = clips;
    int maxId = 0;
    int maxLinkGroupId = 0;
    for (auto& c : clips_) {
        const int trackLimit = c.isAudio
            ? static_cast<int>(audioTracks_.size()) - 1
            : static_cast<int>(tracks_.size()) - 1;
        c.trackIndex = std::clamp(c.trackIndex, 0, trackLimit);
        maxId = std::max(maxId, c.id);
        maxLinkGroupId = std::max(maxLinkGroupId, c.linkGroupId);
    }
    nextClipId_ = std::max(nextClipId, maxId + 1);
    nextLinkGroupId_ = std::max(1, maxLinkGroupId + 1);
    selectedClipId_ = -1;
    isPlaying_ = false;
    undoStack_.clear();
    redoStack_.clear();
    inUndoGroup_ = false;
    pendingGroupSnapshot_.reset();
    clipboard_.clear();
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
    if (oldKey.isEmpty()) return 0;
    int updated = 0;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        TimelineClip& c = clips_[static_cast<size_t>(i)];
        if (c.isText) continue;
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
    if (key.isEmpty()) return;
    bool changed = false;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        TimelineClip& c = clips_[static_cast<size_t>(i)];
        if (c.isText) continue;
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
        if (clip.isAudio) continue;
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
            entry.opacity = clip.opacity * computeFadeFactor(probeMs - clip.startMs, clip.durationMs, clip.fadeInMs, clip.fadeOutMs);
            entry.volume = clip.volume;
            entry.isText = clip.isText;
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
        if (clip.isAudio) continue;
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
        if (!c.isAudio && !c.isText && !c.missing && !c.sourcePath.isEmpty() &&
            c.trackIndex == trackIndex && c.startMs + c.durationMs > start) {
            trackClips.push_back(&c);
        }
    }
    if (trackClips.empty()) return {};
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

std::vector<PlaybackSegment> TimelineModel::buildTrackAudioSegments(int audioTrackIndex, qint64 fromMs) const {
    std::vector<PlaybackSegment> segments;
    if (clips_.empty() || totalDurationMs_ <= 0 ||
        audioTrackIndex < 0 || audioTrackIndex >= static_cast<int>(audioTracks_.size())) {
        return segments;
    }

    std::vector<const TimelineClip*> trackClips;
    for (const auto& c : clips_) {
        if (c.isAudio && !c.missing && c.trackIndex == audioTrackIndex &&
            c.startMs + c.durationMs > fromMs) {
            trackClips.push_back(&c);
        }
    }
    std::sort(trackClips.begin(), trackClips.end(), [](const TimelineClip* a, const TimelineClip* b) {
        return a->startMs < b->startMs;
    });

    for (const TimelineClip* c : trackClips) {
        const qint64 cStart = std::max(fromMs, c->startMs);
        const qint64 cEnd = c->startMs + c->durationMs;
        if (cEnd <= cStart) continue;
        const qint64 srcIn = (cStart - c->startMs) + c->inMs;
        segments.push_back(PlaybackSegment{cStart, cEnd, c->id, audioTrackIndex, c->sourcePath, srcIn, c->aspectRatio, false, c->volume,
                                           c->fadeInMs, c->fadeOutMs, c->startMs, c->durationMs});
    }
    return segments;
}

qint64 TimelineModel::trackEndMs(bool isAudio, int trackIndex) const {
    qint64 end = 0;
    for (const auto& clip : clips_) {
        if (clip.isAudio == isAudio && clip.trackIndex == trackIndex) {
            end = std::max(end, clip.startMs + clip.durationMs);
        }
    }
    return end;
}

bool TimelineModel::hasOverlap(bool isAudio, int trackIndex, qint64 startMs, qint64 durationMs, int ignoreClipId) const {
    const qint64 endMs = startMs + durationMs;
    for (const auto& clip : clips_) {
        if (clip.id == ignoreClipId || clip.isAudio != isAudio || clip.trackIndex != trackIndex) continue;
        if (startMs < clip.startMs + clip.durationMs && endMs > clip.startMs) return true;
    }
    return false;
}

qint64 TimelineModel::resolveNonOverlappingStart(
    bool isAudio,
    int trackIndex,
    qint64 desiredStartMs,
    qint64 durationMs,
    int ignoreClipId) const {
    const qint64 clamped = std::max<qint64>(0, desiredStartMs);
    if (!hasOverlap(isAudio, trackIndex, clamped, durationMs, ignoreClipId)) return clamped;

    std::vector<std::pair<qint64, qint64>> intervals;
    for (const auto& clip : clips_) {
        if (clip.id == ignoreClipId || clip.isAudio != isAudio || clip.trackIndex != trackIndex) continue;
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

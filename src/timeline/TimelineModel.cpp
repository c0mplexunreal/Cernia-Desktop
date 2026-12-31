#include "timeline/TimelineModel.h"

#include <QDir>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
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

QString shapeDisplayName(const QString& shapeType) {
    if (shapeType == QStringLiteral("rect")) return QStringLiteral("Rectangle");
    if (shapeType == QStringLiteral("ellipse")) return QStringLiteral("Ellipse");
    if (shapeType == QStringLiteral("triangle")) return QStringLiteral("Triangle");
    if (shapeType == QStringLiteral("diamond")) return QStringLiteral("Diamond");
    if (shapeType == QStringLiteral("pentagon")) return QStringLiteral("Pentagon");
    if (shapeType == QStringLiteral("hexagon")) return QStringLiteral("Hexagon");
    if (shapeType == QStringLiteral("octagon")) return QStringLiteral("Octagon");
    if (shapeType == QStringLiteral("polygon")) return QStringLiteral("Polygon");
    if (shapeType == QStringLiteral("star")) return QStringLiteral("Star");
    if (shapeType == QStringLiteral("arrow")) return QStringLiteral("Arrow");
    if (shapeType == QStringLiteral("plus")) return QStringLiteral("Plus");
    if (shapeType == QStringLiteral("heart")) return QStringLiteral("Heart");
    if (shapeType == QStringLiteral("ring")) return QStringLiteral("Ring");
    if (shapeType == QStringLiteral("pie")) return QStringLiteral("Pie");
    if (shapeType == QStringLiteral("speechBubble")) return QStringLiteral("Speech Bubble");
    if (shapeType == QStringLiteral("line")) return QStringLiteral("Line");
    if (shapeType == QStringLiteral("vectorPath")) return QStringLiteral("Vector Path");
    if (shapeType == QStringLiteral("freehand")) return QStringLiteral("Freehand");
    return QStringLiteral("Rounded Rect");
}

int findKeyframeIndex(const std::vector<cernia::timeline::Keyframe>& track, qint64 relMs, qint64 toleranceMs = 15) {
    for (int i = 0; i < static_cast<int>(track.size()); ++i) {
        const qint64 diff = track[static_cast<size_t>(i)].timeMs - relMs;
        if (diff >= -toleranceMs && diff <= toleranceMs) return i;
    }
    return -1;
}

int findKeyframeAtOrBefore(const std::vector<cernia::timeline::Keyframe>& track, qint64 relMs) {
    int best = -1;
    for (int i = 0; i < static_cast<int>(track.size()); ++i) {
        if (track[static_cast<size_t>(i)].timeMs <= relMs) best = i;
        else break;
    }
    return best;
}

int keyframeGroupForProp(const std::string& prop) {
    if (prop == "textColor" || prop == "fillColor2" || prop == "fillGradientAngle") return 1;
    if (prop == "outlineColor" || prop == "outlineWidth" || prop == "borderColor" ||
        prop == "borderWidth" || prop.rfind("shadow", 0) == 0) return 2;
    if (prop == "opacity") return 3;
    if (prop == "speed") return 7;
    if (prop == "fontSize" || prop == "letterSpacing" || prop == "lineHeight" ||
        prop == "shapeWidth" || prop == "shapeHeight" ||
        prop == "cornerRadius" || prop == "trimStart" || prop == "trimEnd" || prop == "trimOffset" || prop == "volume") return 5;
    if (prop.rfind("fx:", 0) == 0) return 6;
    return 4;
}

void applyEasingSpec(
    cernia::timeline::Keyframe& kf,
    const QString& easeType,
    double x1,
    double y1,
    double x2,
    double y2,
    double p1,
    double p2,
    bool reversed) {
    kf.easeType = easeType.isEmpty() ? QStringLiteral("bezier") : easeType;
    kf.easeX1 = std::clamp(x1, 0.0, 1.0);
    kf.easeY1 = std::clamp(y1, -2.0, 3.0);
    kf.easeX2 = std::clamp(x2, 0.0, 1.0);
    kf.easeY2 = std::clamp(y2, -2.0, 3.0);
    kf.easeParam1 = p1;
    kf.easeParam2 = p2;
    kf.easeReversed = reversed;
}

void upsertIfAnimated(
    TimelineClip& clip,
    const char* prop,
    qint64 relMs,
    double value,
    const QString& colorValue = {}) {
    const auto it = clip.keyframes.find(prop);
    if (it == clip.keyframes.end()) return;
    cernia::timeline::upsertKeyframe(it->second, relMs, value, colorValue);
}

double keyframePropValue(const TimelineClip& clip, const std::string& prop, QString* colorOut) {
    if (prop == "offsetX") return clip.offsetX;
    if (prop == "offsetY") return clip.offsetY;
    if (prop == "rotationDeg") return clip.rotationDeg;
    if (prop == "offsetZ") return clip.offsetZ;
    if (prop == "skewX") return clip.skewX;
    if (prop == "skewY") return clip.skewY;
    if (prop == "scaleX") return clip.scale;
    if (prop == "scaleY") return clip.scaleY;
    if (prop == "pivotX") return clip.pivotX;
    if (prop == "pivotY") return clip.pivotY;
    if (prop == "opacity") return clip.opacity;
    if (prop == "speed") return clip.speed;
    if (prop == "volume") return clip.volume;
    if (prop == "outlineWidth") return clip.outlineWidth;
    if (prop == "fillGradientAngle") return clip.fillGradientAngle;
    if (prop == "borderWidth") return clip.borderWidth;
    if (prop == "shadowAlpha") return clip.shadowAlpha;
    if (prop == "shadowBlur") return clip.shadowBlur;
    if (prop == "shadowOffsetX") return clip.shadowOffsetX;
    if (prop == "shadowOffsetY") return clip.shadowOffsetY;
    if (prop == "shapeWidth") return clip.shapeWidth;
    if (prop == "shapeHeight") return clip.shapeHeight;
    if (prop == "cornerRadius") return clip.cornerRadius;
    if (prop == "trimStart") return clip.trimStart;
    if (prop == "trimEnd") return clip.trimEnd;
    if (prop == "trimOffset") return clip.trimOffset;
    if (prop == "fontSize") return clip.fontSize;
    if (prop == "letterSpacing") return clip.letterSpacing;
    if (prop == "lineHeight") return clip.lineHeight;
    if (prop == "textColor") {
        if (colorOut) *colorOut = clip.textColor;
        return 0.0;
    }
    if (prop == "outlineColor") {
        if (colorOut) *colorOut = clip.outlineColor;
        return 0.0;
    }
    if (prop == "shadowColor") {
        if (colorOut) *colorOut = clip.shadowColor;
        return 0.0;
    }
    if (prop == "fillColor2") {
        if (colorOut) *colorOut = clip.fillColor2;
        return 0.0;
    }
    if (prop == "borderColor") {
        if (colorOut) *colorOut = clip.borderColor;
        return 0.0;
    }
    if (prop.rfind("fx:", 0) == 0) {
        const size_t sep2 = prop.find(':', 3);
        if (sep2 != std::string::npos) {
            const int fxId = std::atoi(prop.substr(3, sep2 - 3).c_str());
            const std::string field = prop.substr(sep2 + 1);
            for (const auto& ef : clip.effects) {
                if (ef.id != fxId) continue;
                if (field == "p1") return ef.param1;
                if (field == "p2") return ef.param2;
                if (field == "p3") return ef.param3;
                if (field == "p4") return ef.param4;
                if (field == "color") {
                    if (colorOut) *colorOut = ef.colorParam;
                    return 0.0;
                }
            }
        }
    }
    return 0.0;
}

void shiftClipKeyframes(TimelineClip& clip, qint64 deltaMs, qint64 maxMs) {
    for (auto& entry : clip.keyframes) {
        for (cernia::timeline::Keyframe& kf : entry.second) {
            kf.timeMs = std::clamp<qint64>(kf.timeMs - deltaMs, 0, maxMs);
        }
    }
}

void clampClipKeyframes(TimelineClip& clip, qint64 maxMs) {
    for (auto& entry : clip.keyframes) {
        for (cernia::timeline::Keyframe& kf : entry.second) {
            kf.timeMs = std::clamp<qint64>(kf.timeMs, 0, maxMs);
        }
    }
}

void applySpeedToClip(TimelineClip& target, double clampedSpeed) {
    const qint64 baseDur = std::max<qint64>(40, std::llround(target.durationMs * target.speed));
    const qint64 nextDur = std::clamp<qint64>(std::llround(baseDur / clampedSpeed), 40, 3600000);
    const double ratio = target.speed / clampedSpeed;
    for (auto& entry : target.keyframes) {
        for (cernia::timeline::Keyframe& kf : entry.second) {
            kf.timeMs = std::clamp<qint64>(std::llround(kf.timeMs * ratio), 0, nextDur);
        }
    }
    target.speed = clampedSpeed;
    target.durationMs = nextDur;
    target.fadeInMs = std::min(target.fadeInMs, target.durationMs);
    target.fadeOutMs = std::min(target.fadeOutMs, target.durationMs);
}

void splitClipKeyframes(TimelineClip& left, TimelineClip& right, qint64 cutRel) {
    right.keyframes.clear();
    for (auto it = left.keyframes.begin(); it != left.keyframes.end();) {
        const std::string key = it->first;
        std::vector<cernia::timeline::Keyframe> leftTrack;
        std::vector<cernia::timeline::Keyframe> rightTrack;
        for (const auto& kf : it->second) {
            if (kf.timeMs <= cutRel) leftTrack.push_back(kf);
            if (kf.timeMs >= cutRel) {
                cernia::timeline::Keyframe shifted = kf;
                shifted.timeMs -= cutRel;
                rightTrack.push_back(shifted);
            }
        }
        if (leftTrack.empty()) {
            it = left.keyframes.erase(it);
        } else {
            it->second = std::move(leftTrack);
            ++it;
        }
        if (!rightTrack.empty()) right.keyframes[key] = std::move(rightTrack);
    }
}

}

TimelineClip evaluateClipAt(const TimelineClip& clip, qint64 timelineMs) {
    if (clip.keyframes.empty()) return clip;
    TimelineClip eval = clip;
    const qint64 relMs = std::clamp<qint64>(timelineMs - clip.startMs, 0, clip.durationMs);
    const auto num = [&clip, relMs](const char* prop, double fallback) {
        const auto it = clip.keyframes.find(prop);
        if (it == clip.keyframes.end()) return fallback;
        return cernia::timeline::evaluateNumericTrack(it->second, relMs, fallback);
    };
    const auto col = [&clip, relMs](const char* prop, const QString& fallback) {
        const auto it = clip.keyframes.find(prop);
        if (it == clip.keyframes.end()) return fallback;
        return cernia::timeline::evaluateColorTrack(it->second, relMs, fallback);
    };

    eval.offsetX = std::clamp(num("offsetX", clip.offsetX), -1000000.0, 1000000.0);
    eval.offsetY = std::clamp(num("offsetY", clip.offsetY), -1000000.0, 1000000.0);
    eval.rotationDeg = std::clamp(num("rotationDeg", clip.rotationDeg), -36000000.0, 36000000.0);
    eval.offsetZ = std::clamp(num("offsetZ", clip.offsetZ), -1000000.0, 999.0);
    eval.skewX = std::clamp(num("skewX", clip.skewX), -89.9, 89.9);
    eval.skewY = std::clamp(num("skewY", clip.skewY), -89.9, 89.9);
    eval.scale = std::clamp(num("scaleX", clip.scale), 0.0001, 1000.0);
    eval.scaleY = std::clamp(num("scaleY", clip.scaleY), 0.0001, 1000.0);
    eval.pivotX = std::clamp(num("pivotX", clip.pivotX), -1000000.0, 1000000.0);
    eval.pivotY = std::clamp(num("pivotY", clip.pivotY), -1000000.0, 1000000.0);
    eval.opacity = std::clamp(num("opacity", clip.opacity), 0.0, 1.0);
    eval.volume = std::clamp(num("volume", clip.volume), 0.0, 2.0);
    eval.outlineWidth = std::clamp(static_cast<int>(std::lround(num("outlineWidth", clip.outlineWidth))), 0, 32);
    eval.fillGradientAngle = std::clamp(num("fillGradientAngle", clip.fillGradientAngle), 0.0, 360.0);
    eval.borderWidth = std::clamp(static_cast<int>(std::lround(num("borderWidth", clip.borderWidth))), 0, 32);
    eval.shadowAlpha = std::clamp(num("shadowAlpha", clip.shadowAlpha), 0.0, 1.0);
    eval.shadowBlur = std::clamp(static_cast<int>(std::lround(num("shadowBlur", clip.shadowBlur))), 0, 32);
    eval.shadowOffsetX = std::clamp(num("shadowOffsetX", clip.shadowOffsetX), -4096.0, 4096.0);
    eval.shadowOffsetY = std::clamp(num("shadowOffsetY", clip.shadowOffsetY), -4096.0, 4096.0);
    eval.shapeWidth = std::clamp(num("shapeWidth", clip.shapeWidth), 16.0, 4096.0);
    eval.shapeHeight = std::clamp(num("shapeHeight", clip.shapeHeight), 16.0, 4096.0);
    eval.cornerRadius = std::clamp(
        num("cornerRadius", clip.cornerRadius),
        0.0,
        std::min(eval.shapeWidth, eval.shapeHeight) * 0.5);
    eval.trimStart = std::clamp(num("trimStart", clip.trimStart), 0.0, 1.0);
    eval.trimEnd = std::clamp(num("trimEnd", clip.trimEnd), 0.0, 1.0);
    eval.trimOffset = std::clamp(num("trimOffset", clip.trimOffset), -360.0, 360.0);
    eval.fontSize = std::clamp(static_cast<int>(std::lround(num("fontSize", clip.fontSize))), 16, 240);
    eval.letterSpacing = std::clamp(num("letterSpacing", clip.letterSpacing), -20.0, 80.0);
    eval.lineHeight = std::clamp(num("lineHeight", clip.lineHeight), 0.6, 3.0);
    eval.speed = std::clamp(num("speed", clip.speed), 0.05, 4.0);
    eval.textColor = col("textColor", clip.textColor);
    eval.outlineColor = col("outlineColor", clip.outlineColor);
    eval.shadowColor = col("shadowColor", clip.shadowColor);
    eval.fillColor2 = col("fillColor2", clip.fillColor2);
    eval.borderColor = col("borderColor", clip.borderColor);
    for (auto& effect : eval.effects) {
        const std::string prefix = "fx:" + std::to_string(effect.id) + ":";
        if (const auto it = clip.keyframes.find(prefix + "p1"); it != clip.keyframes.end()) {
            effect.param1 = cernia::timeline::evaluateNumericTrack(it->second, relMs, effect.param1);
        }
        if (const auto it = clip.keyframes.find(prefix + "p2"); it != clip.keyframes.end()) {
            effect.param2 = cernia::timeline::evaluateNumericTrack(it->second, relMs, effect.param2);
        }
        if (const auto it = clip.keyframes.find(prefix + "p3"); it != clip.keyframes.end()) {
            effect.param3 = cernia::timeline::evaluateNumericTrack(it->second, relMs, effect.param3);
        }
        if (const auto it = clip.keyframes.find(prefix + "p4"); it != clip.keyframes.end()) {
            effect.param4 = cernia::timeline::evaluateNumericTrack(it->second, relMs, effect.param4);
        }
        if (const auto it = clip.keyframes.find(prefix + "color"); it != clip.keyframes.end()) {
            effect.colorParam = cernia::timeline::evaluateColorTrack(it->second, relMs, effect.colorParam);
        }
    }
    return eval;
}

qint64 integrateClipSourceMs(const TimelineClip& clip, qint64 timelineMs) {
    const qint64 relMs = std::clamp<qint64>(timelineMs - clip.startMs, 0, std::max<qint64>(0, clip.durationMs));
    const auto speedIt = clip.keyframes.find("speed");
    if (speedIt == clip.keyframes.end() || speedIt->second.empty()) {
        const double speed = std::clamp(clip.speed, 0.05, 4.0);
        return clip.inMs + static_cast<qint64>(std::llround(relMs * speed));
    }
    constexpr int kSteps = 32;
    const double dt = static_cast<double>(relMs) / static_cast<double>(kSteps);
    double accum = 0.0;
    double prevS = std::clamp(
        cernia::timeline::evaluateNumericTrack(speedIt->second, 0, clip.speed), 0.05, 4.0);
    for (int i = 1; i <= kSteps; ++i) {
        const qint64 t = static_cast<qint64>(std::llround(dt * i));
        const double curS = std::clamp(
            cernia::timeline::evaluateNumericTrack(speedIt->second, t, clip.speed), 0.05, 4.0);
        accum += 0.5 * (prevS + curS) * dt;
        prevS = curS;
    }
    return clip.inMs + static_cast<qint64>(std::llround(accum));
}

TimelineClip resolveLayerWorldTransform(
    const std::vector<TimelineClip>& allClips,
    const TimelineClip& evalClip,
    qint64 timelineMs) {
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    TimelineClip out = evalClip;
    std::vector<int> visited;
    visited.push_back(evalClip.id);
    int parentId = evalClip.parentClipId;
    int depth = 0;
    while (parentId >= 0 && depth < 8) {
        if (std::find(visited.begin(), visited.end(), parentId) != visited.end()) break;
        visited.push_back(parentId);
        const TimelineClip* parentRaw = nullptr;
        for (const auto& c : allClips) {
            if (c.id == parentId) {
                parentRaw = &c;
                break;
            }
        }
        if (!parentRaw) break;
        const TimelineClip parent = evaluateClipAt(*parentRaw, timelineMs);
        const double sx = out.offsetX * parent.scale * (parent.flipH ? -1.0 : 1.0);
        const double sy = out.offsetY * parent.scaleY * (parent.flipV ? -1.0 : 1.0);
        const double rad = parent.rotationDeg * kDegToRad;
        const double cosR = std::cos(rad);
        const double sinR = std::sin(rad);
        out.offsetX = sx * cosR - sy * sinR + parent.offsetX;
        out.offsetY = sx * sinR + sy * cosR + parent.offsetY;
        out.offsetZ += parent.offsetZ;
        out.rotationDeg += parent.rotationDeg;
        out.scale *= parent.scale;
        out.scaleY *= parent.scaleY;
        parentId = parent.parentClipId;
        ++depth;
    }
    return out;
}

void applyCameraTransform(TimelineClip& worldClip, const TimelineClip& evalCamera) {
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    const double dx = worldClip.offsetX - evalCamera.offsetX;
    const double dy = worldClip.offsetY - evalCamera.offsetY;
    const double rad = -evalCamera.rotationDeg * kDegToRad;
    const double cosR = std::cos(rad);
    const double sinR = std::sin(rad);
    const double invScale = 1.0 / std::max(0.05, evalCamera.scale);
    const double rotX = (dx * cosR - dy * sinR) * invScale;
    const double rotY = (dx * sinR + dy * cosR) * invScale;
    worldClip.offsetX = rotX;
    worldClip.offsetY = rotY;
    worldClip.offsetZ -= evalCamera.offsetZ;
    worldClip.rotationDeg -= evalCamera.rotationDeg;
    worldClip.scale /= std::max(0.05, evalCamera.scale);
    worldClip.scaleY /= std::max(0.05, evalCamera.scaleY);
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
    case LayerOrderRole: return clip.layerOrder;
    case LayerVisibleRole: return clip.layerVisible;
    case LayerLockedRole: return clip.layerLocked;
    case LayerMutedRole: return clip.layerMuted;
    case IsShapeRole: return clip.isShape;
    case ShapeTypeRole: return clip.shapeType;
    case KeyframeTimesRole: {
        std::vector<qint64> times;
        for (const auto& entry : clip.keyframes) {
            for (const auto& kf : entry.second) times.push_back(kf.timeMs);
        }
        std::sort(times.begin(), times.end());
        times.erase(std::unique(times.begin(), times.end()), times.end());
        QVariantList out;
        out.reserve(static_cast<qsizetype>(times.size()));
        for (const qint64 t : times) out.push_back(t);
        return out;
    }
    case ParentClipIdRole: return clip.parentClipId;
    case IsNullRole: return clip.isNull;
    case IsCameraRole: return clip.isCamera;
    case MaskModeRole: return clip.maskMode;
    case GroupIdRole: return clip.groupId;
    case GroupMaskRole: return clip.groupMask;
    case EffectCountRole: {
        int active = 0;
        for (const auto& ef : clip.effects) {
            if (ef.enabled) ++active;
        }
        return active;
    }
    case KeyframeEntriesRole: {
        std::map<qint64, std::vector<int>> groupsByTime;
        for (const auto& entry : clip.keyframes) {
            const int group = keyframeGroupForProp(entry.first);
            for (const auto& kf : entry.second) {
                auto& groups = groupsByTime[kf.timeMs];
                if (std::find(groups.begin(), groups.end(), group) == groups.end()) {
                    groups.push_back(group);
                }
            }
        }
        QVariantList out;
        out.reserve(static_cast<qsizetype>(groupsByTime.size()));
        for (const auto& [timeMs, groups] : groupsByTime) {
            QVariantList groupList;
            groupList.reserve(static_cast<qsizetype>(groups.size()));
            for (const int group : groups) groupList.push_back(group);
            QVariantMap entry;
            entry.insert(QStringLiteral("timeMs"), static_cast<double>(timeMs));
            entry.insert(QStringLiteral("groups"), groupList);
            out.push_back(entry);
        }
        return out;
    }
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
        {LayerOrderRole, "layerOrder"},
        {LayerVisibleRole, "layerVisible"},
        {LayerLockedRole, "layerLocked"},
        {LayerMutedRole, "layerMuted"},
        {IsShapeRole, "isShape"},
        {ShapeTypeRole, "shapeType"},
        {KeyframeTimesRole, "keyframeTimes"},
        {KeyframeEntriesRole, "keyframeEntries"},
        {ParentClipIdRole, "parentClipId"},
        {IsNullRole, "isNull"},
        {IsCameraRole, "isCamera"},
        {MaskModeRole, "maskMode"},
        {GroupIdRole, "groupId"},
        {GroupMaskRole, "groupMask"},
        {EffectCountRole, "effectCount"},
    };
}

TimelineModel::Snapshot TimelineModel::captureSnapshot() const {
    return Snapshot{clips_, tracks_, audioTracks_, selectedClipId_, nextClipId_, nextLinkGroupId_, nextGroupId_, markers_, nextMarkerId_};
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
    nextGroupId_ = std::max(nextGroupId_, snap.nextGroupId);
    markers_ = snap.markers;
    nextMarkerId_ = std::max(1, snap.nextMarkerId);
    pruneSelectedClipIds();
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
    emit markersChanged();
    emit undoRedoChanged();
    emit timelineChanged();
}

void TimelineModel::syncLiveFlags() {
    for (int i = 0; i < cernia::timeline::LiveTrackFlags::kMaxTracks; ++i) {
        const bool vis = i < static_cast<int>(tracks_.size()) ? tracks_[static_cast<size_t>(i)].visible : true;
        const bool mut = i < static_cast<int>(tracks_.size()) ? tracks_[static_cast<size_t>(i)].muted : false;
        const bool sol = i < static_cast<int>(tracks_.size()) ? tracks_[static_cast<size_t>(i)].solo : false;
        liveFlags_->visible[static_cast<size_t>(i)].store(vis, std::memory_order_release);
        liveFlags_->muted[static_cast<size_t>(i)].store(mut, std::memory_order_release);
        liveFlags_->solo[static_cast<size_t>(i)].store(sol, std::memory_order_release);
        const bool audioMut = i < static_cast<int>(audioTracks_.size()) ? audioTracks_[static_cast<size_t>(i)].muted : false;
        const bool audioSol = i < static_cast<int>(audioTracks_.size()) ? audioTracks_[static_cast<size_t>(i)].solo : false;
        liveFlags_->audioMuted[static_cast<size_t>(i)].store(audioMut, std::memory_order_release);
        liveFlags_->audioSolo[static_cast<size_t>(i)].store(audioSol, std::memory_order_release);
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

bool TimelineModel::isAudioTrackSolo(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(audioTracks_.size())) return false;
    return audioTracks_[static_cast<size_t>(trackIndex)].solo;
}

void TimelineModel::setAudioTrackSolo(int trackIndex, bool solo) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(audioTracks_.size())) return;
    if (audioTracks_[static_cast<size_t>(trackIndex)].solo == solo) return;
    audioTracks_[static_cast<size_t>(trackIndex)].solo = solo;
    liveFlags_->audioSolo[static_cast<size_t>(trackIndex)].store(solo, std::memory_order_release);
    ++trackStateVersion_;
    emit trackStateChanged();
    emit clipVisualPropsChanged();
}

void TimelineModel::toggleAudioTrackSolo(int trackIndex) {
    setAudioTrackSolo(trackIndex, !isAudioTrackSolo(trackIndex));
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

bool TimelineModel::isTrackSolo(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return false;
    return tracks_[static_cast<size_t>(trackIndex)].solo;
}

void TimelineModel::setTrackSolo(int trackIndex, bool solo) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(tracks_.size())) return;
    if (tracks_[static_cast<size_t>(trackIndex)].solo == solo) return;
    tracks_[static_cast<size_t>(trackIndex)].solo = solo;
    liveFlags_->solo[static_cast<size_t>(trackIndex)].store(solo, std::memory_order_release);
    ++trackStateVersion_;
    emit trackStateChanged();
    emit clipVisualPropsChanged();
}

void TimelineModel::toggleTrackSolo(int trackIndex) {
    setTrackSolo(trackIndex, !isTrackSolo(trackIndex));
}

bool TimelineModel::isTrackVisibleEffective(int trackIndex) const {
    return liveFlags_->isTrackVisibleEffective(trackIndex);
}

bool TimelineModel::hasAnySolo() const {
    return liveFlags_->hasAnySolo();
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
    clip.fillMode = QStringLiteral("default");
    clip.strokeEnabled = false;
    clip.borderEnabled = false;
    clip.shadowEnabled = false;
    clip.layerOrder = nextLayerOrder();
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
    videoClip.fillMode = QStringLiteral("default");
    videoClip.strokeEnabled = false;
    videoClip.borderEnabled = false;
    videoClip.shadowEnabled = false;
    videoClip.linkGroupId = gid;
    videoClip.layerOrder = nextLayerOrder();

    TimelineClip audioClip = videoClip;
    audioClip.id = nextClipId_++;
    audioClip.trackIndex = chosenATrack;
    audioClip.startMs = audioStartMs;
    audioClip.isAudio = true;
    audioClip.layerOrder = videoClip.layerOrder + 1;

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
    clip.layerOrder = nextLayerOrder();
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
    const qint64 startMs = std::max<qint64>(0, desiredStartMs);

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
    clip.fillMode = QStringLiteral("solid");
    clip.strokeEnabled = true;
    clip.layerOrder = nextLayerOrder();
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

int TimelineModel::addShapeClipAt(
    const QString& shapeType,
    qint64 desiredStartMs,
    qint64 durationMs,
    double aspectRatio) {
    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = 0;
    const qint64 dur = std::max<qint64>(200, durationMs);
    const qint64 startMs = std::max<qint64>(0, desiredStartMs);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath.clear();
    clip.fileName = shapeDisplayName(shapeType);
    clip.startMs = startMs;
    clip.inMs = 0;
    clip.outMs = dur;
    clip.durationMs = dur;
    clip.sourceDurationMs = std::max<qint64>(3600000, dur);
    clip.aspectRatio = aspectRatio > 0.0 ? aspectRatio : (16.0 / 9.0);
    clip.isShape = true;
    clip.isText = false;
    clip.isAudio = false;
    clip.shapeType = shapeType.isEmpty() ? QStringLiteral("roundedRect") : shapeType;
    clip.textColor = QStringLiteral("#e4e4e7");
    clip.outlineWidth = 0;
    clip.fillMode = QStringLiteral("solid");
    clip.strokeEnabled = true;
    clip.layerOrder = nextLayerOrder();
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

int TimelineModel::addVectorClipAt(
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
    qint64 durationMs,
    double aspectRatio) {
    if (pathData.trimmed().isEmpty()) return -1;
    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = 0;
    const qint64 dur = std::max<qint64>(200, durationMs);
    const qint64 startMs = std::max<qint64>(0, desiredStartMs);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath.clear();
    const QString normalizedType = (shapeType == QStringLiteral("freehand"))
        ? QStringLiteral("freehand")
        : QStringLiteral("vectorPath");
    clip.fileName = shapeDisplayName(normalizedType);
    clip.startMs = startMs;
    clip.inMs = 0;
    clip.outMs = dur;
    clip.durationMs = dur;
    clip.sourceDurationMs = std::max<qint64>(3600000, dur);
    clip.aspectRatio = aspectRatio > 0.0 ? aspectRatio : (16.0 / 9.0);
    clip.isShape = true;
    clip.isText = false;
    clip.isAudio = false;
    clip.shapeType = normalizedType;
    clip.vectorPathData = pathData;
    clip.vectorClosed = closed;
    clip.offsetX = std::clamp(offsetX, -1000000.0, 1000000.0);
    clip.offsetY = std::clamp(offsetY, -1000000.0, 1000000.0);
    clip.fillMode = (fillMode == QStringLiteral("solid") || fillMode == QStringLiteral("gradient"))
        ? fillMode
        : QStringLiteral("none");
    clip.fillEnabled = (clip.fillMode != QStringLiteral("none"));
    clip.textColor = fillColor.isEmpty() ? QStringLiteral("#e4e4e7") : fillColor;
    clip.outlineColor = strokeColor.isEmpty() ? QStringLiteral("#ffffff") : strokeColor;
    clip.outlineWidth = std::clamp(strokeWidth, 0, 32);
    clip.strokeEnabled = (clip.outlineWidth > 0);
    clip.strokeCap = QStringLiteral("round");
    clip.strokeJoin = QStringLiteral("round");
    clip.layerOrder = nextLayerOrder();
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

int TimelineModel::addNullLayerAt(qint64 startMs, qint64 durationMs) {
    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = 0;
    const qint64 dur = std::max<qint64>(200, durationMs);
    const qint64 resolvedStart = std::max<qint64>(0, startMs);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath.clear();
    clip.fileName = QStringLiteral("Null Object");
    clip.startMs = resolvedStart;
    clip.inMs = 0;
    clip.outMs = dur;
    clip.durationMs = dur;
    clip.sourceDurationMs = std::max<qint64>(3600000, dur);
    clip.aspectRatio = 16.0 / 9.0;
    clip.isNull = true;
    clip.isAudio = false;
    clip.isText = false;
    clip.isShape = false;
    clip.layerOrder = nextLayerOrder();
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

int TimelineModel::addCameraLayerAt(qint64 startMs, qint64 durationMs) {
    pushUndoSnapshot(captureSnapshot());
    const int safeTrack = 0;
    const qint64 dur = std::max<qint64>(200, durationMs);
    const qint64 resolvedStart = std::max<qint64>(0, startMs);

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row);

    TimelineClip clip;
    clip.id = nextClipId_++;
    clip.trackIndex = safeTrack;
    clip.sourcePath.clear();
    clip.fileName = QStringLiteral("Camera");
    clip.startMs = resolvedStart;
    clip.inMs = 0;
    clip.outMs = dur;
    clip.durationMs = dur;
    clip.sourceDurationMs = std::max<qint64>(3600000, dur);
    clip.aspectRatio = 16.0 / 9.0;
    clip.isCamera = true;
    clip.isAudio = false;
    clip.isText = false;
    clip.isShape = false;
    clip.layerOrder = nextLayerOrder();
    clips_.push_back(clip);

    recomputeTotalDuration();
    endInsertRows();

    emit countChanged();
    emit totalDurationChanged();
    setSelectedClipId(clip.id);
    emit timelineChanged();
    return clip.id;
}

bool TimelineModel::setLayerParent(int clipId, int parentClipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio) return false;
    const int targetParent = parentClipId < 0 ? -1 : parentClipId;
    if (targetParent == clipId) return false;
    if (c.parentClipId == targetParent) return false;
    if (targetParent >= 0) {
        int cursor = targetParent;
        int depth = 0;
        while (cursor >= 0) {
            if (cursor == clipId) return false;
            if (++depth > 8) return false;
            const TimelineClip* up = clipById(cursor);
            if (!up || up->isAudio) return false;
            cursor = up->parentClipId;
        }
    }
    pushUndoSnapshot(captureSnapshot());
    c.parentClipId = targetParent;
    emit dataChanged(index(row), index(row), {ParentClipIdRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::setLayerMaskMode(int clipId, const QString& maskMode) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio || c.isNull || c.isCamera) return false;
    if (maskMode != QStringLiteral("none") && maskMode != QStringLiteral("mask") &&
        maskMode != QStringLiteral("exclude")) {
        return false;
    }
    if (c.maskMode == maskMode) return false;
    pushUndoSnapshot(captureSnapshot());
    c.maskMode = maskMode;
    emit dataChanged(index(row), index(row), {MaskModeRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::moveClip(int clipId, int targetTrackIndex, qint64 targetStartMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;

    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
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
    if (clip.layerLocked) return false;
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
    shiftClipKeyframes(clip, delta, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.startMs = partnerStart;
        partner.inMs = partnerIn;
        partner.durationMs = partnerDur;
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        shiftClipKeyframes(partner, delta, partner.durationMs);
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
    if (clip.layerLocked) return false;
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
    clampClipKeyframes(clip, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.durationMs = partnerDur;
        partner.outMs = partner.inMs + partnerDur;
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        clampClipKeyframes(partner, partner.durationMs);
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
    int nextRightOrder = nextLayerOrder();
    auto makeRight = [&](int row) {
        TimelineClip& left = clips_[static_cast<size_t>(row)];
        TimelineClip right = left;
        const qint64 leftDur = posMs - left.startMs;
        right.id = nextClipId_++;
        right.layerOrder = nextRightOrder++;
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
        splitClipKeyframes(left, right, leftDur);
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

bool TimelineModel::splitAndDeleteLeft(int clipId, qint64 posMs, bool ripple, qint64 minClipMs) {
    const int targetIdx = indexOfClip(clipId);
    if (targetIdx < 0) return false;
    const TimelineClip orig = clips_[static_cast<size_t>(targetIdx)];
    if (orig.layerLocked) return false;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    if (posMs < orig.startMs + safeMin || posMs > orig.startMs + orig.durationMs - safeMin) {
        return false;
    }

    const int partnerIdx = orig.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool cutPartner = false;
    if (partnerIdx >= 0) {
        const TimelineClip& p = clips_[static_cast<size_t>(partnerIdx)];
        cutPartner = !p.layerLocked && posMs >= p.startMs + safeMin && posMs <= p.startMs + p.durationMs - safeMin;
    }

    pushUndoSnapshot(captureSnapshot());
    const qint64 cutDelta = posMs - orig.startMs;

    auto trimKeepRight = [&](int row) {
        TimelineClip& c = clips_[static_cast<size_t>(row)];
        TimelineClip dummyLeft = c;
        TimelineClip rightCopy = c;
        const qint64 leftDur = posMs - c.startMs;
        rightCopy.startMs = posMs;
        rightCopy.inMs = c.inMs + leftDur;
        rightCopy.durationMs = c.durationMs - leftDur;
        rightCopy.outMs = rightCopy.inMs + rightCopy.durationMs;
        rightCopy.fadeInMs = 0;
        rightCopy.fadeOutMs = std::min(c.fadeOutMs, rightCopy.durationMs);
        splitClipKeyframes(dummyLeft, rightCopy, leftDur);
        c = std::move(rightCopy);
    };

    const bool targetIsAudio = orig.isAudio;
    const int targetTrack = orig.trackIndex;
    const int partnerTrack = cutPartner ? clips_[static_cast<size_t>(partnerIdx)].trackIndex : -1;
    const bool partnerIsAudio = cutPartner ? clips_[static_cast<size_t>(partnerIdx)].isAudio : false;
    const qint64 partnerCutDelta = cutPartner ? (posMs - clips_[static_cast<size_t>(partnerIdx)].startMs) : 0;

    trimKeepRight(targetIdx);
    if (cutPartner) trimKeepRight(partnerIdx);

    if (ripple) {
        for (size_t i = 0; i < clips_.size(); ++i) {
            TimelineClip& c = clips_[i];
            if (c.isAudio == targetIsAudio && c.trackIndex == targetTrack && c.startMs >= posMs) {
                c.startMs = std::max<qint64>(0, c.startMs - cutDelta);
            } else if (cutPartner && c.isAudio == partnerIsAudio && c.trackIndex == partnerTrack && c.startMs >= posMs) {
                c.startMs = std::max<qint64>(0, c.startMs - partnerCutDelta);
            }
        }
    }

    recomputeTotalDuration();
    if (!clips_.empty()) {
        emit dataChanged(index(0), index(static_cast<int>(clips_.size()) - 1),
                         {StartMsRole, InMsRole, OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole, KeyframeTimesRole, KeyframeEntriesRole});
    }
    emit totalDurationChanged();
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::splitAndDeleteRight(int clipId, qint64 posMs, bool ripple, qint64 minClipMs) {
    const int targetIdx = indexOfClip(clipId);
    if (targetIdx < 0) return false;
    const TimelineClip orig = clips_[static_cast<size_t>(targetIdx)];
    if (orig.layerLocked) return false;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    if (posMs < orig.startMs + safeMin || posMs > orig.startMs + orig.durationMs - safeMin) {
        return false;
    }

    const int partnerIdx = orig.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool cutPartner = false;
    if (partnerIdx >= 0) {
        const TimelineClip& p = clips_[static_cast<size_t>(partnerIdx)];
        cutPartner = !p.layerLocked && posMs >= p.startMs + safeMin && posMs <= p.startMs + p.durationMs - safeMin;
    }

    pushUndoSnapshot(captureSnapshot());
    const qint64 oldEnd = orig.startMs + orig.durationMs;
    const qint64 cutDur = oldEnd - posMs;
    const bool targetIsAudio = orig.isAudio;
    const int targetTrack = orig.trackIndex;
    const qint64 partnerOldEnd = cutPartner ? (clips_[static_cast<size_t>(partnerIdx)].startMs + clips_[static_cast<size_t>(partnerIdx)].durationMs) : 0;
    const qint64 partnerCutDur = cutPartner ? (partnerOldEnd - posMs) : 0;
    const int partnerTrack = cutPartner ? clips_[static_cast<size_t>(partnerIdx)].trackIndex : -1;
    const bool partnerIsAudio = cutPartner ? clips_[static_cast<size_t>(partnerIdx)].isAudio : false;

    auto trimKeepLeft = [&](int row) {
        TimelineClip& c = clips_[static_cast<size_t>(row)];
        TimelineClip dummyRight = c;
        const qint64 leftDur = posMs - c.startMs;
        c.durationMs = leftDur;
        c.outMs = c.inMs + leftDur;
        c.fadeInMs = std::min(c.fadeInMs, leftDur);
        c.fadeOutMs = 0;
        splitClipKeyframes(c, dummyRight, leftDur);
    };

    trimKeepLeft(targetIdx);
    if (cutPartner) trimKeepLeft(partnerIdx);

    if (ripple) {
        for (size_t i = 0; i < clips_.size(); ++i) {
            TimelineClip& c = clips_[i];
            if (c.isAudio == targetIsAudio && c.trackIndex == targetTrack && c.startMs >= oldEnd) {
                c.startMs = std::max<qint64>(0, c.startMs - cutDur);
            } else if (cutPartner && c.isAudio == partnerIsAudio && c.trackIndex == partnerTrack && c.startMs >= partnerOldEnd) {
                c.startMs = std::max<qint64>(0, c.startMs - partnerCutDur);
            }
        }
    }

    recomputeTotalDuration();
    if (!clips_.empty()) {
        emit dataChanged(index(0), index(static_cast<int>(clips_.size()) - 1),
                         {StartMsRole, OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole, KeyframeTimesRole, KeyframeEntriesRole});
    }
    emit totalDurationChanged();
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::splitAndDeleteAtPlayhead(bool deleteLeft, bool ripple, qint64 minClipMs) {
    const qint64 posMs = positionMs_;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    if (selectedClipId_ >= 0) {
        const int row = indexOfClip(selectedClipId_);
        if (row >= 0) {
            const TimelineClip& c = clips_[static_cast<size_t>(row)];
            if (!c.layerLocked && posMs >= c.startMs + safeMin && posMs <= c.startMs + c.durationMs - safeMin) {
                return deleteLeft
                    ? splitAndDeleteLeft(c.id, posMs, ripple, safeMin)
                    : splitAndDeleteRight(c.id, posMs, ripple, safeMin);
            }
        }
    }
    int bestClipId = -1;
    int bestOrder = -1;
    for (const auto& c : clips_) {
        if (c.layerLocked) continue;
        if (!c.isAudio && !isTrackVisible(c.trackIndex)) continue;
        if (posMs >= c.startMs + safeMin && posMs <= c.startMs + c.durationMs - safeMin) {
            if (c.layerOrder > bestOrder) {
                bestOrder = c.layerOrder;
                bestClipId = c.id;
            }
        }
    }
    if (bestClipId < 0) return false;
    return deleteLeft
        ? splitAndDeleteLeft(bestClipId, posMs, ripple, safeMin)
        : splitAndDeleteRight(bestClipId, posMs, ripple, safeMin);
}

int TimelineModel::extractAudioFromClip(int clipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return -1;
    const TimelineClip& src = clips_[static_cast<size_t>(row)];
    if (src.isAudio || src.isText || src.isShape || src.isNull || src.isCamera || src.sourcePath.isEmpty()) {
        return -1;
    }
    if (src.linkGroupId > 0 && partnerIndexOfClip(clipId) >= 0) {
        return -1;
    }

    pushUndoSnapshot(captureSnapshot());

    int audioTrack = -1;
    for (int t = 0; t < static_cast<int>(audioTracks_.size()); ++t) {
        if (!hasOverlap(true, t, src.startMs, src.durationMs, -1)) {
            audioTrack = t;
            break;
        }
    }
    if (audioTrack < 0) {
        if (static_cast<int>(audioTracks_.size()) < cernia::timeline::LiveTrackFlags::kMaxTracks) {
            audioTracks_.push_back(TrackState{});
            audioTrack = static_cast<int>(audioTracks_.size()) - 1;
            syncLiveFlags();
            emit trackCountChanged();
        } else {
            audioTrack = 0;
        }
    }

    const int linkGroup = nextLinkGroupId_++;
    TimelineClip audioClip;
    audioClip.id = nextClipId_++;
    audioClip.trackIndex = audioTrack;
    audioClip.sourcePath = src.sourcePath;
    audioClip.fileName = src.fileName + QStringLiteral(" (Audio)");
    audioClip.startMs = src.startMs;
    audioClip.inMs = src.inMs;
    audioClip.outMs = src.outMs;
    audioClip.durationMs = src.durationMs;
    audioClip.sourceDurationMs = src.sourceDurationMs;
    audioClip.aspectRatio = src.aspectRatio;
    audioClip.volume = src.volume;
    audioClip.speed = src.speed;
    audioClip.fadeInMs = src.fadeInMs;
    audioClip.fadeOutMs = src.fadeOutMs;
    audioClip.isAudio = true;
    audioClip.layerOrder = nextLayerOrder();
    audioClip.linkGroupId = linkGroup;
    if (auto it = src.keyframes.find("volume"); it != src.keyframes.end()) {
        audioClip.keyframes["volume"] = it->second;
    }

    TimelineClip& mutableSrc = clips_[static_cast<size_t>(row)];
    mutableSrc.layerMuted = true;
    mutableSrc.linkGroupId = linkGroup;
    emit dataChanged(index(row), index(row), {LayerMutedRole, LinkGroupIdRole});

    const int newId = audioClip.id;
    const int insertRow = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), insertRow, insertRow);
    clips_.push_back(std::move(audioClip));
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    emit timelineChanged();
    return newId;
}

bool TimelineModel::rippleDeleteClip(int clipId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    if (clips_[static_cast<size_t>(row)].layerLocked) return false;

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
            if (clips_[i].parentClipId == r.id) {
                clips_[i].parentClipId = -1;
                emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {ParentClipIdRole});
                break;
            }
        }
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
    pruneSelectedClipIds();
    emit selectedClipIdChanged();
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
    const double nScale = std::clamp(scale, 0.0001, 1000.0);
    const double nX = std::clamp(offsetX, -1000000.0, 1000000.0);
    const double nY = std::clamp(offsetY, -1000000.0, 1000000.0);
    const double nOp = std::clamp(opacity, 0.0, 1.0);
    const double nVol = std::clamp(volume, 0.0, 2.0);
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();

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
    if (c.scaleLinked) c.scaleY = nScale;
    c.offsetX = nX;
    c.offsetY = nY;
    c.opacity = nOp;
    c.volume = nVol;
    if (keyed) {
        upsertIfAnimated(c, "scaleX", relMs, nScale);
        if (c.scaleLinked) upsertIfAnimated(c, "scaleY", relMs, nScale);
        upsertIfAnimated(c, "offsetX", relMs, nX);
        upsertIfAnimated(c, "offsetY", relMs, nY);
        upsertIfAnimated(c, "opacity", relMs, nOp);
        upsertIfAnimated(c, "volume", relMs, nVol);
    }
    QList<int> roles{ScaleRole, OffsetXRole, OffsetYRole, OpacityRole, VolumeRole};
    if (keyed) {
        roles.push_back(KeyframeTimesRole);
        roles.push_back(KeyframeEntriesRole);
    }
    emit dataChanged(index(row), index(row), roles);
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

bool TimelineModel::updateClipVolume(int clipId, double volume, bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked) return false;
    const double nVol = std::clamp(volume, 0.0, 2.0);
    if (std::abs(c.volume - nVol) < 0.0005) return false;
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.volume = nVol;
    const bool keyed = c.hasKeyframes();
    if (keyed) {
        const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
        upsertIfAnimated(c, "volume", relMs, nVol);
    }
    QList<int> roles{VolumeRole};
    if (keyed) {
        roles.push_back(KeyframeTimesRole);
        roles.push_back(KeyframeEntriesRole);
    }
    emit dataChanged(index(row), index(row), roles);
    if (c.linkGroupId > 0) {
        const int partnerRow = partnerIndexOfClip(clipId);
        if (partnerRow >= 0) {
            clips_[static_cast<size_t>(partnerRow)].volume = nVol;
            emit dataChanged(index(partnerRow), index(partnerRow), {VolumeRole});
        }
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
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
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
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
    if (keyed) {
        upsertIfAnimated(c, "fontSize", relMs, nSize);
        upsertIfAnimated(c, "textColor", relMs, 0.0, textColor);
        upsertIfAnimated(c, "outlineColor", relMs, 0.0, outlineColor);
        upsertIfAnimated(c, "outlineWidth", relMs, nOutline);
    }
    QList<int> roles{FileNameRole, TextContentRole};
    if (keyed) {
        roles.push_back(KeyframeTimesRole);
        roles.push_back(KeyframeEntriesRole);
    }
    emit dataChanged(index(row), index(row), roles);
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateClipTypography(
    int clipId,
    bool fontItalic,
    double letterSpacing,
    double lineHeight,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isText || c.layerLocked) return false;
    const double nTracking = std::clamp(letterSpacing, -20.0, 80.0);
    const double nLineH = std::clamp(lineHeight, 0.6, 3.0);
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (c.fontItalic == fontItalic &&
        std::abs(c.letterSpacing - nTracking) < 1e-4 &&
        std::abs(c.lineHeight - nLineH) < 1e-4 &&
        !keyed) {
        return false;
    }
    if (recordUndo || inUndoGroup_) {
        pushUndoSnapshot(captureSnapshot());
    }
    c.fontItalic = fontItalic;
    c.letterSpacing = nTracking;
    c.lineHeight = nLineH;
    if (keyed) {
        upsertIfAnimated(c, "letterSpacing", relMs, nTracking);
        upsertIfAnimated(c, "lineHeight", relMs, nLineH);
        emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

int TimelineModel::nextLayerOrder() const {
    int maxOrder = -1;
    for (const auto& c : clips_) maxOrder = std::max(maxOrder, c.layerOrder);
    return maxOrder + 1;
}

void TimelineModel::normalizeLayerOrders() {
    std::vector<int> indices(clips_.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<int>(i);
    std::sort(indices.begin(), indices.end(), [this](int a, int b) {
        const auto& ca = clips_[static_cast<size_t>(a)];
        const auto& cb = clips_[static_cast<size_t>(b)];
        if (ca.layerOrder != cb.layerOrder) return ca.layerOrder < cb.layerOrder;
        return ca.id < cb.id;
    });
    for (size_t i = 0; i < indices.size(); ++i) {
        clips_[static_cast<size_t>(indices[i])].layerOrder = static_cast<int>(i);
    }
}

void TimelineModel::pruneSelectedClipIds() {
    selectedClipIds_.erase(
        std::remove_if(selectedClipIds_.begin(), selectedClipIds_.end(), [this](int id) {
            return clipById(id) == nullptr;
        }),
        selectedClipIds_.end());
    if (selectedClipId_ >= 0 && !clipById(selectedClipId_)) {
        selectedClipId_ = selectedClipIds_.empty() ? -1 : selectedClipIds_.back();
    } else if (selectedClipId_ >= 0 &&
               std::find(selectedClipIds_.begin(), selectedClipIds_.end(), selectedClipId_) == selectedClipIds_.end()) {
        selectedClipIds_.push_back(selectedClipId_);
    } else if (selectedClipId_ < 0 && !selectedClipIds_.empty()) {
        selectedClipId_ = selectedClipIds_.back();
    }
}

QVariantList TimelineModel::selectedClipIdsVariant() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(selectedClipIds_.size()));
    for (const int id : selectedClipIds_) out.push_back(id);
    return out;
}

QVariantList TimelineModel::markersVariant() const {
    QVariantList out;
    out.reserve(static_cast<qsizetype>(markers_.size()));
    for (const auto& marker : markers_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), marker.id);
        item.insert(QStringLiteral("timeMs"), static_cast<double>(marker.timeMs));
        item.insert(QStringLiteral("label"), marker.label);
        item.insert(QStringLiteral("color"), marker.color);
        out.push_back(item);
    }
    return out;
}

QVariantList TimelineModel::orderedLayerIds() const {
    std::vector<std::pair<int, int>> ordered;
    ordered.reserve(clips_.size());
    for (const auto& c : clips_) ordered.emplace_back(c.layerOrder, c.id);
    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second > b.second;
    });
    QVariantList ids;
    ids.reserve(static_cast<qsizetype>(ordered.size()));
    for (const auto& p : ordered) ids.push_back(p.second);
    return ids;
}

bool TimelineModel::moveLayerOrder(int clipId, int delta) {
    if (delta == 0) return false;
    const QVariantList ids = orderedLayerIds();
    int index = -1;
    for (int i = 0; i < ids.size(); ++i) {
        if (ids[i].toInt() == clipId) {
            index = i;
            break;
        }
    }
    if (index < 0) return false;
    const int target = std::clamp(index - delta, 0, static_cast<int>(ids.size()) - 1);
    return setLayerOrderTo(clipId, target);
}

bool TimelineModel::setLayerOrderTo(int clipId, int targetVisualIndex) {
    if (indexOfClip(clipId) < 0) return false;
    std::vector<std::pair<int, int>> ordered;
    ordered.reserve(clips_.size());
    for (const auto& c : clips_) ordered.emplace_back(c.layerOrder, c.id);
    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second > b.second;
    });
    std::vector<int> ids;
    ids.reserve(ordered.size());
    for (const auto& p : ordered) ids.push_back(p.second);
    const auto it = std::find(ids.begin(), ids.end(), clipId);
    if (it == ids.end()) return false;
    const int currentIndex = static_cast<int>(it - ids.begin());
    const int target = std::clamp(targetVisualIndex, 0, static_cast<int>(ids.size()) - 1);
    if (currentIndex == target) return false;
    ids.erase(it);
    ids.insert(ids.begin() + target, clipId);

    pushUndoSnapshot(captureSnapshot());
    for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
        const int idx = indexOfClip(ids[static_cast<size_t>(i)]);
        if (idx >= 0) {
            clips_[static_cast<size_t>(idx)].layerOrder = static_cast<int>(ids.size()) - 1 - i;
        }
    }
    normalizeLayerOrders();
    emit dataChanged(index(0), index(static_cast<int>(clips_.size()) - 1), {LayerOrderRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

int TimelineModel::groupSelectedClips(bool asMaskGroup) {
    pruneSelectedClipIds();
    std::vector<int> targets;
    targets.reserve(selectedClipIds_.size());
    for (const int id : selectedClipIds_) {
        const int idx = indexOfClip(id);
        if (idx >= 0 && !clips_[static_cast<size_t>(idx)].layerLocked) {
            targets.push_back(id);
        }
    }
    if (targets.size() < 2) return 0;

    pushUndoSnapshot(captureSnapshot());
    const int gid = nextGroupId_++;
    int topVisualIdx = -1;
    int bestOrder = -1;
    for (const int id : targets) {
        const int idx = indexOfClip(id);
        if (idx < 0) continue;
        TimelineClip& c = clips_[static_cast<size_t>(idx)];
        c.groupId = gid;
        c.groupMask = false;
        if (asMaskGroup && !c.isAudio && !c.isNull && !c.isCamera && c.layerOrder >= bestOrder) {
            bestOrder = c.layerOrder;
            topVisualIdx = idx;
        }
    }
    if (asMaskGroup && topVisualIdx >= 0) {
        TimelineClip& top = clips_[static_cast<size_t>(topVisualIdx)];
        top.groupMask = true;
        if (top.maskMode == QStringLiteral("none")) {
            top.maskMode = QStringLiteral("mask");
        }
    }
    if (!clips_.empty()) {
        emit dataChanged(
            index(0),
            index(static_cast<int>(clips_.size()) - 1),
            {GroupIdRole, GroupMaskRole, MaskModeRole});
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return gid;
}

bool TimelineModel::ungroupSelectedClips() {
    pruneSelectedClipIds();
    std::vector<int> targetGroupIds;
    for (const int id : selectedClipIds_) {
        const TimelineClip* c = clipById(id);
        if (c && c->groupId > 0 &&
            std::find(targetGroupIds.begin(), targetGroupIds.end(), c->groupId) == targetGroupIds.end()) {
            targetGroupIds.push_back(c->groupId);
        }
    }
    if (targetGroupIds.empty()) return false;

    pushUndoSnapshot(captureSnapshot());
    for (auto& c : clips_) {
        if (std::find(targetGroupIds.begin(), targetGroupIds.end(), c.groupId) != targetGroupIds.end()) {
            c.groupId = 0;
            if (c.groupMask) {
                c.groupMask = false;
                c.maskMode = QStringLiteral("none");
            }
        }
    }
    if (!clips_.empty()) {
        emit dataChanged(
            index(0),
            index(static_cast<int>(clips_.size()) - 1),
            {GroupIdRole, GroupMaskRole, MaskModeRole});
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::setLayerVisible(int clipId, bool visible) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerVisible == visible) return false;
    pushUndoSnapshot(captureSnapshot());
    c.layerVisible = visible;
    emit dataChanged(index(row), index(row), {LayerVisibleRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::setLayerLocked(int clipId, bool locked) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked == locked) return false;
    pushUndoSnapshot(captureSnapshot());
    c.layerLocked = locked;
    emit dataChanged(index(row), index(row), {LayerLockedRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::setLayerMuted(int clipId, bool muted) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerMuted == muted) return false;
    pushUndoSnapshot(captureSnapshot());
    c.layerMuted = muted;
    emit dataChanged(index(row), index(row), {LayerMutedRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::moveLayerStart(int clipId, qint64 targetStartMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
    const qint64 clamped = std::max<qint64>(0, targetStartMs);
    const qint64 delta = clamped - clip.startMs;
    if (delta == 0) return false;

    const int partnerRow = clip.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    bool shiftPartner = false;
    qint64 partnerStart = 0;
    if (partnerRow >= 0) {
        const TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partnerStart = std::max<qint64>(0, partner.startMs + delta);
        shiftPartner = !partner.layerLocked && partnerStart != partner.startMs;
    }

    pushUndoSnapshot(captureSnapshot());
    clip.startMs = clamped;
    if (shiftPartner) {
        clips_[static_cast<size_t>(partnerRow)].startMs = partnerStart;
        emit dataChanged(index(partnerRow), index(partnerRow), {StartMsRole});
    }
    recomputeTotalDuration();
    emit dataChanged(index(row), index(row), {StartMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::trimLayerLeft(int clipId, qint64 newStartMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
    const bool flexible = clip.isText || clip.isShape;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 origEnd = clip.startMs + clip.durationMs;
    const qint64 minStart = flexible ? 0 : std::max<qint64>(0, clip.startMs - clip.inMs);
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
        applyPartner = !partner.layerLocked && partnerStart >= 0 && partnerIn >= 0 && partnerDur >= safeMin;
    }

    pushUndoSnapshot(captureSnapshot());
    clip.startMs = clampedStart;
    clip.inMs += delta;
    clip.durationMs = origEnd - clampedStart;
    if (flexible) {
        clip.inMs = 0;
        clip.outMs = clip.durationMs;
        clip.sourceDurationMs = std::max<qint64>(clip.sourceDurationMs, clip.durationMs);
    }
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    shiftClipKeyframes(clip, delta, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.startMs = partnerStart;
        partner.inMs = partnerIn;
        partner.durationMs = partnerDur;
        partner.outMs = partner.inMs + partner.durationMs;
        if (partner.isText || partner.isShape) {
            partner.inMs = 0;
            partner.outMs = partner.durationMs;
            partner.sourceDurationMs = std::max<qint64>(partner.sourceDurationMs, partner.durationMs);
        }
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        shiftClipKeyframes(partner, delta, partner.durationMs);
        emit dataChanged(index(partnerRow), index(partnerRow), {StartMsRole, InMsRole, OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    }
    recomputeTotalDuration();
    emit dataChanged(index(row), index(row), {StartMsRole, InMsRole, OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::trimLayerRight(int clipId, qint64 newEndMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
    const bool flexible = clip.isText || clip.isShape;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 srcLimit = clip.sourceDurationMs > 0 ? clip.sourceDurationMs : clip.outMs;
    const qint64 maxEnd = flexible ? clip.startMs + 3600000 : clip.startMs + (srcLimit - clip.inMs);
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
        const bool partnerFlexible = partner.isText || partner.isShape;
        const qint64 partnerSrcLimit = partner.sourceDurationMs > 0 ? partner.sourceDurationMs : partner.outMs;
        applyPartner = !partner.layerLocked && partnerDur >= safeMin &&
            (partnerFlexible || partner.inMs + partnerDur <= partnerSrcLimit);
    }

    pushUndoSnapshot(captureSnapshot());
    clip.durationMs = newDur;
    clip.outMs = clip.inMs + newDur;
    if (flexible) clip.sourceDurationMs = std::max<qint64>(clip.sourceDurationMs, clip.durationMs);
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    clampClipKeyframes(clip, clip.durationMs);
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.durationMs = partnerDur;
        partner.outMs = partner.inMs + partnerDur;
        if (partner.isText || partner.isShape) {
            partner.sourceDurationMs = std::max<qint64>(partner.sourceDurationMs, partner.durationMs);
        }
        partner.fadeInMs = std::min(partner.fadeInMs, partner.durationMs);
        partner.fadeOutMs = std::min(partner.fadeOutMs, partner.durationMs);
        clampClipKeyframes(partner, partner.durationMs);
        emit dataChanged(index(partnerRow), index(partnerRow), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    }
    recomputeTotalDuration();
    emit dataChanged(index(row), index(row), {OutMsRole, DurationMsRole, FadeInMsRole, FadeOutMsRole});
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return true;
}

bool TimelineModel::updateLayerTransform(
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
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const double nScaleX = std::clamp(scaleX, 0.0001, 1000.0);
    const double nScaleY = scaleLinked ? nScaleX : std::clamp(scaleY, 0.0001, 1000.0);
    const double nOffsetX = std::clamp(offsetX, -1000000.0, 1000000.0);
    const double nOffsetY = std::clamp(offsetY, -1000000.0, 1000000.0);
    const double nRotation = std::clamp(rotationDeg, -36000000.0, 36000000.0);
    const double nPivotX = std::clamp(pivotX, -1000000.0, 1000000.0);
    const double nPivotY = std::clamp(pivotY, -1000000.0, 1000000.0);
    const double nOpacity = std::clamp(opacity, 0.0, 1.0);
    const QString nBlend = blendMode.trimmed().isEmpty() ? QStringLiteral("normal") : blendMode;
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (std::abs(c.scale - nScaleX) < 1e-6 && std::abs(c.scaleY - nScaleY) < 1e-6 &&
        c.scaleLinked == scaleLinked && std::abs(c.offsetX - nOffsetX) < 1e-6 &&
        std::abs(c.offsetY - nOffsetY) < 1e-6 && std::abs(c.rotationDeg - nRotation) < 1e-6 &&
        std::abs(c.pivotX - nPivotX) < 1e-6 && std::abs(c.pivotY - nPivotY) < 1e-6 &&
        std::abs(c.opacity - nOpacity) < 1e-6 && c.blendMode == nBlend) {
        return false;
    }

    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.scale = nScaleX;
    c.scaleY = nScaleY;
    c.scaleLinked = scaleLinked;
    c.offsetX = nOffsetX;
    c.offsetY = nOffsetY;
    c.rotationDeg = nRotation;
    c.pivotX = nPivotX;
    c.pivotY = nPivotY;
    c.opacity = nOpacity;
    c.blendMode = nBlend;
    if (keyed) {
        upsertIfAnimated(c, "scaleX", relMs, nScaleX);
        upsertIfAnimated(c, "scaleY", relMs, nScaleY);
        upsertIfAnimated(c, "offsetX", relMs, nOffsetX);
        upsertIfAnimated(c, "offsetY", relMs, nOffsetY);
        upsertIfAnimated(c, "rotationDeg", relMs, nRotation);
        upsertIfAnimated(c, "pivotX", relMs, nPivotX);
        upsertIfAnimated(c, "pivotY", relMs, nPivotY);
        upsertIfAnimated(c, "opacity", relMs, nOpacity);
    }
    QList<int> roles{ScaleRole, OffsetXRole, OffsetYRole, OpacityRole};
    if (keyed) {
        roles.push_back(KeyframeTimesRole);
        roles.push_back(KeyframeEntriesRole);
    }
    emit dataChanged(index(row), index(row), roles);
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerExtraTransform(
    int clipId,
    double offsetZ,
    double skewX,
    double skewY,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const double nOffsetZ = std::clamp(offsetZ, -1000000.0, 999.0);
    const double nSkewX = std::clamp(skewX, -89.9, 89.9);
    const double nSkewY = std::clamp(skewY, -89.9, 89.9);
    if (std::abs(c.offsetZ - nOffsetZ) < 1e-6 && std::abs(c.skewX - nSkewX) < 1e-6 &&
        std::abs(c.skewY - nSkewY) < 1e-6) {
        return false;
    }
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.offsetZ = nOffsetZ;
    c.skewX = nSkewX;
    c.skewY = nSkewY;
    if (keyed) {
        upsertIfAnimated(c, "offsetZ", relMs, nOffsetZ);
        upsertIfAnimated(c, "skewX", relMs, nSkewX);
        upsertIfAnimated(c, "skewY", relMs, nSkewY);
    }
    QList<int> roles{OffsetXRole, OffsetYRole};
    if (keyed) {
        roles.push_back(KeyframeTimesRole);
        roles.push_back(KeyframeEntriesRole);
    }
    emit dataChanged(index(row), index(row), roles);
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateClipSpeed(int clipId, double newSpeed, bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked) return false;
    const double nSpeed = std::clamp(newSpeed, 0.05, 4.0);
    const bool hadSpeedKf = c.keyframes.erase("speed") > 0;
    if (!hadSpeedKf && std::abs(c.speed - nSpeed) < 1e-6) return false;

    const int partnerRow = c.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    const bool applyPartner = partnerRow >= 0 && !clips_[static_cast<size_t>(partnerRow)].layerLocked;
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    applySpeedToClip(c, nSpeed);
    emit dataChanged(index(row), index(row), {DurationMsRole, FadeInMsRole, FadeOutMsRole, KeyframeTimesRole, KeyframeEntriesRole});
    if (applyPartner) {
        TimelineClip& partner = clips_[static_cast<size_t>(partnerRow)];
        partner.keyframes.erase("speed");
        applySpeedToClip(partner, nSpeed);
        emit dataChanged(index(partnerRow), index(partnerRow), {DurationMsRole, FadeInMsRole, FadeOutMsRole, KeyframeTimesRole, KeyframeEntriesRole});
    }
    recomputeTotalDuration();
    emit totalDurationChanged();
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::updateLayerStyle(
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
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const int nOutline = std::clamp(outlineWidth, 0, 32);
    const int nBlur = std::clamp(shadowBlur, 0, 32);
    const double nOffsetX = std::clamp(shadowOffsetX, -4096.0, 4096.0);
    const double nOffsetY = std::clamp(shadowOffsetY, -4096.0, 4096.0);
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (c.fillEnabled == fillEnabled && c.textColor == fillColor &&
        c.strokeEnabled == strokeEnabled && c.outlineColor == outlineColor &&
        c.outlineWidth == nOutline && c.shadowEnabled == shadowEnabled &&
        c.shadowColor == shadowColor && c.shadowBlur == nBlur &&
        std::abs(c.shadowOffsetX - nOffsetX) < 1e-6 && std::abs(c.shadowOffsetY - nOffsetY) < 1e-6) {
        return false;
    }

    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.fillEnabled = fillEnabled;
    c.textColor = fillColor;
    c.strokeEnabled = strokeEnabled;
    c.outlineColor = outlineColor;
    c.outlineWidth = nOutline;
    c.shadowEnabled = shadowEnabled;
    c.shadowColor = shadowColor;
    c.shadowBlur = nBlur;
    c.shadowOffsetX = nOffsetX;
    c.shadowOffsetY = nOffsetY;
    if (keyed) {
        upsertIfAnimated(c, "textColor", relMs, 0.0, fillColor);
        upsertIfAnimated(c, "outlineColor", relMs, 0.0, outlineColor);
        upsertIfAnimated(c, "outlineWidth", relMs, nOutline);
        upsertIfAnimated(c, "shadowColor", relMs, 0.0, shadowColor);
        upsertIfAnimated(c, "shadowBlur", relMs, nBlur);
        upsertIfAnimated(c, "shadowOffsetX", relMs, nOffsetX);
        upsertIfAnimated(c, "shadowOffsetY", relMs, nOffsetY);
    }
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerFill(
    int clipId,
    const QString& fillMode,
    const QString& fillColor,
    const QString& fillColor2,
    const QString& gradientType,
    double gradientAngle,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio) return false;
    const double nAngle = std::clamp(gradientAngle, 0.0, 360.0);
    const bool nFillEnabled = fillMode != QStringLiteral("none");
    if (c.fillMode == fillMode && c.textColor == fillColor && c.fillColor2 == fillColor2 &&
        c.fillGradientType == gradientType && std::abs(c.fillGradientAngle - nAngle) < 1e-6 &&
        c.fillEnabled == nFillEnabled) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    c.fillMode = fillMode;
    c.fillEnabled = nFillEnabled;
    c.textColor = fillColor;
    c.fillColor2 = fillColor2;
    c.fillGradientType = gradientType;
    c.fillGradientAngle = nAngle;
    upsertIfAnimated(c, "textColor", relMs, 0.0, fillColor);
    upsertIfAnimated(c, "fillColor2", relMs, 0.0, fillColor2);
    upsertIfAnimated(c, "fillGradientAngle", relMs, nAngle);
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerStroke(
    int clipId,
    bool enabled,
    const QString& color,
    int width,
    const QString& style,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio) return false;
    const int nWidth = std::clamp(width, 0, 32);
    if (c.strokeEnabled == enabled && c.outlineColor == color &&
        c.outlineWidth == nWidth && c.strokeStyle == style) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    c.strokeEnabled = enabled;
    c.outlineColor = color;
    c.outlineWidth = nWidth;
    c.strokeStyle = style;
    upsertIfAnimated(c, "outlineColor", relMs, 0.0, color);
    upsertIfAnimated(c, "outlineWidth", relMs, nWidth);
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerBorder(
    int clipId,
    bool enabled,
    const QString& color,
    int width,
    const QString& align,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio) return false;
    const int nWidth = std::clamp(width, 0, 32);
    if (c.borderEnabled == enabled && c.borderColor == color &&
        c.borderWidth == nWidth && c.borderAlign == align) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    c.borderEnabled = enabled;
    c.borderColor = color;
    c.borderWidth = nWidth;
    c.borderAlign = align;
    upsertIfAnimated(c, "borderColor", relMs, 0.0, color);
    upsertIfAnimated(c, "borderWidth", relMs, nWidth);
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerShadow(
    int clipId,
    bool enabled,
    const QString& color,
    double alpha,
    int blur,
    double offsetX,
    double offsetY,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio) return false;
    const double nAlpha = std::clamp(alpha, 0.0, 1.0);
    const int nBlur = std::clamp(blur, 0, 32);
    const double nOffsetX = std::clamp(offsetX, -4096.0, 4096.0);
    const double nOffsetY = std::clamp(offsetY, -4096.0, 4096.0);
    if (c.shadowEnabled == enabled && c.shadowColor == color &&
        std::abs(c.shadowAlpha - nAlpha) < 1e-6 && c.shadowBlur == nBlur &&
        std::abs(c.shadowOffsetX - nOffsetX) < 1e-6 && std::abs(c.shadowOffsetY - nOffsetY) < 1e-6) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    c.shadowEnabled = enabled;
    c.shadowColor = color;
    c.shadowAlpha = nAlpha;
    c.shadowBlur = nBlur;
    c.shadowOffsetX = nOffsetX;
    c.shadowOffsetY = nOffsetY;
    upsertIfAnimated(c, "shadowColor", relMs, 0.0, color);
    upsertIfAnimated(c, "shadowAlpha", relMs, nAlpha);
    upsertIfAnimated(c, "shadowBlur", relMs, nBlur);
    upsertIfAnimated(c, "shadowOffsetX", relMs, nOffsetX);
    upsertIfAnimated(c, "shadowOffsetY", relMs, nOffsetY);
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::replaceClipMediaSource(
    int clipId,
    const QString& newSourcePath,
    const QString& newFileName,
    qint64 newSourceDurationMs,
    double newAspectRatio) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.layerLocked || c.isAudio || c.isText || c.isShape) return false;
    pushUndoSnapshot(captureSnapshot());
    c.sourcePath = newSourcePath;
    c.fileName = newFileName;
    c.missing = false;
    if (std::isfinite(newAspectRatio) && newAspectRatio > 0.05) {
        c.aspectRatio = newAspectRatio;
    }
    if (newSourceDurationMs > 0) {
        c.sourceDurationMs = newSourceDurationMs;
        c.inMs = std::clamp<qint64>(c.inMs, 0, std::max<qint64>(0, newSourceDurationMs - 1));
        if (c.outMs <= c.inMs || c.outMs > newSourceDurationMs) c.outMs = newSourceDurationMs;
        c.durationMs = std::max<qint64>(1, c.outMs - c.inMs);
    }
    c.durationMs = std::clamp<qint64>(c.durationMs, 1, std::max<qint64>(1, c.sourceDurationMs));
    c.fadeInMs = std::min(c.fadeInMs, c.durationMs);
    c.fadeOutMs = std::min(c.fadeOutMs, c.durationMs);
    clampClipKeyframes(c, c.durationMs);
    recomputeTotalDuration();
    emit dataChanged(index(row), index(row), {SourcePathRole, FileNameRole, MissingRole, AspectRatioRole, InMsRole, OutMsRole, DurationMsRole, SourceDurationMsRole});
    emit clipVisualPropsChanged();
    emit totalDurationChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::updateLayerShape(
    int clipId,
    const QString& shapeType,
    double width,
    double height,
    double cornerRadius,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isShape) return false;
    const QString nType = shapeType.trimmed().isEmpty() ? QStringLiteral("roundedRect") : shapeType;
    const double nWidth = std::clamp(width, 16.0, 4096.0);
    const double nHeight = std::clamp(height, 16.0, 4096.0);
    const double nRadius = std::clamp(cornerRadius, 0.0, std::min(nWidth, nHeight) * 0.5);
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (c.shapeType == nType && std::abs(c.shapeWidth - nWidth) < 1e-6 &&
        std::abs(c.shapeHeight - nHeight) < 1e-6 && std::abs(c.cornerRadius - nRadius) < 1e-6) {
        return false;
    }

    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.shapeType = nType;
    c.shapeWidth = nWidth;
    c.shapeHeight = nHeight;
    c.cornerRadius = nRadius;
    if (keyed) {
        upsertIfAnimated(c, "shapeWidth", relMs, nWidth);
        upsertIfAnimated(c, "shapeHeight", relMs, nHeight);
        upsertIfAnimated(c, "cornerRadius", relMs, nRadius);
    }
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerPolygonSides(int clipId, int sides, bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isShape) return false;
    const int clamped = std::clamp(sides, 3, 24);
    if (c.polygonSides == clamped) return false;
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.polygonSides = clamped;
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerVectorPath(int clipId, const QString& pathData, bool closed, bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isShape) return false;
    if (c.shapeType != QStringLiteral("vectorPath") && c.shapeType != QStringLiteral("freehand")) return false;
    if (c.vectorPathData == pathData && c.vectorClosed == closed) return false;
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.vectorPathData = pathData;
    c.vectorClosed = closed;
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerStrokeStyleEx(
    int clipId,
    const QString& cap,
    const QString& join,
    const QString& startMarker,
    const QString& endMarker,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.isAudio) return false;
    auto normCap = [](const QString& v) {
        if (v == QStringLiteral("butt") || v == QStringLiteral("round")) return v;
        return QStringLiteral("square");
    };
    auto normJoin = [](const QString& v) {
        if (v == QStringLiteral("round") || v == QStringLiteral("bevel")) return v;
        return QStringLiteral("miter");
    };
    auto normMarker = [](const QString& v) {
        if (v == QStringLiteral("arrow") || v == QStringLiteral("diamond") || v == QStringLiteral("square")) return v;
        return QStringLiteral("none");
    };
    const QString nCap = normCap(cap);
    const QString nJoin = normJoin(join);
    const QString nStart = normMarker(startMarker);
    const QString nEnd = normMarker(endMarker);
    if (c.strokeCap == nCap && c.strokeJoin == nJoin &&
        c.strokeStartMarker == nStart && c.strokeEndMarker == nEnd) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.strokeCap = nCap;
    c.strokeJoin = nJoin;
    c.strokeStartMarker = nStart;
    c.strokeEndMarker = nEnd;
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::moveSelectedLayersBy(double dx, double dy, bool recordUndo) {
    if (std::abs(dx) < 1e-6 && std::abs(dy) < 1e-6) return false;
    std::vector<int> targets = selectedClipIds_;
    if (targets.empty() && selectedClipId_ >= 0) targets.push_back(selectedClipId_);
    bool anyValid = false;
    for (int id : targets) {
        const int row = indexOfClip(id);
        if (row < 0) continue;
        const auto& c = clips_[static_cast<size_t>(row)];
        if (c.isAudio || c.isCamera || c.layerLocked) continue;
        anyValid = true;
        break;
    }
    if (!anyValid) return false;
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    const qint64 pos = positionMs_;
    bool changed = false;
    for (int id : targets) {
        const int row = indexOfClip(id);
        if (row < 0) continue;
        TimelineClip& c = clips_[static_cast<size_t>(row)];
        if (c.isAudio || c.isCamera || c.layerLocked) continue;
        const TimelineClip eval = evaluateClipAt(c, pos);
        const double nx = std::clamp(eval.offsetX + dx, -1000000.0, 1000000.0);
        const double ny = std::clamp(eval.offsetY + dy, -1000000.0, 1000000.0);
        c.offsetX = nx;
        c.offsetY = ny;
        if (c.hasKeyframes()) {
            const qint64 relMs = std::clamp<qint64>(pos - c.startMs, 0, c.durationMs);
            upsertIfAnimated(c, "offsetX", relMs, nx);
            upsertIfAnimated(c, "offsetY", relMs, ny);
        }
        emit dataChanged(index(row), index(row), { OffsetXRole, OffsetYRole });
        changed = true;
    }
    if (changed) emit clipVisualPropsChanged();
    return changed;
}

bool TimelineModel::updateLayerTrimPath(
    int clipId,
    double trimStart,
    double trimEnd,
    double trimOffset,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (!c.isShape) return false;
    const double nStart = std::clamp(trimStart, 0.0, 1.0);
    const double nEnd = std::clamp(trimEnd, 0.0, 1.0);
    const double nOff = std::clamp(trimOffset, -360.0, 360.0);
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const bool keyed = c.hasKeyframes();
    if (std::abs(c.trimStart - nStart) < 1e-6 &&
        std::abs(c.trimEnd - nEnd) < 1e-6 &&
        std::abs(c.trimOffset - nOff) < 1e-6) {
        return false;
    }
    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    c.trimStart = nStart;
    c.trimEnd = nEnd;
    c.trimOffset = nOff;
    if (keyed) {
        upsertIfAnimated(c, "trimStart", relMs, nStart);
        upsertIfAnimated(c, "trimEnd", relMs, nEnd);
        upsertIfAnimated(c, "trimOffset", relMs, nOff);
    }
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::flipLayer(int clipId, bool horizontal) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    pushUndoSnapshot(captureSnapshot());
    if (horizontal) c.flipH = !c.flipH;
    else c.flipV = !c.flipV;
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    return true;
}

int TimelineModel::addLayerEffect(int clipId, const QString& type) {
    const int row = indexOfClip(clipId);
    if (row < 0) return 0;
    const QString effectType = type.trimmed();
    if (effectType.isEmpty()) return 0;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    pushUndoSnapshot(captureSnapshot());
    const int effectId = c.nextEffectId++;
    c.effects.push_back(cernia::media::makeDefaultLayerEffect(effectId, effectType));
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    emit clipVisualPropsChanged();
    return effectId;
}

bool TimelineModel::removeLayerEffect(int clipId, int effectId) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = std::find_if(c.effects.begin(), c.effects.end(), [effectId](const auto& effect) {
        return effect.id == effectId;
    });
    if (it == c.effects.end()) return false;
    pushUndoSnapshot(captureSnapshot());
    c.effects.erase(it);
    c.keyframes.erase("fx:" + std::to_string(effectId) + ":p1");
    c.keyframes.erase("fx:" + std::to_string(effectId) + ":p2");
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::setLayerEffectEnabled(int clipId, int effectId, bool enabled) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = std::find_if(c.effects.begin(), c.effects.end(), [effectId](const auto& effect) {
        return effect.id == effectId;
    });
    if (it == c.effects.end()) return false;
    if (it->enabled == enabled) return true;
    pushUndoSnapshot(captureSnapshot());
    it->enabled = enabled;
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::moveLayerEffectOrder(int clipId, int effectId, int delta) {
    const int row = indexOfClip(clipId);
    if (row < 0 || delta == 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = std::find_if(c.effects.begin(), c.effects.end(), [effectId](const auto& effect) {
        return effect.id == effectId;
    });
    if (it == c.effects.end()) return false;
    const int from = static_cast<int>(it - c.effects.begin());
    const int to = from + delta;
    if (to < 0 || to >= static_cast<int>(c.effects.size())) return false;
    pushUndoSnapshot(captureSnapshot());
    if (to > from) {
        std::rotate(c.effects.begin() + from, c.effects.begin() + from + 1, c.effects.begin() + to + 1);
    } else {
        std::rotate(c.effects.begin() + to, c.effects.begin() + from, c.effects.begin() + from + 1);
    }
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::updateLayerEffectParams(
    int clipId,
    int effectId,
    double param1,
    double param2,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    const TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = std::find_if(c.effects.begin(), c.effects.end(), [effectId](const auto& effect) {
        return effect.id == effectId;
    });
    if (it == c.effects.end()) return false;
    return updateLayerEffectParamsEx(
        clipId, effectId, param1, param2, it->param3, it->param4, it->colorParam, recordUndo);
}

bool TimelineModel::updateLayerEffectParamsEx(
    int clipId,
    int effectId,
    double param1,
    double param2,
    double param3,
    double param4,
    const QString& colorParam,
    bool recordUndo) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = std::find_if(c.effects.begin(), c.effects.end(), [effectId](const auto& effect) {
        return effect.id == effectId;
    });
    if (it == c.effects.end()) return false;

    const auto safe = [](double value, double low, double high, double fallback) {
        return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
    };
    const cernia::media::EffectMeta* meta = cernia::media::findEffectMeta(it->type);
    const double next1 = meta ? safe(param1, meta->param1.minVal, meta->param1.maxVal, it->param1)
                              : safe(param1, -1.0e6, 1.0e6, it->param1);
    const double next2 = (meta && meta->hasParam2)
        ? safe(param2, meta->param2.minVal, meta->param2.maxVal, it->param2)
        : safe(param2, -1.0e6, 1.0e6, it->param2);
    const double next3 = (meta && meta->hasParam3)
        ? safe(param3, meta->param3.minVal, meta->param3.maxVal, it->param3)
        : safe(param3, -1.0e6, 1.0e6, it->param3);
    const double next4 = (meta && meta->hasParam4)
        ? safe(param4, meta->param4.minVal, meta->param4.maxVal, it->param4)
        : safe(param4, -1.0e6, 1.0e6, it->param4);
    const QString nextColor = colorParam.isEmpty() ? it->colorParam : colorParam;

    if (std::abs(next1 - it->param1) < 1e-9 &&
        std::abs(next2 - it->param2) < 1e-9 &&
        std::abs(next3 - it->param3) < 1e-9 &&
        std::abs(next4 - it->param4) < 1e-9 &&
        nextColor == it->colorParam) {
        return false;
    }

    if (recordUndo || inUndoGroup_) pushUndoSnapshot(captureSnapshot());
    it->param1 = next1;
    it->param2 = next2;
    it->param3 = next3;
    it->param4 = next4;
    it->colorParam = nextColor;
    const qint64 relMs = std::clamp<qint64>(positionMs_ - c.startMs, 0, c.durationMs);
    const std::string prefix = "fx:" + std::to_string(effectId) + ":";
    if (const auto k = c.keyframes.find(prefix + "p1"); k != c.keyframes.end()) cernia::timeline::upsertKeyframe(k->second, relMs, next1, {});
    if (const auto k = c.keyframes.find(prefix + "p2"); k != c.keyframes.end()) cernia::timeline::upsertKeyframe(k->second, relMs, next2, {});
    if (const auto k = c.keyframes.find(prefix + "p3"); k != c.keyframes.end()) cernia::timeline::upsertKeyframe(k->second, relMs, next3, {});
    if (const auto k = c.keyframes.find(prefix + "p4"); k != c.keyframes.end()) cernia::timeline::upsertKeyframe(k->second, relMs, next4, {});
    if (const auto k = c.keyframes.find(prefix + "color"); k != c.keyframes.end()) cernia::timeline::upsertKeyframe(k->second, relMs, 0.0, nextColor);
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::replaceLayerEffects(
    int clipId,
    const std::vector<cernia::media::LayerEffect>& effects,
    const std::unordered_map<std::string, std::vector<cernia::timeline::Keyframe>>& effectKeyframes) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.isAudio || c.isNull || c.isCamera) return false;

    pushUndoSnapshot(captureSnapshot());
    c.effects.clear();
    for (auto it = c.keyframes.begin(); it != c.keyframes.end();) {
        if (it->first.rfind("fx:", 0) == 0) it = c.keyframes.erase(it);
        else ++it;
    }
    for (const auto& sourceEffect : effects) {
        cernia::media::LayerEffect effect = sourceEffect;
        const int oldId = effect.id;
        effect.id = c.nextEffectId++;
        c.effects.push_back(effect);
        const std::string oldPrefix = "fx:" + std::to_string(oldId) + ":";
        const std::string newPrefix = "fx:" + std::to_string(effect.id) + ":";
        for (const char* suffix : { "p1", "p2", "p3", "p4", "color" }) {
            const auto trackIt = effectKeyframes.find(oldPrefix + suffix);
            if (trackIt != effectKeyframes.end() && !trackIt->second.empty()) {
                c.keyframes[newPrefix + suffix] = trackIt->second;
            }
        }
    }
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::applyLayerStyleFrom(int clipId, const TimelineClip& styleSource) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    if (c.isAudio || c.isNull || c.isCamera) return false;

    pushUndoSnapshot(captureSnapshot());
    c.fillMode = styleSource.fillMode;
    c.fillEnabled = styleSource.fillEnabled;
    c.textColor = styleSource.textColor;
    c.fillColor2 = styleSource.fillColor2;
    c.fillGradientType = styleSource.fillGradientType;
    c.fillGradientAngle = styleSource.fillGradientAngle;
    c.strokeEnabled = styleSource.strokeEnabled;
    c.outlineColor = styleSource.outlineColor;
    c.outlineWidth = styleSource.outlineWidth;
    c.strokeStyle = styleSource.strokeStyle;
    c.borderEnabled = styleSource.borderEnabled;
    c.borderColor = styleSource.borderColor;
    c.borderWidth = styleSource.borderWidth;
    c.borderAlign = styleSource.borderAlign;
    c.shadowEnabled = styleSource.shadowEnabled;
    c.shadowColor = styleSource.shadowColor;
    c.shadowAlpha = styleSource.shadowAlpha;
    c.shadowBlur = styleSource.shadowBlur;
    c.shadowOffsetX = styleSource.shadowOffsetX;
    c.shadowOffsetY = styleSource.shadowOffsetY;
    c.blendMode = styleSource.blendMode;
    c.opacity = styleSource.opacity;
    emit dataChanged(index(row), index(row));
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::fillLayerToCanvas(int clipId, int seqWidth, int seqHeight, bool stretch) {
    const int row = indexOfClip(clipId);
    if (row < 0 || seqWidth <= 0 || seqHeight <= 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    double fitW = 0.0;
    double fitH = 0.0;
    if (c.isShape) {
        fitW = std::clamp(c.shapeWidth, 16.0, 4096.0);
        fitH = std::clamp(c.shapeHeight, 16.0, 4096.0);
    } else {
        const double ar = c.aspectRatio > 0.05 ? c.aspectRatio : (16.0 / 9.0);
        fitW = std::min(static_cast<double>(seqWidth), static_cast<double>(seqHeight) * ar);
        fitH = std::min(static_cast<double>(seqHeight), static_cast<double>(seqWidth) / ar);
    }
    if (fitW <= 0.0 || fitH <= 0.0) return false;
    double scaleX = 1.0;
    double scaleY = 1.0;
    if (stretch) {
        scaleX = static_cast<double>(seqWidth) / fitW;
        scaleY = static_cast<double>(seqHeight) / fitH;
    } else {
        scaleX = std::max(static_cast<double>(seqWidth) / fitW, static_cast<double>(seqHeight) / fitH);
        scaleY = scaleX;
    }
    scaleX = std::clamp(scaleX, 0.0001, 1000.0);
    scaleY = std::clamp(scaleY, 0.0001, 1000.0);
    if (std::abs(c.scale - scaleX) < 1e-6 && std::abs(c.scaleY - scaleY) < 1e-6 &&
        std::abs(c.offsetX) < 1e-6 && std::abs(c.offsetY) < 1e-6 && std::abs(c.rotationDeg) < 1e-6) {
        return false;
    }

    pushUndoSnapshot(captureSnapshot());
    c.scale = scaleX;
    c.scaleY = scaleY;
    c.scaleLinked = !stretch;
    c.offsetX = 0.0;
    c.offsetY = 0.0;
    c.rotationDeg = 0.0;
    emit dataChanged(index(row), index(row), {ScaleRole, OffsetXRole, OffsetYRole});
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
    int baseOrder = nextLayerOrder();
    std::vector<TimelineClip> copies;
    copies.reserve(clipboard_.size());
    for (TimelineClip copy : clipboard_) {
        copy.id = nextClipId_++;
        copy.layerOrder = baseOrder++;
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

void TimelineModel::toggleSelectClipId(int clipId) {
    if (!clipById(clipId)) return;
    const auto it = std::find(selectedClipIds_.begin(), selectedClipIds_.end(), clipId);
    if (it != selectedClipIds_.end()) {
        selectedClipIds_.erase(it);
    } else {
        selectedClipIds_.push_back(clipId);
    }
    selectedClipId_ = selectedClipIds_.empty() ? -1 : selectedClipIds_.back();
    emit selectedClipIdChanged();
}

void TimelineModel::selectClipRangeTo(int clipId) {
    if (!clipById(clipId)) return;
    if (selectedClipId_ < 0 || !clipById(selectedClipId_)) {
        setSelectedClipId(clipId);
        return;
    }
    const QVariantList ordered = orderedLayerIds();
    int anchorIndex = -1;
    int targetIndex = -1;
    for (int i = 0; i < ordered.size(); ++i) {
        const int id = ordered[i].toInt();
        if (id == selectedClipId_) anchorIndex = i;
        if (id == clipId) targetIndex = i;
    }
    if (targetIndex < 0) return;
    if (anchorIndex < 0) {
        setSelectedClipId(clipId);
        return;
    }
    const int lo = std::min(anchorIndex, targetIndex);
    const int hi = std::max(anchorIndex, targetIndex);
    selectedClipIds_.clear();
    for (int i = lo; i <= hi; ++i) {
        selectedClipIds_.push_back(ordered[i].toInt());
    }
    selectedClipId_ = clipId;
    emit selectedClipIdChanged();
}

void TimelineModel::selectClipsByIds(const QVariantList& ids) {
    std::vector<int> next;
    next.reserve(static_cast<size_t>(ids.size()));
    for (const QVariant& v : ids) {
        const int id = v.toInt();
        if (clipById(id) && std::find(next.begin(), next.end(), id) == next.end()) {
            next.push_back(id);
        }
    }
    const int nextPrimary = next.empty() ? -1 : next.back();
    if (selectedClipId_ == nextPrimary && selectedClipIds_ == next) return;
    selectedClipIds_ = std::move(next);
    selectedClipId_ = nextPrimary;
    emit selectedClipIdChanged();
}

void TimelineModel::selectAllClips() {
    std::vector<int> next;
    next.reserve(clips_.size());
    for (const TimelineClip& c : clips_) {
        next.push_back(c.id);
    }
    const int nextPrimary = next.empty() ? -1 : next.back();
    if (selectedClipId_ == nextPrimary && selectedClipIds_ == next) return;
    selectedClipIds_ = std::move(next);
    selectedClipId_ = nextPrimary;
    emit selectedClipIdChanged();
}

int TimelineModel::selectClipsFrom(int clipId, bool forward, bool sameTrackOnly) {
    const TimelineClip* anchor = clipById(clipId);
    if (!anchor) return 0;
    const qint64 anchorTime = anchor->startMs;
    const int anchorTrack = anchor->trackIndex;
    const bool anchorAudio = anchor->isAudio;
    std::vector<int> next;
    for (const TimelineClip& c : clips_) {
        if (sameTrackOnly && (c.isAudio != anchorAudio || c.trackIndex != anchorTrack)) continue;
        const bool match = forward ? (c.startMs >= anchorTime) : (c.startMs <= anchorTime);
        if (match) next.push_back(c.id);
    }
    if (next.empty()) return 0;
    selectedClipIds_ = next;
    selectedClipId_ = clipId;
    emit selectedClipIdChanged();
    return static_cast<int>(next.size());
}

bool TimelineModel::rippleTrimClipRight(int clipId, qint64 newEndMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 oldEnd = clip.startMs + clip.durationMs;
    const qint64 srcLimit = (clip.isText || clip.isShape || clip.isNull || clip.isCamera)
        ? 3600000
        : (clip.sourceDurationMs > 0 ? clip.sourceDurationMs : clip.outMs);
    const qint64 maxEnd = clip.startMs + std::max<qint64>(safeMin, srcLimit - clip.inMs);
    const qint64 clampedEnd = std::clamp(newEndMs, clip.startMs + safeMin, maxEnd);
    const qint64 newDur = clampedEnd - clip.startMs;
    const qint64 delta = newDur - clip.durationMs;
    if (delta == 0) return false;

    pushUndoSnapshot(captureSnapshot());
    const int track = clip.trackIndex;
    const bool isAudio = clip.isAudio;
    clip.durationMs = newDur;
    clip.outMs = clip.inMs + newDur;
    if (clip.isText || clip.isShape) clip.sourceDurationMs = std::max<qint64>(clip.sourceDurationMs, clip.durationMs);
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    clampClipKeyframes(clip, clip.durationMs);

    for (size_t i = 0; i < clips_.size(); ++i) {
        if (static_cast<int>(i) == row) continue;
        TimelineClip& other = clips_[i];
        if (other.isAudio != isAudio || other.trackIndex != track || other.layerLocked) continue;
        if (other.startMs >= oldEnd) {
            other.startMs = std::max<qint64>(0, other.startMs + delta);
        }
    }
    recomputeTotalDuration();
    emit dataChanged(index(0), index(static_cast<int>(clips_.size()) - 1));
    emit totalDurationChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::rollingEditClipEdge(int clipId, bool isRightEdge, qint64 newEdgeMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked) return false;
    const qint64 safeMin = std::max<qint64>(1, minClipMs);
    const qint64 edge = isRightEdge ? (clip.startMs + clip.durationMs) : clip.startMs;
    int neighborRow = -1;
    qint64 bestDist = 40;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        if (i == row) continue;
        const TimelineClip& o = clips_[static_cast<size_t>(i)];
        if (o.isAudio != clip.isAudio || o.trackIndex != clip.trackIndex || o.layerLocked) continue;
        const qint64 oEdge = isRightEdge ? o.startMs : (o.startMs + o.durationMs);
        const qint64 d = std::abs(oEdge - edge);
        if (d <= bestDist) {
            bestDist = d;
            neighborRow = i;
        }
    }
    if (neighborRow < 0) {
        return isRightEdge ? trimClipRight(clipId, newEdgeMs, safeMin) : trimClipLeft(clipId, newEdgeMs, safeMin);
    }

    TimelineClip& nb = clips_[static_cast<size_t>(neighborRow)];
    const qint64 minEdge = isRightEdge ? (clip.startMs + safeMin) : (nb.startMs + safeMin);
    const qint64 maxEdge = isRightEdge ? (nb.startMs + nb.durationMs - safeMin) : (clip.startMs + clip.durationMs - safeMin);
    if (maxEdge < minEdge) return false;
    qint64 target = std::clamp(newEdgeMs, minEdge, maxEdge);
    const qint64 delta = target - edge;
    if (delta == 0) return false;

    if (isRightEdge) {
        const qint64 clipNextDur = clip.durationMs + delta;
        const qint64 nbNextIn = nb.inMs + delta;
        const qint64 nbNextDur = nb.durationMs - delta;
        if (nbNextIn < 0 || nbNextDur < safeMin || clipNextDur < safeMin) return false;
        pushUndoSnapshot(captureSnapshot());
        clip.durationMs = clipNextDur;
        clip.outMs = clip.inMs + clipNextDur;
        clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
        clampClipKeyframes(clip, clip.durationMs);
        nb.startMs = target;
        nb.inMs = nbNextIn;
        nb.durationMs = nbNextDur;
        nb.outMs = nb.inMs + nbNextDur;
        nb.fadeInMs = std::min(nb.fadeInMs, nb.durationMs);
        clampClipKeyframes(nb, nb.durationMs);
    } else {
        const qint64 clipNextIn = clip.inMs + delta;
        const qint64 clipNextDur = clip.durationMs - delta;
        const qint64 nbNextDur = nb.durationMs + delta;
        if (clipNextIn < 0 || clipNextDur < safeMin || nbNextDur < safeMin) return false;
        pushUndoSnapshot(captureSnapshot());
        nb.durationMs = nbNextDur;
        nb.outMs = nb.inMs + nbNextDur;
        nb.fadeOutMs = std::min(nb.fadeOutMs, nb.durationMs);
        clampClipKeyframes(nb, nb.durationMs);
        clip.startMs = target;
        clip.inMs = clipNextIn;
        clip.durationMs = clipNextDur;
        clip.outMs = clip.inMs + clipNextDur;
        clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
        clampClipKeyframes(clip, clip.durationMs);
    }
    recomputeTotalDuration();
    emit dataChanged(index(std::min(row, neighborRow)), index(std::max(row, neighborRow)));
    emit totalDurationChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::rateStretchClipRight(int clipId, qint64 newEndMs, qint64 minClipMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked || clip.durationMs <= 0) return false;
    const qint64 safeMin = std::max<qint64>(80, minClipMs);
    qint64 maxEnd = clip.startMs + 600000;
    for (const auto& other : clips_) {
        if (other.id == clipId || other.isAudio != clip.isAudio || other.trackIndex != clip.trackIndex) continue;
        if (other.startMs >= clip.startMs + clip.durationMs) {
            maxEnd = std::min(maxEnd, other.startMs);
        }
    }
    const qint64 clampedEnd = std::clamp(newEndMs, clip.startMs + safeMin, maxEnd);
    const qint64 newDur = clampedEnd - clip.startMs;
    if (newDur == clip.durationMs) return false;
    const double ratio = static_cast<double>(clip.durationMs) / static_cast<double>(newDur);
    const double newSpeed = std::clamp(clip.speed * ratio, 0.05, 4.0);
    pushUndoSnapshot(captureSnapshot());
    clip.speed = newSpeed;
    clip.durationMs = newDur;
    clip.outMs = clip.inMs + std::max<qint64>(1, static_cast<qint64>(std::llround(newDur * newSpeed)));
    clip.fadeInMs = std::min(clip.fadeInMs, clip.durationMs);
    clip.fadeOutMs = std::min(clip.fadeOutMs, clip.durationMs);
    clampClipKeyframes(clip, clip.durationMs);
    recomputeTotalDuration();
    emit dataChanged(index(row), index(row));
    emit totalDurationChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::slipClip(int clipId, qint64 deltaMs) {
    if (deltaMs == 0) return false;
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& clip = clips_[static_cast<size_t>(row)];
    if (clip.layerLocked || clip.isText || clip.isShape || clip.isNull || clip.isCamera) return false;
    const qint64 maxIn = std::max<qint64>(0, clip.sourceDurationMs - clip.durationMs);
    const qint64 nextIn = std::clamp<qint64>(clip.inMs + deltaMs, 0, maxIn);
    if (nextIn == clip.inMs) return false;
    pushUndoSnapshot(captureSnapshot());
    clip.inMs = nextIn;
    clip.outMs = nextIn + clip.durationMs;
    emit dataChanged(index(row), index(row), { InMsRole, OutMsRole });
    emit timelineChanged();
    return true;
}

bool TimelineModel::isClipSelected(int clipId) const {
    return std::find(selectedClipIds_.begin(), selectedClipIds_.end(), clipId) != selectedClipIds_.end();
}

int TimelineModel::removeSelectedClips() {
    if (selectedClipIds_.empty()) return 0;
    std::vector<int> removeIds;
    auto addUniqueId = [&removeIds](int id) {
        if (std::find(removeIds.begin(), removeIds.end(), id) == removeIds.end()) removeIds.push_back(id);
    };
    for (const int selectedId : selectedClipIds_) {
        const TimelineClip* clip = clipById(selectedId);
        if (!clip || clip->layerLocked) continue;
        addUniqueId(clip->id);
        if (clip->linkGroupId > 0) {
            const int partnerIdx = partnerIndexOfClip(clip->id);
            if (partnerIdx >= 0) addUniqueId(clips_[static_cast<size_t>(partnerIdx)].id);
        }
    }
    if (removeIds.empty()) return 0;

    pushUndoSnapshot(captureSnapshot());
    std::vector<int> removeRows;
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        if (std::find(removeIds.begin(), removeIds.end(), clips_[static_cast<size_t>(i)].id) != removeIds.end()) {
            removeRows.push_back(i);
        }
    }
    std::sort(removeRows.begin(), removeRows.end(), std::greater<int>());
    for (const int r : removeRows) {
        beginRemoveRows(QModelIndex(), r, r);
        clips_.erase(clips_.begin() + r);
        endRemoveRows();
    }
    for (size_t i = 0; i < clips_.size(); ++i) {
        if (clips_[i].parentClipId >= 0 &&
            std::find(removeIds.begin(), removeIds.end(), clips_[i].parentClipId) != removeIds.end()) {
            clips_[i].parentClipId = -1;
            emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {ParentClipIdRole});
        }
    }

    selectedClipId_ = -1;
    selectedClipIds_.clear();
    recomputeTotalDuration();
    if (clips_.empty()) setPlaying(false);
    emit countChanged();
    emit totalDurationChanged();
    emit selectedClipIdChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return static_cast<int>(removeIds.size());
}

int TimelineModel::duplicateSelectedClips() {
    if (selectedClipIds_.empty()) return 0;
    std::vector<int> sourceIds;
    auto addUniqueSource = [&sourceIds](int id) {
        if (std::find(sourceIds.begin(), sourceIds.end(), id) == sourceIds.end()) sourceIds.push_back(id);
    };
    for (const int selectedId : selectedClipIds_) {
        const TimelineClip* clip = clipById(selectedId);
        if (!clip) continue;
        addUniqueSource(clip->id);
        if (clip->linkGroupId > 0) {
            const int partnerIdx = partnerIndexOfClip(clip->id);
            if (partnerIdx >= 0) addUniqueSource(clips_[static_cast<size_t>(partnerIdx)].id);
        }
    }
    if (sourceIds.empty()) return 0;

    pushUndoSnapshot(captureSnapshot());
    int baseOrder = nextLayerOrder();
    std::unordered_map<int, int> groupMap;
    std::vector<TimelineClip> copies;
    copies.reserve(sourceIds.size());
    std::vector<int> newIds;
    newIds.reserve(sourceIds.size());
    for (const int sourceId : sourceIds) {
        const TimelineClip* source = clipById(sourceId);
        if (!source) continue;
        TimelineClip copy = *source;
        copy.id = nextClipId_++;
        copy.layerOrder = baseOrder++;
        if (copy.linkGroupId > 0) {
            auto it = groupMap.find(copy.linkGroupId);
            if (it == groupMap.end()) {
                const int newGroupId = nextLinkGroupId_++;
                groupMap.emplace(copy.linkGroupId, newGroupId);
                copy.linkGroupId = newGroupId;
            } else {
                copy.linkGroupId = it->second;
            }
        }
        const int trackLimit = copy.isAudio
            ? static_cast<int>(audioTracks_.size()) - 1
            : static_cast<int>(tracks_.size()) - 1;
        copy.trackIndex = std::clamp(copy.trackIndex, 0, trackLimit);
        const qint64 desiredStart = source->startMs + source->durationMs;
        copy.startMs = resolveNonOverlappingStart(copy.isAudio, copy.trackIndex, desiredStart, copy.durationMs, -1);
        newIds.push_back(copy.id);
        copies.push_back(std::move(copy));
    }
    if (copies.empty()) return 0;

    const int row = static_cast<int>(clips_.size());
    beginInsertRows(QModelIndex(), row, row + static_cast<int>(copies.size()) - 1);
    for (auto& copy : copies) clips_.push_back(std::move(copy));
    endInsertRows();

    recomputeTotalDuration();
    emit countChanged();
    emit totalDurationChanged();
    selectedClipIds_ = newIds;
    selectedClipId_ = newIds.front();
    emit selectedClipIdChanged();
    emit timelineChanged();
    return static_cast<int>(newIds.size());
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

bool TimelineModel::linkSelectedClips() {
    if (selectedClipIds_.size() < 2) return false;
    int sharedGid = -1;
    bool allSameGroup = true;
    for (int id : selectedClipIds_) {
        const TimelineClip* c = clipById(id);
        if (!c) continue;
        if (sharedGid < 0) sharedGid = c->linkGroupId;
        else if (c->linkGroupId != sharedGid) allSameGroup = false;
    }
    if (allSameGroup && sharedGid > 0) return false;

    const int gid = nextLinkGroupId_++;
    pushUndoSnapshot(captureSnapshot());
    for (int i = 0; i < static_cast<int>(clips_.size()); ++i) {
        const int cid = clips_[static_cast<size_t>(i)].id;
        if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), cid) == selectedClipIds_.end()) continue;
        clips_[static_cast<size_t>(i)].linkGroupId = gid;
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

bool TimelineModel::toggleMarkerAt(qint64 timeMs, qint64 toleranceMs) {
    const qint64 tol = std::max<qint64>(0, toleranceMs);
    for (size_t i = 0; i < markers_.size(); ++i) {
        if (std::abs(markers_[i].timeMs - timeMs) <= tol) {
            pushUndoSnapshot(captureSnapshot());
            markers_.erase(markers_.begin() + static_cast<std::ptrdiff_t>(i));
            emit markersChanged();
            emit timelineChanged();
            return true;
        }
    }
    pushUndoSnapshot(captureSnapshot());
    TimelineMarker marker;
    marker.id = nextMarkerId_++;
    marker.timeMs = std::max<qint64>(0, timeMs);
    marker.label = QString();
    marker.color = QStringLiteral("#ef4444");
    const auto pos = std::lower_bound(markers_.begin(), markers_.end(), marker.timeMs,
        [](const TimelineMarker& item, qint64 t) { return item.timeMs < t; });
    markers_.insert(pos, marker);
    emit markersChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::removeMarkerById(int markerId) {
    const auto it = std::find_if(markers_.begin(), markers_.end(), [markerId](const TimelineMarker& marker) {
        return marker.id == markerId;
    });
    if (it == markers_.end()) return false;
    pushUndoSnapshot(captureSnapshot());
    markers_.erase(it);
    emit markersChanged();
    emit timelineChanged();
    return true;
}

void TimelineModel::clearMarkers() {
    if (markers_.empty()) return;
    pushUndoSnapshot(captureSnapshot());
    markers_.clear();
    nextMarkerId_ = 1;
    emit markersChanged();
    emit timelineChanged();
}

qint64 TimelineModel::nextMarkerMs(qint64 fromMs, int direction) const {
    if (direction < 0) {
        qint64 best = -1;
        for (const auto& marker : markers_) {
            if (marker.timeMs < fromMs && (best < 0 || marker.timeMs > best)) best = marker.timeMs;
        }
        return best;
    }
    if (direction > 0) {
        qint64 best = -1;
        for (const auto& marker : markers_) {
            if (marker.timeMs > fromMs && (best < 0 || marker.timeMs < best)) best = marker.timeMs;
        }
        return best;
    }
    return -1;
}

bool TimelineModel::hasMarkerNear(qint64 timeMs, qint64 toleranceMs) const {
    const qint64 tol = std::max<qint64>(0, toleranceMs);
    for (const auto& marker : markers_) {
        if (std::abs(marker.timeMs - timeMs) <= tol) return true;
    }
    return false;
}

void TimelineModel::setMarkers(std::vector<TimelineMarker> markers) {
    markers_ = std::move(markers);
    std::sort(markers_.begin(), markers_.end(), [](const TimelineMarker& a, const TimelineMarker& b) {
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        return a.id < b.id;
    });
    int maxId = 0;
    for (const auto& marker : markers_) maxId = std::max(maxId, marker.id);
    nextMarkerId_ = maxId + 1;
    emit markersChanged();
}

bool TimelineModel::toggleKeyframe(int clipId, const QString& propName, qint64 timelineMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const std::string key = propName.toStdString();
    const qint64 relMs = std::clamp<qint64>(timelineMs - c.startMs, 0, c.durationMs);
    auto it = c.keyframes.find(key);
    if (it != c.keyframes.end()) {
        const int idx = findKeyframeIndex(it->second, relMs);
        if (idx >= 0) {
            pushUndoSnapshot(captureSnapshot());
            it->second.erase(it->second.begin() + idx);
            if (it->second.empty()) c.keyframes.erase(it);
            emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
            emit clipVisualPropsChanged();
            return true;
        }
    }
    const TimelineClip eval = evaluateClipAt(c, timelineMs);
    QString color;
    double value = 0.0;
    bool effectParam = false;
    if (propName.startsWith(QStringLiteral("fx:"))) {
        const int separator = propName.indexOf(QLatin1Char(':'), 3);
        if (separator > 3) {
            bool ok = false;
            const int effectId = propName.mid(3, separator - 3).toInt(&ok);
            const QString param = propName.mid(separator + 1);
            const bool isP1 = param == QStringLiteral("p1");
            const bool isP2 = param == QStringLiteral("p2");
            if (ok && effectId > 0 && (isP1 || isP2)) {
                for (const auto& effect : eval.effects) {
                    if (effect.id != effectId) continue;
                    value = isP1 ? effect.param1 : effect.param2;
                    effectParam = true;
                    break;
                }
            }
        }
    }
    if (!effectParam) value = keyframePropValue(eval, key, &color);
    pushUndoSnapshot(captureSnapshot());
    cernia::timeline::upsertKeyframe(c.keyframes[key], relMs, value, color);
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::hasKeyframeAt(int clipId, const QString& propName, qint64 timelineMs) const {
    const auto* c = clipById(clipId);
    if (!c) return false;
    const auto it = c->keyframes.find(propName.toStdString());
    if (it == c->keyframes.end()) return false;
    return findKeyframeIndex(it->second, timelineMs - c->startMs) >= 0;
}

bool TimelineModel::hasAnyKeyframe(int clipId, const QString& propName) const {
    const auto* c = clipById(clipId);
    if (!c) return false;
    const auto it = c->keyframes.find(propName.toStdString());
    return it != c->keyframes.end() && !it->second.empty();
}

qint64 TimelineModel::prevKeyframeMs(int clipId, const QString& propName, qint64 timelineMs) const {
    const auto* c = clipById(clipId);
    if (!c) return -1;
    const auto it = c->keyframes.find(propName.toStdString());
    if (it == c->keyframes.end()) return -1;
    qint64 best = -1;
    for (const auto& kf : it->second) {
        const qint64 absMs = c->startMs + kf.timeMs;
        if (absMs < timelineMs) best = absMs;
        else break;
    }
    return best;
}

qint64 TimelineModel::nextKeyframeMs(int clipId, const QString& propName, qint64 timelineMs) const {
    const auto* c = clipById(clipId);
    if (!c) return -1;
    const auto it = c->keyframes.find(propName.toStdString());
    if (it == c->keyframes.end()) return -1;
    for (const auto& kf : it->second) {
        const qint64 absMs = c->startMs + kf.timeMs;
        if (absMs > timelineMs) return absMs;
    }
    return -1;
}

QVariantMap TimelineModel::keyframeEasingAt(
    int clipId,
    const QString& propName,
    qint64 timelineMs) const {
    QVariantMap out;
    out.insert(QStringLiteral("valid"), false);
    out.insert(QStringLiteral("type"), QStringLiteral("bezier"));
    out.insert(QStringLiteral("x1"), 0.0);
    out.insert(QStringLiteral("y1"), 0.0);
    out.insert(QStringLiteral("x2"), 1.0);
    out.insert(QStringLiteral("y2"), 1.0);
    out.insert(QStringLiteral("p1"), 3.0);
    out.insert(QStringLiteral("p2"), 0.5);
    out.insert(QStringLiteral("reversed"), false);
    const auto* c = clipById(clipId);
    if (!c) return out;
    const auto it = c->keyframes.find(propName.toStdString());
    if (it == c->keyframes.end()) return out;
    const int idx = findKeyframeAtOrBefore(it->second, timelineMs - c->startMs);
    if (idx < 0) return out;
    const auto& kf = it->second[static_cast<size_t>(idx)];
    out.insert(QStringLiteral("valid"), true);
    out.insert(QStringLiteral("type"), kf.easeType);
    out.insert(QStringLiteral("x1"), kf.easeX1);
    out.insert(QStringLiteral("y1"), kf.easeY1);
    out.insert(QStringLiteral("x2"), kf.easeX2);
    out.insert(QStringLiteral("y2"), kf.easeY2);
    out.insert(QStringLiteral("p1"), kf.easeParam1);
    out.insert(QStringLiteral("p2"), kf.easeParam2);
    out.insert(QStringLiteral("reversed"), kf.easeReversed);
    return out;
}

bool TimelineModel::setKeyframeEasing(
    int clipId,
    const QString& propName,
    qint64 timelineMs,
    double x1,
    double y1,
    double x2,
    double y2) {
    return setKeyframeEasingSpec(
        clipId, propName, timelineMs, QStringLiteral("bezier"), x1, y1, x2, y2, 3.0, 0.5, false);
}

bool TimelineModel::setKeyframeEasingSpec(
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
    bool reversed) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const auto it = c.keyframes.find(propName.toStdString());
    if (it == c.keyframes.end()) return false;
    const int idx = findKeyframeAtOrBefore(it->second, timelineMs - c.startMs);
    if (idx < 0) return false;
    pushUndoSnapshot(captureSnapshot());
    applyEasingSpec(it->second[static_cast<size_t>(idx)], easeType, x1, y1, x2, y2, p1, p2, reversed);
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::applyEasingToAllKeyframes(
    int clipId,
    const QString& propName,
    const QString& easeType,
    double x1,
    double y1,
    double x2,
    double y2,
    double p1,
    double p2,
    bool reversed) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    const std::string key = propName.toStdString();
    bool any = false;
    if (key.empty()) {
        for (const auto& entry : c.keyframes) {
            if (!entry.second.empty()) {
                any = true;
                break;
            }
        }
    } else {
        const auto it = c.keyframes.find(key);
        any = it != c.keyframes.end() && !it->second.empty();
    }
    if (!any) return false;
    pushUndoSnapshot(captureSnapshot());
    const auto apply = [&](std::vector<cernia::timeline::Keyframe>& track) {
        for (auto& kf : track) applyEasingSpec(kf, easeType, x1, y1, x2, y2, p1, p2, reversed);
    };
    if (key.empty()) {
        for (auto& entry : c.keyframes) apply(entry.second);
    } else {
        apply(c.keyframes[key]);
    }
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::moveKeyframeTime(int clipId, qint64 oldRelMs, qint64 newRelMs) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    bool any = false;
    for (const auto& entry : c.keyframes) {
        if (findKeyframeIndex(entry.second, oldRelMs) >= 0) {
            any = true;
            break;
        }
    }
    if (!any) return false;
    const qint64 clamped = std::clamp<qint64>(newRelMs, 0, c.durationMs);
    pushUndoSnapshot(captureSnapshot());
    for (auto& entry : c.keyframes) {
        bool moved = false;
        for (auto& kf : entry.second) {
            const qint64 diff = kf.timeMs - oldRelMs;
            if (diff >= -15 && diff <= 15) {
                kf.timeMs = clamped;
                moved = true;
            }
        }
        if (moved) {
            std::sort(entry.second.begin(), entry.second.end(), [](const auto& a, const auto& b) {
                return a.timeMs < b.timeMs;
            });
        }
    }
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole});
    emit clipVisualPropsChanged();
    return true;
}

bool TimelineModel::removeKeyframeAt(int clipId, qint64 relMs, int activeGroup) {
    const int row = indexOfClip(clipId);
    if (row < 0) return false;
    TimelineClip& c = clips_[static_cast<size_t>(row)];
    bool any = false;
    for (const auto& entry : c.keyframes) {
        if (activeGroup > 0 && keyframeGroupForProp(entry.first) != activeGroup) continue;
        for (const auto& kf : entry.second) {
            if (std::abs(kf.timeMs - relMs) <= 15) {
                any = true;
                break;
            }
        }
        if (any) break;
    }
    if (!any) return false;
    pushUndoSnapshot(captureSnapshot());
    for (auto it = c.keyframes.begin(); it != c.keyframes.end(); ) {
        if (activeGroup <= 0 || keyframeGroupForProp(it->first) == activeGroup) {
            auto& track = it->second;
            track.erase(std::remove_if(track.begin(), track.end(), [relMs](const auto& kf) {
                return std::abs(kf.timeMs - relMs) <= 15;
            }), track.end());
        }
        if (it->second.empty()) it = c.keyframes.erase(it);
        else ++it;
    }
    emit dataChanged(index(row), index(row), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::moveKeyframesBatch(const QVariantList& items, qint64 deltaMs) {
    if (items.isEmpty() || deltaMs == 0) return false;
    bool changed = false;
    std::vector<int> touchedRows;
    pushUndoSnapshot(captureSnapshot());
    for (const QVariant& itemVar : items) {
        const QVariantMap m = itemVar.toMap();
        const int clipId = m.value(QStringLiteral("clipId"), -1).toInt();
        const qint64 oldRelMs = m.value(QStringLiteral("relMs"), -1).toLongLong();
        const int row = indexOfClip(clipId);
        if (row < 0 || oldRelMs < 0) continue;
        TimelineClip& c = clips_[static_cast<size_t>(row)];
        const qint64 targetMs = std::clamp<qint64>(oldRelMs + deltaMs, 0, c.durationMs);
        if (targetMs == oldRelMs) continue;
        bool rowMoved = false;
        for (auto& entry : c.keyframes) {
            bool moved = false;
            for (auto& kf : entry.second) {
                if (std::abs(kf.timeMs - oldRelMs) <= 15) {
                    kf.timeMs = targetMs;
                    moved = true;
                    rowMoved = true;
                }
            }
            if (moved) {
                std::sort(entry.second.begin(), entry.second.end(), [](const auto& a, const auto& b) {
                    return a.timeMs < b.timeMs;
                });
            }
        }
        if (rowMoved) {
            changed = true;
            if (std::find(touchedRows.begin(), touchedRows.end(), row) == touchedRows.end()) {
                touchedRows.push_back(row);
            }
        }
    }
    if (!changed) return false;
    for (int r : touchedRows) {
        emit dataChanged(index(r), index(r), {KeyframeTimesRole, KeyframeEntriesRole});
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
}

bool TimelineModel::removeKeyframesBatch(const QVariantList& items) {
    if (items.isEmpty()) return false;
    bool any = false;
    std::vector<int> touchedRows;
    pushUndoSnapshot(captureSnapshot());
    for (const QVariant& itemVar : items) {
        const QVariantMap m = itemVar.toMap();
        const int clipId = m.value(QStringLiteral("clipId"), -1).toInt();
        const qint64 relMs = m.value(QStringLiteral("relMs"), -1).toLongLong();
        const int activeGroup = m.value(QStringLiteral("group"), 0).toInt();
        const int row = indexOfClip(clipId);
        if (row < 0 || relMs < 0) continue;
        TimelineClip& c = clips_[static_cast<size_t>(row)];
        bool rowRemoved = false;
        for (auto it = c.keyframes.begin(); it != c.keyframes.end();) {
            if (activeGroup <= 0 || keyframeGroupForProp(it->first) == activeGroup) {
                auto& track = it->second;
                const size_t before = track.size();
                track.erase(std::remove_if(track.begin(), track.end(), [relMs](const auto& kf) {
                    return std::abs(kf.timeMs - relMs) <= 15;
                }), track.end());
                if (track.size() != before) rowRemoved = true;
            }
            if (it->second.empty()) it = c.keyframes.erase(it);
            else ++it;
        }
        if (rowRemoved) {
            any = true;
            if (std::find(touchedRows.begin(), touchedRows.end(), row) == touchedRows.end()) {
                touchedRows.push_back(row);
            }
        }
    }
    if (!any) return false;
    for (int r : touchedRows) {
        emit dataChanged(index(r), index(r), {KeyframeTimesRole, KeyframeEntriesRole, EffectCountRole});
    }
    emit clipVisualPropsChanged();
    emit timelineChanged();
    return true;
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

    const TimelineClip* ignoredClip = ignoreClipId >= 0 ? clipById(ignoreClipId) : nullptr;
    const int ignoredLinkGroup = ignoredClip ? ignoredClip->linkGroupId : 0;

    std::vector<qint64> anchors;
    anchors.reserve(clips_.size() * 2 + markers_.size() + 2);
    anchors.push_back(0);
    if (positionMs_ > 0) anchors.push_back(positionMs_);
    for (const auto& marker : markers_) anchors.push_back(marker.timeMs);
    for (const auto& c : clips_) {
        if (c.id == ignoreClipId) continue;
        if (ignoredLinkGroup > 0 && c.linkGroupId == ignoredLinkGroup) continue;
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
    if (clips_[static_cast<size_t>(row)].layerLocked) return false;

    pushUndoSnapshot(captureSnapshot());
    const TimelineClip removed = clips_[static_cast<size_t>(row)];
    const int partnerRow = removed.linkGroupId > 0 ? partnerIndexOfClip(clipId) : -1;
    std::vector<int> removeRows{ row };
    if (partnerRow >= 0) removeRows.push_back(partnerRow);
    std::vector<int> removedIds{ removed.id };
    if (partnerRow >= 0) removedIds.push_back(clips_[static_cast<size_t>(partnerRow)].id);
    std::sort(removeRows.begin(), removeRows.end(), std::greater<int>());
    for (const int r : removeRows) {
        beginRemoveRows(QModelIndex(), r, r);
        clips_.erase(clips_.begin() + r);
        endRemoveRows();
    }

    for (size_t i = 0; i < clips_.size(); ++i) {
        for (const int removedId : removedIds) {
            if (clips_[i].parentClipId == removedId) {
                clips_[i].parentClipId = -1;
                emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {ParentClipIdRole});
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
    pruneSelectedClipIds();
    emit selectedClipIdChanged();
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
        if (c.isText || c.isShape) continue;
        if (normalizePathKey(c.sourcePath) == key) {
            anyMatch = true;
            break;
        }
    }
    if (!anyMatch) return 0;

    pushUndoSnapshot(captureSnapshot());
    int removed = 0;
    std::vector<int> removedIds;
    for (int i = static_cast<int>(clips_.size()) - 1; i >= 0; --i) {
        if (clips_[static_cast<size_t>(i)].isText || clips_[static_cast<size_t>(i)].isShape) continue;
        if (normalizePathKey(clips_[static_cast<size_t>(i)].sourcePath) == key) {
            const int clipId = clips_[static_cast<size_t>(i)].id;
            removedIds.push_back(clipId);
            beginRemoveRows(QModelIndex(), i, i);
            clips_.erase(clips_.begin() + i);
            endRemoveRows();
            ++removed;
        }
    }

    for (size_t i = 0; i < clips_.size(); ++i) {
        for (const int removedId : removedIds) {
            if (clips_[i].parentClipId == removedId) {
                clips_[i].parentClipId = -1;
                emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)), {ParentClipIdRole});
                break;
            }
        }
    }

    recomputeTotalDuration();
    pruneSelectedClipIds();
    if (clips_.empty()) {
        setPlaying(false);
        setSelectedClipId(-1);
    } else if (selectedClipId_ < 0) {
        setSelectedClipId(clips_.front().id);
    }

    emit selectedClipIdChanged();
    emit countChanged();
    emit totalDurationChanged();
    setPositionMs(positionMs_);
    emit timelineChanged();
    return removed;
}

void TimelineModel::clear() {
    if (clips_.empty() && totalDurationMs_ == 0 && positionMs_ == 0 && selectedClipId_ == -1 &&
        selectedClipIds_.empty() && markers_.empty()) {
        setPlaying(false);
        return;
    }
    const bool hadMarkers = !markers_.empty();
    pushUndoSnapshot(captureSnapshot());
    beginResetModel();
    clips_.clear();
    totalDurationMs_ = 0;
    endResetModel();

    markers_.clear();
    nextMarkerId_ = 1;
    nextGroupId_ = 1;
    setPlaying(false);
    setSelectedClipId(-1);
    setPositionMs(0);
    if (hadMarkers) emit markersChanged();
    emit countChanged();
    emit totalDurationChanged();
    emit timelineChanged();
}

void TimelineModel::setSelectedClipId(int clipId) {
    const std::vector<int> next = clipId >= 0 ? std::vector<int>{ clipId } : std::vector<int>{};
    if (selectedClipId_ == clipId && selectedClipIds_ == next) return;
    selectedClipId_ = clipId;
    selectedClipIds_ = next;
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
    bool allZeroOrder = true;
    for (const auto& c : clips_) {
        if (c.layerOrder != 0) {
            allZeroOrder = false;
            break;
        }
    }
    if (allZeroOrder && clips_.size() > 1) {
        std::vector<int> order(clips_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
        std::sort(order.begin(), order.end(), [this](int a, int b) {
            const auto& ca = clips_[static_cast<size_t>(a)];
            const auto& cb = clips_[static_cast<size_t>(b)];
            const int ka = ca.isAudio ? 0 : 1;
            const int kb = cb.isAudio ? 0 : 1;
            if (ka != kb) return ka < kb;
            if (ca.trackIndex != cb.trackIndex) return ca.trackIndex < cb.trackIndex;
            return ca.id < cb.id;
        });
        for (size_t i = 0; i < order.size(); ++i) {
            clips_[static_cast<size_t>(order[i])].layerOrder = static_cast<int>(i);
        }
    }
    nextClipId_ = std::max(nextClipId, maxId + 1);
    nextLinkGroupId_ = std::max(1, maxLinkGroupId + 1);
    int maxGroupId = 0;
    for (const auto& c : clips_) maxGroupId = std::max(maxGroupId, c.groupId);
    nextGroupId_ = std::max(1, maxGroupId + 1);
    selectedClipId_ = -1;
    selectedClipIds_.clear();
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
        if (c.isText || c.isShape) continue;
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
        if (c.isText || c.isShape) continue;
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
        if (clip.isAudio || clip.isNull || clip.isCamera) continue;
        if (clip.missing || !clip.layerVisible || !isTrackVisibleEffective(clip.trackIndex)) continue;
        if (probeMs >= clip.startMs && probeMs < clip.startMs + clip.durationMs) {
            const TimelineClip eval = evaluateClipAt(clip, probeMs);
            ActiveClipLookup entry;
            entry.found = true;
            entry.clipId = clip.id;
            entry.trackIndex = clip.trackIndex;
            entry.sourcePath = clip.sourcePath;
            const double speed = std::clamp(eval.speed, 0.05, 4.0);
            entry.localPtsMs = integrateClipSourceMs(clip, probeMs);
            if (!clip.isText && !clip.isShape && entry.localPtsMs >= clip.outMs) {
                entry.localPtsMs = std::max<qint64>(clip.inMs, clip.outMs - 1);
            }
            entry.aspectRatio = clip.aspectRatio;
            entry.audioMuted = isTrackMuted(clip.trackIndex);
            entry.scale = eval.scale;
            entry.offsetX = eval.offsetX;
            entry.offsetY = eval.offsetY;
            entry.opacity = eval.opacity * computeFadeFactor(probeMs - clip.startMs, clip.durationMs, clip.fadeInMs, clip.fadeOutMs);
            entry.volume = eval.volume;
            entry.isText = clip.isText;
            entry.layerOrder = clip.layerOrder;
            entry.isShape = clip.isShape;
            entry.scaleY = eval.scaleY;
            entry.rotationDeg = eval.rotationDeg;
            entry.pivotX = eval.pivotX;
            entry.pivotY = eval.pivotY;
            entry.offsetZ = eval.offsetZ;
            entry.skewX = eval.skewX;
            entry.skewY = eval.skewY;
            entry.speed = speed;
            entry.flipH = eval.flipH;
            entry.flipV = eval.flipV;
            entry.blendMode = eval.blendMode;
            entry.maskMode = eval.maskMode;
            entry.groupId = clip.groupId;
            entry.groupMask = clip.groupMask;
            stack.push_back(std::move(entry));
        }
    }

    std::sort(stack.begin(), stack.end(), [](const ActiveClipLookup& a, const ActiveClipLookup& b) {
        if (a.layerOrder != b.layerOrder) return a.layerOrder < b.layerOrder;
        if (a.trackIndex != b.trackIndex) return a.trackIndex < b.trackIndex;
        return a.clipId < b.clipId;
    });
    return stack;
}

std::optional<TimelineClip> TimelineModel::activeCameraAtPosition(qint64 posMs) const {
    if (clips_.empty() || totalDurationMs_ <= 0) return std::nullopt;
    qint64 probeMs = std::clamp<qint64>(posMs, 0, totalDurationMs_);
    if (probeMs >= totalDurationMs_) {
        probeMs = std::max<qint64>(0, totalDurationMs_ - 1);
    }
    std::optional<TimelineClip> best;
    for (const auto& clip : clips_) {
        if (!clip.isCamera || !clip.layerVisible || !isTrackVisibleEffective(clip.trackIndex)) continue;
        if (probeMs < clip.startMs || probeMs >= clip.startMs + clip.durationMs) continue;
        if (!best || clip.layerOrder > best->layerOrder) best = clip;
    }
    return best;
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
            seg.speed = winner.speed;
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
        if (!c.isAudio && !c.isText && !c.isShape && !c.missing && !c.sourcePath.isEmpty() &&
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

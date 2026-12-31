#include "project/ProjectStore.h"

#include "timeline/LiveTrackFlags.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace cernia::project {
namespace {

constexpr int kMaxTracks = cernia::timeline::LiveTrackFlags::kMaxTracks;

QString nowIsoUtc() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QString generateShortId() {
    return QUuid::createUuid().toString(QUuid::Id128).left(8).toLower();
}

QString generateProjectId() {
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddHHmmss"));
    return stamp + QLatin1Char('_') + generateShortId();
}

QString resolvePosterPath(const QString& projectFilePath, const QString& posterFile) {
    if (posterFile.isEmpty()) return {};
    const QFileInfo pfInfo(projectFilePath);
    const QString candidate = QDir(pfInfo.absolutePath()).filePath(posterFile);
    return QFileInfo::exists(candidate) ? candidate : QString();
}

QString resolveMaybeRelativePath(const QString& projectDir, const QString& rawPath) {
    if (rawPath.isEmpty()) return {};
    const QFileInfo fi(rawPath);
    if (fi.isAbsolute()) return QDir::cleanPath(rawPath);
    return QDir::cleanPath(QDir(projectDir).filePath(rawPath));
}

QString canonicalCompareKey(const QString& path) {
    const QString canon = QFileInfo(path).canonicalFilePath();
    if (!canon.isEmpty()) return QDir::cleanPath(canon).toLower();
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

qint64 computeClipsDuration(const std::vector<TimelineClip>& clips) {
    qint64 maxEnd = 0;
    for (const auto& c : clips) {
        maxEnd = std::max(maxEnd, c.startMs + c.durationMs);
    }
    return maxEnd;
}

QJsonObject serializeDocument(const ProjectDocument& doc) {
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    root.insert(QStringLiteral("id"), doc.id);
    root.insert(QStringLiteral("name"), doc.name);
    root.insert(QStringLiteral("createdAt"), doc.createdAt);
    root.insert(QStringLiteral("updatedAt"), doc.updatedAt);
    root.insert(QStringLiteral("posterFile"), doc.posterFile);

    QJsonObject seq;
    seq.insert(QStringLiteral("width"), doc.sequenceWidth);
    seq.insert(QStringLiteral("height"), doc.sequenceHeight);
    seq.insert(QStringLiteral("fps"), doc.sequenceFps);
    seq.insert(QStringLiteral("background"), normalizeSequenceBackground(doc.sequenceBackground));
    root.insert(QStringLiteral("sequence"), seq);

    QJsonArray foldersArr;
    for (const auto& f : doc.mediaFolders) {
        if (f.id.trimmed().isEmpty() || f.name.trimmed().isEmpty()) continue;
        QJsonObject fObj;
        fObj.insert(QStringLiteral("id"), f.id);
        fObj.insert(QStringLiteral("name"), f.name);
        foldersArr.append(fObj);
    }
    if (!foldersArr.isEmpty()) root.insert(QStringLiteral("mediaFolders"), foldersArr);

    QJsonArray mediaArr;
    for (const auto& m : doc.mediaBin) {
        QJsonObject obj;
        obj.insert(QStringLiteral("sourcePath"), m.sourcePath);
        obj.insert(QStringLiteral("fileName"), m.fileName);
        obj.insert(QStringLiteral("containerFormat"), m.containerFormat);
        obj.insert(QStringLiteral("containerLongName"), m.containerLongName);
        obj.insert(QStringLiteral("resolutionText"), m.resolutionText);
        obj.insert(QStringLiteral("aspectRatio"), m.aspectRatio);
        obj.insert(QStringLiteral("fps"), m.fps);
        obj.insert(QStringLiteral("fpsText"), m.fpsText);
        obj.insert(QStringLiteral("durationMs"), m.durationMs);
        obj.insert(QStringLiteral("durationText"), m.durationText);
        obj.insert(QStringLiteral("videoCodecText"), m.videoCodecText);
        obj.insert(QStringLiteral("audioCodecText"), m.audioCodecText);
        obj.insert(QStringLiteral("bitrateText"), m.bitrateText);
        obj.insert(QStringLiteral("fileSizeText"), m.fileSizeText);
        if (m.fileSizeBytes > 0) obj.insert(QStringLiteral("fileSizeBytes"), static_cast<double>(m.fileSizeBytes));
        if (!m.folderId.isEmpty()) obj.insert(QStringLiteral("folderId"), m.folderId);
        obj.insert(QStringLiteral("hasVideo"), m.hasVideo);
        obj.insert(QStringLiteral("hasAudio"), m.hasAudio);
        mediaArr.append(obj);
    }
    root.insert(QStringLiteral("mediaBin"), mediaArr);

    QJsonArray tracksArr;
    for (const auto& t : doc.tracks) {
        QJsonObject tObj;
        tObj.insert(QStringLiteral("visible"), t.visible);
        tObj.insert(QStringLiteral("muted"), t.muted);
        tracksArr.append(tObj);
    }

    QJsonArray audioTracksArr;
    for (const auto& t : doc.audioTracks) {
        QJsonObject tObj;
        tObj.insert(QStringLiteral("visible"), t.visible);
        tObj.insert(QStringLiteral("muted"), t.muted);
        audioTracksArr.append(tObj);
    }

    QJsonArray clipsArr;
    for (const auto& c : doc.clips) {
        QJsonObject cObj;
        cObj.insert(QStringLiteral("id"), c.id);
        cObj.insert(QStringLiteral("trackIndex"), c.trackIndex);
        cObj.insert(QStringLiteral("sourcePath"), c.sourcePath);
        cObj.insert(QStringLiteral("fileName"), c.fileName);
        cObj.insert(QStringLiteral("startMs"), c.startMs);
        cObj.insert(QStringLiteral("inMs"), c.inMs);
        cObj.insert(QStringLiteral("outMs"), c.outMs);
        cObj.insert(QStringLiteral("durationMs"), c.durationMs);
        cObj.insert(QStringLiteral("sourceDurationMs"), c.sourceDurationMs);
        cObj.insert(QStringLiteral("aspectRatio"), c.aspectRatio);
        cObj.insert(QStringLiteral("scale"), c.scale);
        cObj.insert(QStringLiteral("offsetX"), c.offsetX);
        cObj.insert(QStringLiteral("offsetY"), c.offsetY);
        cObj.insert(QStringLiteral("opacity"), c.opacity);
        cObj.insert(QStringLiteral("volume"), c.volume);
        cObj.insert(QStringLiteral("isAudio"), c.isAudio);
        cObj.insert(QStringLiteral("isText"), c.isText);
        if (c.isText) {
            cObj.insert(QStringLiteral("textContent"), c.textContent);
            cObj.insert(QStringLiteral("fontFamily"), c.fontFamily);
            cObj.insert(QStringLiteral("fontSize"), c.fontSize);
            cObj.insert(QStringLiteral("fontBold"), c.fontBold);
        if (c.fontItalic) cObj.insert(QStringLiteral("fontItalic"), true);
        if (std::abs(c.letterSpacing) > 1e-4) cObj.insert(QStringLiteral("letterSpacing"), c.letterSpacing);
        if (std::abs(c.lineHeight - 1.18) > 1e-4) cObj.insert(QStringLiteral("lineHeight"), c.lineHeight);
            cObj.insert(QStringLiteral("bgColor"), c.bgColor);
            cObj.insert(QStringLiteral("textAlign"), c.textAlign);
        }
        if (!c.isAudio) {
            cObj.insert(QStringLiteral("textColor"), c.textColor);
            cObj.insert(QStringLiteral("outlineColor"), c.outlineColor);
            cObj.insert(QStringLiteral("outlineWidth"), c.outlineWidth);
        }
        cObj.insert(QStringLiteral("layerOrder"), c.layerOrder);
        cObj.insert(QStringLiteral("layerVisible"), c.layerVisible);
        cObj.insert(QStringLiteral("layerLocked"), c.layerLocked);
        cObj.insert(QStringLiteral("layerMuted"), c.layerMuted);
        cObj.insert(QStringLiteral("isShape"), c.isShape);
        cObj.insert(QStringLiteral("shapeType"), c.shapeType);
        cObj.insert(QStringLiteral("shapeWidth"), c.shapeWidth);
        cObj.insert(QStringLiteral("shapeHeight"), c.shapeHeight);
        cObj.insert(QStringLiteral("cornerRadius"), c.cornerRadius);
        if (c.polygonSides != 6) cObj.insert(QStringLiteral("polygonSides"), c.polygonSides);
        if (!c.vectorPathData.isEmpty()) cObj.insert(QStringLiteral("vectorPathData"), c.vectorPathData);
        if (!c.vectorClosed) cObj.insert(QStringLiteral("vectorClosed"), c.vectorClosed);
        cObj.insert(QStringLiteral("trimStart"), c.trimStart);
        cObj.insert(QStringLiteral("trimEnd"), c.trimEnd);
        cObj.insert(QStringLiteral("trimOffset"), c.trimOffset);
        cObj.insert(QStringLiteral("scaleY"), c.scaleY);
        cObj.insert(QStringLiteral("scaleLinked"), c.scaleLinked);
        cObj.insert(QStringLiteral("rotationDeg"), c.rotationDeg);
        cObj.insert(QStringLiteral("pivotX"), c.pivotX);
        cObj.insert(QStringLiteral("pivotY"), c.pivotY);
        cObj.insert(QStringLiteral("offsetZ"), c.offsetZ);
        cObj.insert(QStringLiteral("skewX"), c.skewX);
        cObj.insert(QStringLiteral("skewY"), c.skewY);
        cObj.insert(QStringLiteral("speed"), c.speed);
        cObj.insert(QStringLiteral("flipH"), c.flipH);
        cObj.insert(QStringLiteral("flipV"), c.flipV);
        cObj.insert(QStringLiteral("fillEnabled"), c.fillEnabled);
        cObj.insert(QStringLiteral("strokeEnabled"), c.strokeEnabled);
        cObj.insert(QStringLiteral("shadowEnabled"), c.shadowEnabled);
        cObj.insert(QStringLiteral("shadowColor"), c.shadowColor);
        cObj.insert(QStringLiteral("shadowBlur"), c.shadowBlur);
        cObj.insert(QStringLiteral("shadowOffsetX"), c.shadowOffsetX);
        cObj.insert(QStringLiteral("shadowOffsetY"), c.shadowOffsetY);
        cObj.insert(QStringLiteral("fillMode"), c.fillMode);
        cObj.insert(QStringLiteral("fillColor2"), c.fillColor2);
        cObj.insert(QStringLiteral("fillGradientType"), c.fillGradientType);
        cObj.insert(QStringLiteral("fillGradientAngle"), c.fillGradientAngle);
        cObj.insert(QStringLiteral("strokeStyle"), c.strokeStyle);
        if (c.strokeCap != QStringLiteral("square")) cObj.insert(QStringLiteral("strokeCap"), c.strokeCap);
        if (c.strokeJoin != QStringLiteral("miter")) cObj.insert(QStringLiteral("strokeJoin"), c.strokeJoin);
        if (c.strokeStartMarker != QStringLiteral("none")) cObj.insert(QStringLiteral("strokeStartMarker"), c.strokeStartMarker);
        if (c.strokeEndMarker != QStringLiteral("none")) cObj.insert(QStringLiteral("strokeEndMarker"), c.strokeEndMarker);
        cObj.insert(QStringLiteral("borderEnabled"), c.borderEnabled);
        cObj.insert(QStringLiteral("borderColor"), c.borderColor);
        cObj.insert(QStringLiteral("borderWidth"), c.borderWidth);
        cObj.insert(QStringLiteral("borderAlign"), c.borderAlign);
        cObj.insert(QStringLiteral("shadowAlpha"), c.shadowAlpha);
        cObj.insert(QStringLiteral("blendMode"), c.blendMode);
        cObj.insert(QStringLiteral("parentClipId"), c.parentClipId);
        cObj.insert(QStringLiteral("isNull"), c.isNull);
        cObj.insert(QStringLiteral("isCamera"), c.isCamera);
        cObj.insert(QStringLiteral("maskMode"), c.maskMode);
        if (c.groupId > 0) cObj.insert(QStringLiteral("groupId"), c.groupId);
        if (c.groupMask) cObj.insert(QStringLiteral("groupMask"), true);
        cObj.insert(QStringLiteral("linkGroupId"), c.linkGroupId);
        cObj.insert(QStringLiteral("fadeInMs"), static_cast<double>(c.fadeInMs));
        cObj.insert(QStringLiteral("fadeOutMs"), static_cast<double>(c.fadeOutMs));
        if (!c.effects.empty()) {
            QJsonArray effectsArr;
            for (const auto& effect : c.effects) {
                QJsonObject effectObj;
                effectObj.insert(QStringLiteral("id"), effect.id);
                effectObj.insert(QStringLiteral("type"), effect.type);
                effectObj.insert(QStringLiteral("enabled"), effect.enabled);
                effectObj.insert(QStringLiteral("p1"), effect.param1);
                effectObj.insert(QStringLiteral("p2"), effect.param2);
                if (std::abs(effect.param3) > 1e-6) effectObj.insert(QStringLiteral("p3"), effect.param3);
                if (std::abs(effect.param4) > 1e-6) effectObj.insert(QStringLiteral("p4"), effect.param4);
                if (!effect.colorParam.isEmpty() && effect.colorParam != QStringLiteral("#ffffff")) {
                    effectObj.insert(QStringLiteral("color"), effect.colorParam);
                }
                effectsArr.append(effectObj);
            }
            cObj.insert(QStringLiteral("effects"), effectsArr);
        }
        if (!c.keyframes.empty()) {
            QJsonObject keyframesObj;
            for (const auto& entry : c.keyframes) {
                QJsonArray trackArr;
                for (const auto& kf : entry.second) {
                    QJsonObject kfObj;
                    kfObj.insert(QStringLiteral("t"), kf.timeMs);
                    kfObj.insert(QStringLiteral("v"), kf.value);
                    kfObj.insert(QStringLiteral("c"), kf.colorValue);
                    kfObj.insert(QStringLiteral("x1"), kf.easeX1);
                    kfObj.insert(QStringLiteral("y1"), kf.easeY1);
                    kfObj.insert(QStringLiteral("x2"), kf.easeX2);
                    kfObj.insert(QStringLiteral("y2"), kf.easeY2);
                    if (kf.easeType != QLatin1String("bezier")) {
                        kfObj.insert(QStringLiteral("et"), kf.easeType);
                    }
                    if (kf.easeParam1 != 3.0) kfObj.insert(QStringLiteral("ep1"), kf.easeParam1);
                    if (kf.easeParam2 != 0.5) kfObj.insert(QStringLiteral("ep2"), kf.easeParam2);
                    if (kf.easeReversed) kfObj.insert(QStringLiteral("er"), true);
                    trackArr.append(kfObj);
                }
                keyframesObj.insert(QString::fromStdString(entry.first), trackArr);
            }
            cObj.insert(QStringLiteral("keyframes"), keyframesObj);
        }
        clipsArr.append(cObj);
    }

    QJsonObject tl;
    tl.insert(QStringLiteral("trackCount"), static_cast<int>(doc.tracks.size()));
    tl.insert(QStringLiteral("tracks"), tracksArr);
    tl.insert(QStringLiteral("audioTracks"), audioTracksArr);
    tl.insert(QStringLiteral("positionMs"), doc.positionMs);
    tl.insert(QStringLiteral("nextClipId"), doc.nextClipId);
    tl.insert(QStringLiteral("clips"), clipsArr);
    if (!doc.markers.empty()) {
        QJsonArray markersArr;
        for (const auto& marker : doc.markers) {
            QJsonObject markerObj;
            markerObj.insert(QStringLiteral("id"), marker.id);
            markerObj.insert(QStringLiteral("t"), marker.timeMs);
            markerObj.insert(QStringLiteral("label"), marker.label);
            markerObj.insert(QStringLiteral("color"), marker.color);
            markersArr.append(markerObj);
        }
        tl.insert(QStringLiteral("markers"), markersArr);
    }
    root.insert(QStringLiteral("timeline"), tl);

    if (!doc.bundledFonts.isEmpty()) {
        QJsonArray fontsArr;
        for (const QString& f : doc.bundledFonts) {
            if (!f.trimmed().isEmpty()) fontsArr.append(f);
        }
        if (!fontsArr.isEmpty()) root.insert(QStringLiteral("bundledFonts"), fontsArr);
    }

    return root;
}

bool deserializeDocument(const QByteArray& bytes, const QString& projectDir, ProjectDocument& outDoc, QString& errorOut) {
    QJsonParseError parseErr;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(bytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
        errorOut = QStringLiteral("Invalid project JSON: %1").arg(parseErr.errorString());
        return false;
    }

    const QJsonObject root = jsonDoc.object();
    const int schema = root.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (schema != kSchemaVersion) {
        errorOut = QStringLiteral("Unsupported project schema version: %1").arg(schema);
        return false;
    }

    ProjectDocument doc;
    doc.schemaVersion = schema;
    doc.id = root.value(QStringLiteral("id")).toString();
    doc.name = root.value(QStringLiteral("name")).toString(QStringLiteral("Untitled Project"));
    if (doc.name.trimmed().isEmpty()) doc.name = QStringLiteral("Untitled Project");
    doc.createdAt = root.value(QStringLiteral("createdAt")).toString();
    doc.updatedAt = root.value(QStringLiteral("updatedAt")).toString();
    doc.posterFile = root.value(QStringLiteral("posterFile")).toString(QStringLiteral("poster.jpg"));

    const QJsonObject seq = root.value(QStringLiteral("sequence")).toObject();
    const int rawW = seq.value(QStringLiteral("width")).toInt(1920);
    const int rawH = seq.value(QStringLiteral("height")).toInt(1080);
    doc.sequenceWidth = std::max(128, std::min(7680, (rawW / 2) * 2));
    doc.sequenceHeight = std::max(128, std::min(4320, (rawH / 2) * 2));
    doc.sequenceFps = normalizeSequenceFps(seq.value(QStringLiteral("fps")).toDouble(30.0));
    doc.sequenceBackground = normalizeSequenceBackground(seq.value(QStringLiteral("background")).toString());

    const QJsonArray bundledFontsArr = root.value(QStringLiteral("bundledFonts")).toArray();
    for (const QJsonValue& val : bundledFontsArr) {
        const QString resolved = resolveMaybeRelativePath(projectDir, val.toString());
        if (!resolved.isEmpty() && !doc.bundledFonts.contains(resolved)) {
            doc.bundledFonts.push_back(resolved);
        }
    }

    const QJsonArray foldersArr = root.value(QStringLiteral("mediaFolders")).toArray();
    for (const QJsonValue& val : foldersArr) {
        if (!val.isObject()) continue;
        const QJsonObject fObj = val.toObject();
        MediaFolder f;
        f.id = fObj.value(QStringLiteral("id")).toString().trimmed();
        f.name = fObj.value(QStringLiteral("name")).toString().trimmed();
        if (!f.id.isEmpty() && !f.name.isEmpty()) doc.mediaFolders.push_back(std::move(f));
    }

    const QJsonArray mediaArr = root.value(QStringLiteral("mediaBin")).toArray();
    doc.mediaBin.reserve(static_cast<size_t>(mediaArr.size()));
    for (const QJsonValue& val : mediaArr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        ProjectMediaItem item;
        item.sourcePath = resolveMaybeRelativePath(projectDir, obj.value(QStringLiteral("sourcePath")).toString());
        item.fileName = obj.value(QStringLiteral("fileName")).toString();
        item.containerFormat = obj.value(QStringLiteral("containerFormat")).toString(QStringLiteral("-"));
        item.containerLongName = obj.value(QStringLiteral("containerLongName")).toString();
        item.resolutionText = obj.value(QStringLiteral("resolutionText")).toString(QStringLiteral("-"));
        const double ar = obj.value(QStringLiteral("aspectRatio")).toDouble(16.0 / 9.0);
        item.aspectRatio = (std::isfinite(ar) && ar > 0.05) ? ar : (16.0 / 9.0);
        item.fps = normalizeSequenceFps(obj.value(QStringLiteral("fps")).toDouble(30.0));
        item.fpsText = obj.value(QStringLiteral("fpsText")).toString(QStringLiteral("-"));
        item.durationMs = std::max<qint64>(0, static_cast<qint64>(obj.value(QStringLiteral("durationMs")).toDouble(0.0)));
        item.durationText = obj.value(QStringLiteral("durationText")).toString(QStringLiteral("00:00:00:00"));
        item.videoCodecText = obj.value(QStringLiteral("videoCodecText")).toString(QStringLiteral("-"));
        item.audioCodecText = obj.value(QStringLiteral("audioCodecText")).toString(QStringLiteral("-"));
        item.bitrateText = obj.value(QStringLiteral("bitrateText")).toString(QStringLiteral("-"));
        item.fileSizeText = obj.value(QStringLiteral("fileSizeText")).toString(QStringLiteral("-"));
        item.fileSizeBytes = std::max<qint64>(0, static_cast<qint64>(obj.value(QStringLiteral("fileSizeBytes")).toDouble(0.0)));
        item.folderId = obj.value(QStringLiteral("folderId")).toString().trimmed();
        item.hasVideo = obj.value(QStringLiteral("hasVideo")).toBool(false);
        item.hasAudio = obj.value(QStringLiteral("hasAudio")).toBool(false);
        item.missing = !QFileInfo::exists(item.sourcePath);
        if (!item.sourcePath.isEmpty()) {
            doc.mediaBin.push_back(std::move(item));
        }
    }

    const QJsonObject tl = root.value(QStringLiteral("timeline")).toObject();
    const QJsonArray tracksArr = tl.value(QStringLiteral("tracks")).toArray();
    doc.tracks.clear();
    for (int i = 0; i < tracksArr.size() && i < kMaxTracks; ++i) {
        const QJsonObject tObj = tracksArr[i].toObject();
        doc.tracks.push_back(TrackState{
            tObj.value(QStringLiteral("visible")).toBool(true),
            tObj.value(QStringLiteral("muted")).toBool(false)
        });
    }
    const int declaredTracks = std::clamp(tl.value(QStringLiteral("trackCount")).toInt(static_cast<int>(doc.tracks.size())), 1, kMaxTracks);
    while (static_cast<int>(doc.tracks.size()) < declaredTracks) {
        doc.tracks.push_back(TrackState{});
    }
    if (doc.tracks.empty()) {
        doc.tracks = { TrackState{}, TrackState{} };
    }

    const QJsonArray audioTracksArr = tl.value(QStringLiteral("audioTracks")).toArray();
    doc.audioTracks.clear();
    for (int i = 0; i < audioTracksArr.size() && i < kMaxTracks; ++i) {
        const QJsonObject tObj = audioTracksArr[i].toObject();
        doc.audioTracks.push_back(TrackState{
            tObj.value(QStringLiteral("visible")).toBool(true),
            tObj.value(QStringLiteral("muted")).toBool(false)
        });
    }
    if (doc.audioTracks.empty()) {
        doc.audioTracks = { TrackState{}, TrackState{} };
    }

    int maxClipId = 0;
    const QJsonArray clipsArr = tl.value(QStringLiteral("clips")).toArray();
    doc.clips.reserve(static_cast<size_t>(clipsArr.size()));
    bool anyHadLayerOrder = false;
    for (const QJsonValue& val : clipsArr) {
        if (!val.isObject()) continue;
        const QJsonObject cObj = val.toObject();
        TimelineClip c;
        c.id = cObj.value(QStringLiteral("id")).toInt(0);
        if (c.id <= 0) c.id = maxClipId + 1;
        maxClipId = std::max(maxClipId, c.id);
        c.isAudio = cObj.value(QStringLiteral("isAudio")).toBool(false);
        c.isText = cObj.value(QStringLiteral("isText")).toBool(false);
        c.linkGroupId = std::max(0, cObj.value(QStringLiteral("linkGroupId")).toInt(0));
        c.trackIndex = std::clamp(
            cObj.value(QStringLiteral("trackIndex")).toInt(0),
            0,
            static_cast<int>(c.isAudio ? doc.audioTracks.size() : doc.tracks.size()) - 1);
        c.sourcePath = resolveMaybeRelativePath(projectDir, cObj.value(QStringLiteral("sourcePath")).toString());
        c.fileName = cObj.value(QStringLiteral("fileName")).toString();
        c.startMs = std::max<qint64>(0, static_cast<qint64>(cObj.value(QStringLiteral("startMs")).toDouble(0.0)));
        c.inMs = std::max<qint64>(0, static_cast<qint64>(cObj.value(QStringLiteral("inMs")).toDouble(0.0)));
        c.durationMs = std::max<qint64>(1, static_cast<qint64>(cObj.value(QStringLiteral("durationMs")).toDouble(1.0)));
        c.outMs = std::max<qint64>(c.inMs + c.durationMs, static_cast<qint64>(cObj.value(QStringLiteral("outMs")).toDouble(static_cast<double>(c.inMs + c.durationMs))));
        c.sourceDurationMs = std::max<qint64>(c.outMs, static_cast<qint64>(cObj.value(QStringLiteral("sourceDurationMs")).toDouble(static_cast<double>(c.outMs))));
        const double ar = cObj.value(QStringLiteral("aspectRatio")).toDouble(16.0 / 9.0);
        c.aspectRatio = (std::isfinite(ar) && ar > 0.05) ? ar : (16.0 / 9.0);
        c.scale = std::clamp(cObj.value(QStringLiteral("scale")).toDouble(1.0), 0.0001, 1000.0);
        c.offsetX = cObj.value(QStringLiteral("offsetX")).toDouble(0.0);
        c.offsetY = cObj.value(QStringLiteral("offsetY")).toDouble(0.0);
        c.opacity = std::clamp(cObj.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);
        c.volume = std::clamp(cObj.value(QStringLiteral("volume")).toDouble(1.0), 0.0, 2.0);
        c.fadeInMs = std::clamp<qint64>(static_cast<qint64>(cObj.value(QStringLiteral("fadeInMs")).toDouble(0.0)), 0, c.durationMs);
        c.fadeOutMs = std::clamp<qint64>(static_cast<qint64>(cObj.value(QStringLiteral("fadeOutMs")).toDouble(0.0)), 0, c.durationMs);
        if (cObj.contains(QStringLiteral("layerOrder"))) anyHadLayerOrder = true;
        c.layerOrder = cObj.value(QStringLiteral("layerOrder")).toInt(0);
        c.layerVisible = cObj.value(QStringLiteral("layerVisible")).toBool(true);
        c.layerLocked = cObj.value(QStringLiteral("layerLocked")).toBool(false);
        c.layerMuted = cObj.value(QStringLiteral("layerMuted")).toBool(false);
        c.isShape = cObj.value(QStringLiteral("isShape")).toBool(false);
        c.parentClipId = cObj.value(QStringLiteral("parentClipId")).toInt(-1);
        c.isNull = cObj.value(QStringLiteral("isNull")).toBool(false);
        c.isCamera = cObj.value(QStringLiteral("isCamera")).toBool(false);
        c.maskMode = cObj.value(QStringLiteral("maskMode")).toString(QStringLiteral("none"));
        if (c.maskMode != QStringLiteral("mask") && c.maskMode != QStringLiteral("exclude")) {
            c.maskMode = QStringLiteral("none");
        }
        c.groupId = std::max(0, cObj.value(QStringLiteral("groupId")).toInt(0));
        c.groupMask = cObj.value(QStringLiteral("groupMask")).toBool(false);
        c.shapeType = cObj.value(QStringLiteral("shapeType")).toString(QStringLiteral("roundedRect"));
        c.shapeWidth = std::clamp(cObj.value(QStringLiteral("shapeWidth")).toDouble(360.0), 16.0, 4096.0);
        c.shapeHeight = std::clamp(cObj.value(QStringLiteral("shapeHeight")).toDouble(360.0), 16.0, 4096.0);
        c.cornerRadius = std::clamp(cObj.value(QStringLiteral("cornerRadius")).toDouble(32.0), 0.0, std::min(c.shapeWidth, c.shapeHeight) * 0.5);
        c.polygonSides = std::clamp(cObj.value(QStringLiteral("polygonSides")).toInt(6), 3, 24);
        c.vectorPathData = cObj.value(QStringLiteral("vectorPathData")).toString();
        c.vectorClosed = cObj.value(QStringLiteral("vectorClosed")).toBool(true);
        c.trimStart = std::clamp(cObj.value(QStringLiteral("trimStart")).toDouble(0.0), 0.0, 1.0);
        c.trimEnd = std::clamp(cObj.value(QStringLiteral("trimEnd")).toDouble(1.0), 0.0, 1.0);
        c.trimOffset = std::clamp(cObj.value(QStringLiteral("trimOffset")).toDouble(0.0), -360.0, 360.0);
        c.scaleY = cObj.contains(QStringLiteral("scaleY"))
            ? std::clamp(cObj.value(QStringLiteral("scaleY")).toDouble(c.scale), 0.0001, 1000.0)
            : c.scale;
        c.scaleLinked = cObj.value(QStringLiteral("scaleLinked")).toBool(true);
        c.rotationDeg = std::clamp(cObj.value(QStringLiteral("rotationDeg")).toDouble(0.0), -36000000.0, 36000000.0);
        c.pivotX = std::clamp(cObj.value(QStringLiteral("pivotX")).toDouble(0.0), -1000000.0, 1000000.0);
        c.pivotY = std::clamp(cObj.value(QStringLiteral("pivotY")).toDouble(0.0), -1000000.0, 1000000.0);
        c.offsetZ = std::clamp(cObj.value(QStringLiteral("offsetZ")).toDouble(0.0), -1000000.0, 999.0);
        c.skewX = std::clamp(cObj.value(QStringLiteral("skewX")).toDouble(0.0), -89.9, 89.9);
        c.skewY = std::clamp(cObj.value(QStringLiteral("skewY")).toDouble(0.0), -89.9, 89.9);
        c.speed = std::clamp(cObj.value(QStringLiteral("speed")).toDouble(1.0), 0.05, 4.0);
        c.flipH = cObj.value(QStringLiteral("flipH")).toBool(false);
        c.flipV = cObj.value(QStringLiteral("flipV")).toBool(false);
        c.fillEnabled = cObj.value(QStringLiteral("fillEnabled")).toBool(true);
        if (c.isText) {
            c.textContent = cObj.value(QStringLiteral("textContent")).toString(QStringLiteral("Title"));
            c.fontFamily = cObj.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Segoe UI"));
            c.fontSize = std::clamp(cObj.value(QStringLiteral("fontSize")).toInt(64), 16, 240);
            c.fontBold = cObj.value(QStringLiteral("fontBold")).toBool(true);
        c.fontItalic = cObj.value(QStringLiteral("fontItalic")).toBool(false);
        c.letterSpacing = std::clamp(cObj.value(QStringLiteral("letterSpacing")).toDouble(0.0), -20.0, 80.0);
        c.lineHeight = std::clamp(cObj.value(QStringLiteral("lineHeight")).toDouble(1.18), 0.6, 3.0);
            c.bgColor = cObj.value(QStringLiteral("bgColor")).toString(QStringLiteral("transparent"));
            c.textAlign = std::clamp(cObj.value(QStringLiteral("textAlign")).toInt(1), 0, 2);
        }
        if (!c.isAudio) {
            c.textColor = cObj.value(QStringLiteral("textColor")).toString(
                c.isText ? QStringLiteral("#ffffff") : (c.isShape ? QStringLiteral("#e4e4e7") : QStringLiteral("#ffffff")));
            c.outlineColor = cObj.value(QStringLiteral("outlineColor")).toString(QStringLiteral("#000000"));
            c.outlineWidth = std::clamp(cObj.value(QStringLiteral("outlineWidth")).toInt(4), 0, 32);
        }
        const QString defaultFillMode = (c.isText || c.isShape)
            ? (c.fillEnabled ? QStringLiteral("solid") : QStringLiteral("none"))
            : QStringLiteral("default");
        c.fillMode = cObj.value(QStringLiteral("fillMode")).toString(defaultFillMode);
        c.fillColor2 = cObj.value(QStringLiteral("fillColor2")).toString(QStringLiteral("#71717a"));
        c.fillGradientType = cObj.value(QStringLiteral("fillGradientType")).toString(QStringLiteral("linear"));
        c.fillGradientAngle = std::clamp(cObj.value(QStringLiteral("fillGradientAngle")).toDouble(90.0), 0.0, 360.0);
        c.strokeStyle = cObj.value(QStringLiteral("strokeStyle")).toString(QStringLiteral("square"));
        c.strokeCap = cObj.value(QStringLiteral("strokeCap")).toString(QStringLiteral("square"));
        c.strokeJoin = cObj.value(QStringLiteral("strokeJoin")).toString(QStringLiteral("miter"));
        c.strokeStartMarker = cObj.value(QStringLiteral("strokeStartMarker")).toString(QStringLiteral("none"));
        c.strokeEndMarker = cObj.value(QStringLiteral("strokeEndMarker")).toString(QStringLiteral("none"));
        c.strokeEnabled = cObj.value(QStringLiteral("strokeEnabled")).toBool(
            (c.isText || c.isShape) ? (c.outlineWidth > 0) : false);
        c.borderEnabled = cObj.value(QStringLiteral("borderEnabled")).toBool(false);
        c.borderColor = cObj.value(QStringLiteral("borderColor")).toString(QStringLiteral("#ffffff"));
        c.borderWidth = std::clamp(cObj.value(QStringLiteral("borderWidth")).toInt(4), 0, 32);
        c.borderAlign = cObj.value(QStringLiteral("borderAlign")).toString(QStringLiteral("inside"));
        c.shadowEnabled = cObj.value(QStringLiteral("shadowEnabled")).toBool(false);
        c.shadowColor = cObj.value(QStringLiteral("shadowColor")).toString(QStringLiteral("#99000000"));
        c.shadowAlpha = std::clamp(cObj.value(QStringLiteral("shadowAlpha")).toDouble(0.6), 0.0, 1.0);
        c.shadowBlur = std::clamp(cObj.value(QStringLiteral("shadowBlur")).toInt(12), 0, 32);
        c.shadowOffsetX = std::clamp(cObj.value(QStringLiteral("shadowOffsetX")).toDouble(6.0), -4096.0, 4096.0);
        c.shadowOffsetY = std::clamp(cObj.value(QStringLiteral("shadowOffsetY")).toDouble(6.0), -4096.0, 4096.0);
        c.blendMode = cObj.value(QStringLiteral("blendMode")).toString(QStringLiteral("normal"));
        const QJsonArray effectsArr = cObj.value(QStringLiteral("effects")).toArray();
        int maxEffectId = 0;
        for (const QJsonValue& effectVal : effectsArr) {
            const QJsonObject effectObj = effectVal.toObject();
            const int effectId = effectObj.value(QStringLiteral("id")).toInt(0);
            const QString effectType = effectObj.value(QStringLiteral("type")).toString();
            if (effectId <= 0 || effectType.isEmpty()) continue;
            cernia::media::LayerEffect effect = cernia::media::makeDefaultLayerEffect(effectId, effectType);
            effect.enabled = effectObj.value(QStringLiteral("enabled")).toBool(true);
            if (effectObj.contains(QStringLiteral("p1"))) {
                effect.param1 = effectObj.value(QStringLiteral("p1")).toDouble(effect.param1);
            }
            if (effectObj.contains(QStringLiteral("p2"))) {
                effect.param2 = effectObj.value(QStringLiteral("p2")).toDouble(effect.param2);
            }
            if (effectObj.contains(QStringLiteral("p3"))) {
                effect.param3 = effectObj.value(QStringLiteral("p3")).toDouble(effect.param3);
            }
            if (effectObj.contains(QStringLiteral("p4"))) {
                effect.param4 = effectObj.value(QStringLiteral("p4")).toDouble(effect.param4);
            }
            if (effectObj.contains(QStringLiteral("color"))) {
                const QString col = effectObj.value(QStringLiteral("color")).toString();
                if (!col.isEmpty()) effect.colorParam = col;
            }
            c.effects.push_back(effect);
            maxEffectId = std::max(maxEffectId, effectId);
        }
        c.nextEffectId = maxEffectId + 1;
        const QJsonObject keyframesObj = cObj.value(QStringLiteral("keyframes")).toObject();
        for (auto it = keyframesObj.begin(); it != keyframesObj.end(); ++it) {
            std::vector<cernia::timeline::Keyframe> track;
            const QJsonArray trackArr = it.value().toArray();
            track.reserve(static_cast<size_t>(trackArr.size()));
            for (const QJsonValue& kfVal : trackArr) {
                const QJsonObject kfObj = kfVal.toObject();
                cernia::timeline::Keyframe kf;
                kf.timeMs = static_cast<qint64>(kfObj.value(QStringLiteral("t")).toDouble(0.0));
                kf.value = kfObj.value(QStringLiteral("v")).toDouble(0.0);
                kf.colorValue = kfObj.value(QStringLiteral("c")).toString();
                kf.easeX1 = kfObj.value(QStringLiteral("x1")).toDouble(0.0);
                kf.easeY1 = kfObj.value(QStringLiteral("y1")).toDouble(0.0);
                kf.easeX2 = kfObj.value(QStringLiteral("x2")).toDouble(1.0);
                kf.easeY2 = kfObj.value(QStringLiteral("y2")).toDouble(1.0);
                kf.easeType = kfObj.value(QStringLiteral("et")).toString(QStringLiteral("bezier"));
                kf.easeParam1 = kfObj.value(QStringLiteral("ep1")).toDouble(3.0);
                kf.easeParam2 = kfObj.value(QStringLiteral("ep2")).toDouble(0.5);
                kf.easeReversed = kfObj.value(QStringLiteral("er")).toBool(false);
                track.push_back(std::move(kf));
            }
            std::sort(track.begin(), track.end(), [](const auto& a, const auto& b) {
                return a.timeMs < b.timeMs;
            });
            if (!track.empty()) c.keyframes[it.key().toStdString()] = std::move(track);
        }
        if (c.isText) {
            c.missing = false;
            doc.clips.push_back(std::move(c));
        } else if (c.isShape) {
            c.missing = false;
            doc.clips.push_back(std::move(c));
        } else if (c.isNull || c.isCamera) {
            c.missing = false;
            doc.clips.push_back(std::move(c));
        } else {
            c.missing = !QFileInfo::exists(c.sourcePath);
            if (!c.sourcePath.isEmpty()) {
                doc.clips.push_back(std::move(c));
            }
        }
    }

    if (!anyHadLayerOrder && doc.clips.size() > 1) {
        std::vector<int> order(doc.clips.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
        std::sort(order.begin(), order.end(), [&doc](int a, int b) {
            const TimelineClip& ca = doc.clips[static_cast<size_t>(a)];
            const TimelineClip& cb = doc.clips[static_cast<size_t>(b)];
            const int ka = ca.isAudio ? 0 : 1;
            const int kb = cb.isAudio ? 0 : 1;
            if (ka != kb) return ka < kb;
            if (ca.trackIndex != cb.trackIndex) return ca.trackIndex < cb.trackIndex;
            return ca.id < cb.id;
        });
        for (size_t i = 0; i < order.size(); ++i) {
            doc.clips[static_cast<size_t>(order[i])].layerOrder = static_cast<int>(i);
        }
    }

    doc.positionMs = std::max<qint64>(0, static_cast<qint64>(tl.value(QStringLiteral("positionMs")).toDouble(0.0)));
    const int savedNextId = tl.value(QStringLiteral("nextClipId")).toInt(1);
    doc.nextClipId = std::max(savedNextId, maxClipId + 1);

    const QJsonArray markersArr = tl.value(QStringLiteral("markers")).toArray();
    doc.markers.clear();
    doc.markers.reserve(static_cast<size_t>(markersArr.size()));
    int maxMarkerId = 0;
    for (const QJsonValue& val : markersArr) {
        if (!val.isObject()) continue;
        const QJsonObject markerObj = val.toObject();
        TimelineMarker marker;
        marker.id = markerObj.value(QStringLiteral("id")).toInt(0);
        if (marker.id <= 0) marker.id = maxMarkerId + 1;
        maxMarkerId = std::max(maxMarkerId, marker.id);
        marker.timeMs = std::max<qint64>(0, static_cast<qint64>(markerObj.value(QStringLiteral("t")).toDouble(0.0)));
        marker.label = markerObj.value(QStringLiteral("label")).toString();
        const QString color = markerObj.value(QStringLiteral("color")).toString();
        marker.color = color.isEmpty() ? QStringLiteral("#ef4444") : color;
        doc.markers.push_back(std::move(marker));
    }
    std::sort(doc.markers.begin(), doc.markers.end(), [](const TimelineMarker& a, const TimelineMarker& b) {
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        return a.id < b.id;
    });

    outDoc = std::move(doc);
    return true;
}

ProjectSummary summaryFromDoc(const ProjectDocument& doc, const QString& filePath) {
    ProjectSummary sum;
    sum.id = doc.id.isEmpty() ? QFileInfo(filePath).dir().dirName() : doc.id;
    sum.name = doc.name;
    sum.projectFilePath = QDir::cleanPath(filePath);
    sum.posterPath = resolvePosterPath(filePath, doc.posterFile);
    sum.createdAt = doc.createdAt;
    sum.updatedAt = doc.updatedAt;
    sum.sequenceWidth = doc.sequenceWidth;
    sum.sequenceHeight = doc.sequenceHeight;
    sum.sequenceFps = doc.sequenceFps;
    sum.sequenceBackground = doc.sequenceBackground;
    sum.durationMs = computeClipsDuration(doc.clips);
    sum.clipCount = static_cast<int>(doc.clips.size());
    return sum;
}

bool writeBytesAtomic(const QString& filePath, const QByteArray& bytes, QString& errorOut) {
    const QFileInfo fi(filePath);
    if (!QDir().mkpath(fi.absolutePath())) {
        errorOut = QStringLiteral("Failed to create directory");
        return false;
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorOut = file.errorString();
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        errorOut = QStringLiteral("Failed to write full file");
        return false;
    }
    if (!file.commit()) {
        errorOut = file.errorString();
        return false;
    }
    return true;
}

}

QString normalizeSequenceBackground(const QString& bg) {
    const QString trimmed = bg.trimmed().toLower();
    if (trimmed == QStringLiteral("transparent")) {
        return QStringLiteral("transparent");
    }
    if (trimmed.size() == 7 && trimmed[0] == QLatin1Char('#')) {
        bool validHex = true;
        for (int i = 1; i < 7; ++i) {
            const ushort ch = trimmed[i].unicode();
            const bool isHex = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
            if (!isHex) {
                validHex = false;
                break;
            }
        }
        if (validHex) return trimmed;
    }
    return QStringLiteral("#000000");
}

QString defaultProjectsRoot() {
    const QByteArray envLocal = qgetenv("LOCALAPPDATA");
    if (!envLocal.isEmpty()) {
        return QDir::cleanPath(QString::fromLocal8Bit(envLocal) + QStringLiteral("/Cernia/Projects"));
    }
    const QString fallback = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return QDir::cleanPath(fallback + QStringLiteral("/Projects"));
}

QString registryFilePath() {
    const QByteArray envLocal = qgetenv("LOCALAPPDATA");
    if (!envLocal.isEmpty()) {
        return QDir::cleanPath(QString::fromLocal8Bit(envLocal) + QStringLiteral("/Cernia/recent_projects.json"));
    }
    const QString fallback = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return QDir::cleanPath(fallback + QStringLiteral("/recent_projects.json"));
}

QString sanitizeSafeName(const QString& name) {
    QString out;
    out.reserve(name.size());
    for (QChar ch : name) {
        const ushort u = ch.unicode();
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '-' || u == '_') {
            out.append(ch);
        } else if (ch.isSpace()) {
            if (!out.isEmpty() && out.back() != QLatin1Char('_')) out.append(QLatin1Char('_'));
        }
    }
    while (out.endsWith(QLatin1Char('_'))) out.chop(1);
    return out.isEmpty() ? QStringLiteral("cernia_project") : out.left(48);
}

bool isNewerReleaseTag(const QString& currentTag, const QString& candidateTag) {
    struct ParsedSemver {
        int major = 0;
        int minor = 0;
        int patch = 0;
        bool isPrerelease = false;
        int preNum = 0;
        bool valid = false;
    };
    auto parse = [](const QString& raw) -> ParsedSemver {
        ParsedSemver v;
        QString s = raw.trimmed();
        if (s.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) s = s.mid(1);
        const int dash = s.indexOf(QLatin1Char('-'));
        QString core = dash >= 0 ? s.left(dash) : s;
        QString pre = dash >= 0 ? s.mid(dash + 1).toLower() : QString();
        const QStringList parts = core.split(QLatin1Char('.'));
        if (parts.isEmpty()) return v;
        bool ok0 = false;
        v.major = parts[0].toInt(&ok0);
        if (!ok0) return v;
        v.minor = parts.size() >= 2 ? parts[1].toInt() : 0;
        v.patch = parts.size() >= 3 ? parts[2].toInt() : 0;
        v.isPrerelease = !pre.isEmpty();
        if (v.isPrerelease) {
            int baseRank = 0;
            if (pre.startsWith(QStringLiteral("rc"))) baseRank = 100;
            else if (pre.startsWith(QStringLiteral("beta"))) baseRank = 50;
            else if (pre.startsWith(QStringLiteral("alpha"))) baseRank = 10;
            int tail = 1;
            const int dot = pre.lastIndexOf(QLatin1Char('.'));
            if (dot >= 0) {
                bool okTail = false;
                const int parsedTail = pre.mid(dot + 1).toInt(&okTail);
                if (okTail) tail = parsedTail;
            }
            v.preNum = baseRank * 1000 + tail;
        }
        v.valid = true;
        return v;
    };

    const ParsedSemver cur = parse(currentTag);
    const ParsedSemver cand = parse(candidateTag);
    if (!cur.valid || !cand.valid) return false;
    if (cand.major != cur.major) return cand.major > cur.major;
    if (cand.minor != cur.minor) return cand.minor > cur.minor;
    if (cand.patch != cur.patch) return cand.patch > cur.patch;
    if (cand.isPrerelease != cur.isPrerelease) return !cand.isPrerelease;
    if (cand.isPrerelease) return cand.preNum > cur.preNum;
    return false;
}

QString autosaveFilePathFor(const QString& projectFilePath) {
    const QString clean = QDir::cleanPath(projectFilePath.trimmed());
    if (clean.isEmpty()) return {};
    if (clean.endsWith(QStringLiteral(".autosave.cernia"), Qt::CaseInsensitive)) {
        return clean;
    }
    if (clean.endsWith(QStringLiteral(".cernia"), Qt::CaseInsensitive)) {
        return clean.left(clean.size() - 7) + QStringLiteral(".autosave.cernia");
    }
    return clean + QStringLiteral(".autosave.cernia");
}

bool hasNewerAutosave(const QString& projectFilePath) {
    const QString backupPath = autosaveFilePathFor(projectFilePath);
    if (backupPath.isEmpty() || backupPath.compare(QDir::cleanPath(projectFilePath), Qt::CaseInsensitive) == 0) {
        return false;
    }
    const QFileInfo backupInfo(backupPath);
    if (!backupInfo.exists() || !backupInfo.isFile() || backupInfo.size() <= 0) {
        return false;
    }
    const QFileInfo mainInfo(projectFilePath);
    if (!mainInfo.exists()) return true;
    return backupInfo.lastModified() > mainInfo.lastModified();
}

bool saveProjectDocument(const ProjectDocument& doc, const QString& filePath, QString& errorOut) {
    if (filePath.trimmed().isEmpty()) {
        errorOut = QStringLiteral("Project file path is empty");
        return false;
    }
    const QByteArray payload = QJsonDocument(serializeDocument(doc)).toJson(QJsonDocument::Indented);
    return writeBytesAtomic(filePath, payload, errorOut);
}

bool loadProjectDocument(const QString& filePath, ProjectDocument& outDoc, QString& errorOut) {
    QFile file(filePath);
    if (!file.exists()) {
        errorOut = QStringLiteral("Project file does not exist");
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        errorOut = QStringLiteral("Unable to open project file: %1").arg(file.errorString());
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    return deserializeDocument(bytes, QFileInfo(filePath).absolutePath(), outDoc, errorOut);
}

ProjectStore::ProjectStore(QString rootDir, QString registryPath)
    : rootDir_(rootDir.isEmpty() ? defaultProjectsRoot() : QDir::cleanPath(rootDir))
    , registryPath_(registryPath.isEmpty() ? registryFilePath() : QDir::cleanPath(std::move(registryPath))) {
    const bool useRegistryDefaultRoot = rootDir.isEmpty();
    loadRegistry();
    if (!useRegistryDefaultRoot) {
        rootDir_ = QDir::cleanPath(rootDir);
    }
    QDir().mkpath(rootDir_);
}

void ProjectStore::loadRegistry() {
    recentEntries_.clear();
    QFile f(registryPath_);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject root = doc.object();

    const QString savedDefault = root.value(QStringLiteral("defaultProjectsRoot")).toString();
    if (!savedDefault.trimmed().isEmpty() && QFileInfo(savedDefault).isAbsolute()) {
        rootDir_ = QDir::cleanPath(savedDefault);
    }

    const QJsonArray arr = root.value(QStringLiteral("entries")).toArray();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject o = val.toObject();
        RecentProjectEntry e;
        e.id = o.value(QStringLiteral("id")).toString();
        e.projectFilePath = QDir::cleanPath(o.value(QStringLiteral("projectFilePath")).toString());
        e.lastOpenedAt = o.value(QStringLiteral("lastOpenedAt")).toString();
        if (!e.projectFilePath.isEmpty()) {
            recentEntries_.push_back(std::move(e));
        }
    }
}

void ProjectStore::saveRegistry() const {
    QJsonObject root;
    root.insert(QStringLiteral("defaultProjectsRoot"), rootDir_);
    QJsonArray arr;
    for (const auto& e : recentEntries_) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), e.id);
        o.insert(QStringLiteral("projectFilePath"), e.projectFilePath);
        o.insert(QStringLiteral("lastOpenedAt"), e.lastOpenedAt);
        arr.append(o);
    }
    root.insert(QStringLiteral("entries"), arr);
    QString err;
    writeBytesAtomic(registryPath_, QJsonDocument(root).toJson(QJsonDocument::Indented), err);
}

void ProjectStore::setDefaultSaveDir(const QString& dirPath) {
    if (dirPath.trimmed().isEmpty()) return;
    const QString clean = QDir::cleanPath(dirPath);
    if (!QDir().mkpath(clean)) return;
    rootDir_ = clean;
    saveRegistry();
}

void ProjectStore::registerProjectFile(const QString& id, const QString& projectFilePath) {
    if (projectFilePath.trimmed().isEmpty()) return;
    const QString clean = QDir::cleanPath(projectFilePath);
    const QString key = canonicalCompareKey(clean);
    const QString now = nowIsoUtc();

    for (auto& e : recentEntries_) {
        if (canonicalCompareKey(e.projectFilePath) == key) {
            e.id = id.isEmpty() ? e.id : id;
            e.projectFilePath = clean;
            e.lastOpenedAt = now;
            saveRegistry();
            return;
        }
    }
    recentEntries_.push_back(RecentProjectEntry{id, clean, now});
    saveRegistry();
}

void ProjectStore::removeRecentEntry(const QString& projectIdOrPath) {
    if (projectIdOrPath.isEmpty()) return;
    const QString pathKey = canonicalCompareKey(projectIdOrPath);
    const size_t before = recentEntries_.size();
    recentEntries_.erase(
        std::remove_if(recentEntries_.begin(), recentEntries_.end(), [&](const RecentProjectEntry& e) {
            return e.id == projectIdOrPath || canonicalCompareKey(e.projectFilePath) == pathKey;
        }),
        recentEntries_.end());
    if (recentEntries_.size() != before) {
        saveRegistry();
    }
}

bool ProjectStore::isValidProjectId(const QString& projectId) const {
    if (projectId.isEmpty() || projectId == QStringLiteral(".") || projectId == QStringLiteral("..")) {
        return false;
    }
    if (projectId.contains(QLatin1Char('/')) || projectId.contains(QLatin1Char('\\')) || projectId.contains(QLatin1Char(':'))) {
        return false;
    }
    if (projectId.contains(QStringLiteral(".."))) {
        return false;
    }
    return true;
}

QString ProjectStore::projectDirForId(const QString& projectId) const {
    QString fp;
    if (findProjectFilePath(projectId, fp)) {
        return QFileInfo(fp).absolutePath();
    }
    if (!isValidProjectId(projectId)) return {};
    return QDir::cleanPath(rootDir_ + QLatin1Char('/') + projectId);
}

QString ProjectStore::projectFilePathForId(const QString& projectId) const {
    if (!isValidProjectId(projectId)) return {};
    return QDir::cleanPath(rootDir_ + QLatin1Char('/') + projectId + QStringLiteral("/project.cernia"));
}

QString ProjectStore::posterFilePathForId(const QString& projectId) const {
    const QString dir = projectDirForId(projectId);
    if (dir.isEmpty()) return {};
    return QDir::cleanPath(dir + QStringLiteral("/poster.jpg"));
}

bool ProjectStore::isPathStrictlyInsideRoot(const QString& dirPath) const {
    if (dirPath.isEmpty()) return false;
    const QFileInfo dirInfo(dirPath);
    if (!dirInfo.exists() || dirInfo.isSymLink()) return false;
    const QString canonRoot = QFileInfo(rootDir_).canonicalFilePath();
    const QString canonDir = dirInfo.canonicalFilePath();
    if (canonRoot.isEmpty() || canonDir.isEmpty()) return false;
    if (canonDir.compare(canonRoot, Qt::CaseInsensitive) == 0) return false;
    const QString prefix = canonRoot.endsWith(QLatin1Char('/')) ? canonRoot : (canonRoot + QLatin1Char('/'));
    return canonDir.startsWith(prefix, Qt::CaseInsensitive);
}

bool ProjectStore::isSafeToDeleteProjectDir(const QString& dirPath) const {
    if (dirPath.isEmpty()) return false;
    const QFileInfo info(dirPath);
    if (!info.exists() || !info.isDir() || info.isSymLink()) return false;
    const QString canonDir = info.canonicalFilePath();
    if (canonDir.isEmpty()) return false;

    const QDir d(canonDir);
    if (d.isRoot()) return false;

    const QStringList protectedDirs = {
        QFileInfo(rootDir_).canonicalFilePath(),
        QFileInfo(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).canonicalFilePath(),
        QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).canonicalFilePath(),
        QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).canonicalFilePath(),
        QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).canonicalFilePath(),
    };
    for (const QString& p : protectedDirs) {
        if (!p.isEmpty() && canonDir.compare(p, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    return true;
}

bool ProjectStore::findProjectFilePath(const QString& projectId, QString& outFilePath) const {
    if (projectId.isEmpty()) return false;
    for (const auto& e : recentEntries_) {
        if (e.id == projectId && QFileInfo::exists(e.projectFilePath)) {
            outFilePath = e.projectFilePath;
            return true;
        }
    }
    if (isValidProjectId(projectId)) {
        const QString direct = projectFilePathForId(projectId);
        if (QFileInfo::exists(direct)) {
            outFilePath = direct;
            return true;
        }
        const QDir root(rootDir_);
        const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& info : dirs) {
            const QString fp = QDir::cleanPath(info.absoluteFilePath() + QStringLiteral("/project.cernia"));
            if (!QFileInfo::exists(fp)) continue;
            ProjectDocument doc;
            QString err;
            if (loadProjectDocument(fp, doc, err) && doc.id == projectId) {
                outFilePath = fp;
                return true;
            }
        }
    }
    return false;
}

std::vector<ProjectSummary> ProjectStore::listProjects() const {
    std::vector<ProjectSummary> out;
    std::unordered_set<std::string> seenCanon;

    auto tryAdd = [&](const QString& filePath) {
        if (!QFileInfo::exists(filePath)) return;
        const std::string key = canonicalCompareKey(filePath).toStdString();
        if (seenCanon.count(key) > 0) return;

        ProjectDocument doc;
        QString err;
        if (!loadProjectDocument(filePath, doc, err)) return;
        seenCanon.insert(key);
        out.push_back(summaryFromDoc(doc, filePath));
    };

    QDir root(rootDir_);
    if (root.exists()) {
        const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& info : dirs) {
            tryAdd(QDir::cleanPath(info.absoluteFilePath() + QStringLiteral("/project.cernia")));
        }
    }

    for (const auto& e : recentEntries_) {
        tryAdd(e.projectFilePath);
    }

    std::sort(out.begin(), out.end(), [](const ProjectSummary& a, const ProjectSummary& b) {
        return a.updatedAt > b.updatedAt;
    });
    return out;
}

bool ProjectStore::createProject(
    const QString& name,
    int width,
    int height,
    double fps,
    const QString& background,
    const QString& saveDir,
    ProjectDocument& outDoc,
    QString& outPath,
    QString& errorOut) {
    const QString targetRoot = saveDir.trimmed().isEmpty() ? rootDir_ : QDir::cleanPath(saveDir.trimmed());
    if (!QDir().mkpath(targetRoot)) {
        errorOut = QStringLiteral("Failed to create save directory");
        return false;
    }

    ProjectDocument doc;
    doc.schemaVersion = kSchemaVersion;
    doc.id = generateProjectId();
    doc.name = name.trimmed().isEmpty() ? QStringLiteral("Untitled Project") : name.trimmed();
    doc.createdAt = nowIsoUtc();
    doc.updatedAt = doc.createdAt;
    doc.posterFile = QStringLiteral("poster.jpg");
    doc.sequenceWidth = std::max(128, std::min(7680, (width / 2) * 2));
    doc.sequenceHeight = std::max(128, std::min(4320, (height / 2) * 2));
    doc.sequenceFps = normalizeSequenceFps(fps);
    doc.sequenceBackground = normalizeSequenceBackground(background);
    doc.tracks = { TrackState{}, TrackState{} };

    const QString folderName = QStringLiteral("cernia_") + doc.id.right(8);
    const QString filePath = QDir::cleanPath(targetRoot + QLatin1Char('/') + folderName + QStringLiteral("/project.cernia"));
    if (!saveProjectDocument(doc, filePath, errorOut)) {
        return false;
    }

    registerProjectFile(doc.id, filePath);
    outDoc = std::move(doc);
    outPath = filePath;
    return true;
}

bool ProjectStore::createProject(
    const QString& name,
    int width,
    int height,
    double fps,
    ProjectDocument& outDoc,
    QString& outPath,
    QString& errorOut) {
    return createProject(name, width, height, fps, QStringLiteral("#000000"), rootDir_, outDoc, outPath, errorOut);
}

bool ProjectStore::renameProject(const QString& projectId, const QString& newName, QString& errorOut) {
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty()) {
        errorOut = QStringLiteral("Project name cannot be empty");
        return false;
    }
    QString filePath;
    if (!findProjectFilePath(projectId, filePath)) {
        errorOut = QStringLiteral("Project not found");
        return false;
    }
    ProjectDocument doc;
    if (!loadProjectDocument(filePath, doc, errorOut)) {
        return false;
    }
    doc.name = trimmed;
    doc.updatedAt = nowIsoUtc();
    return saveProjectDocument(doc, filePath, errorOut);
}

bool ProjectStore::duplicateProject(const QString& projectId, ProjectSummary& outSummary, QString& errorOut) {
    QString srcFile;
    if (!findProjectFilePath(projectId, srcFile)) {
        errorOut = QStringLiteral("Project not found");
        return false;
    }
    ProjectDocument doc;
    if (!loadProjectDocument(srcFile, doc, errorOut)) {
        return false;
    }

    const QString srcPoster = resolvePosterPath(srcFile, doc.posterFile);
    doc.id = generateProjectId();
    doc.name = doc.name + QStringLiteral(" (Copy)");
    doc.createdAt = nowIsoUtc();
    doc.updatedAt = doc.createdAt;

    const QString folderName = QStringLiteral("cernia_") + generateShortId();
    QDir srcParent = QFileInfo(srcFile).dir();
    srcParent.cdUp();
    QString dstFile = QDir::cleanPath(srcParent.absolutePath() + QLatin1Char('/') + folderName + QStringLiteral("/project.cernia"));
    if (!saveProjectDocument(doc, dstFile, errorOut)) {
        dstFile = QDir::cleanPath(rootDir_ + QLatin1Char('/') + folderName + QStringLiteral("/project.cernia"));
        if (!saveProjectDocument(doc, dstFile, errorOut)) {
            return false;
        }
    }

    if (!srcPoster.isEmpty()) {
        const QString dstPoster = QDir(QFileInfo(dstFile).absolutePath()).filePath(doc.posterFile);
        QFile::copy(srcPoster, dstPoster);
    }

    registerProjectFile(doc.id, dstFile);
    outSummary = summaryFromDoc(doc, dstFile);
    return true;
}

bool ProjectStore::deleteProject(const QString& projectId, QString& errorOut) {
    return deleteProject(projectId, true, errorOut);
}

bool ProjectStore::deleteProject(const QString& projectId, bool deleteFiles, QString& errorOut) {
    if (!deleteFiles) {
        removeRecentEntry(projectId);
        return true;
    }

    QString filePath;
    if (!findProjectFilePath(projectId, filePath)) {
        if (!isValidProjectId(projectId)) {
            errorOut = QStringLiteral("Refused to delete invalid project id");
            return false;
        }
        errorOut = QStringLiteral("Project not found");
        return false;
    }

    const QString dirPath = QFileInfo(filePath).absolutePath();
    if (!isSafeToDeleteProjectDir(dirPath)) {
        errorOut = QStringLiteral("Refused to delete protected or symlinked directory");
        return false;
    }

    QFile::remove(filePath);
    QFile::remove(autosaveFilePathFor(filePath));
    QFile::remove(QDir(dirPath).filePath(QStringLiteral("poster.jpg")));
    QFile::remove(QDir(dirPath).filePath(QStringLiteral("poster.png")));
    QDir parent = QFileInfo(dirPath).dir();
    parent.rmdir(QFileInfo(dirPath).fileName());

    removeRecentEntry(projectId);
    removeRecentEntry(filePath);
    return true;
}

bool ProjectStore::exportProjectPackage(
    const QString& sourceProjectFilePath,
    const QString& targetDir,
    bool portableBundle,
    QString& outExportPath,
    QString& errorOut,
    const QStringList& extraFontPaths) {
    ProjectDocument doc;
    if (!loadProjectDocument(sourceProjectFilePath, doc, errorOut)) {
        return false;
    }

    const QString safeName = sanitizeSafeName(doc.name);
    const QString srcPoster = resolvePosterPath(sourceProjectFilePath, doc.posterFile);

    if (!portableBundle) {
        const QString outFile = QDir::cleanPath(targetDir + QLatin1Char('/') + safeName + QStringLiteral(".cernia"));
        if (!saveProjectDocument(doc, outFile, errorOut)) {
            return false;
        }
        if (!srcPoster.isEmpty()) {
            const QString dstPoster = QDir(targetDir).filePath(doc.posterFile);
            if (canonicalCompareKey(srcPoster) != canonicalCompareKey(dstPoster)) {
                QFile::remove(dstPoster);
                QFile::copy(srcPoster, dstPoster);
            }
        }
        outExportPath = outFile;
        return true;
    }

    const QString bundleDir = QDir::cleanPath(targetDir + QLatin1Char('/') + safeName + QStringLiteral("_bundle"));
    const QString mediaDir = QDir::cleanPath(bundleDir + QStringLiteral("/media"));
    if (!QDir().mkpath(mediaDir)) {
        errorOut = QStringLiteral("Failed to create export bundle directory");
        return false;
    }

    std::unordered_map<std::string, QString> pathToRel;
    std::unordered_set<std::string> usedNames;
    int prefixCounter = 1;

    auto mapAndCopy = [&](const QString& absPath) -> QString {
        if (absPath.isEmpty() || !QFileInfo::exists(absPath)) return absPath;
        const std::string srcKey = canonicalCompareKey(absPath).toStdString();
        auto found = pathToRel.find(srcKey);
        if (found != pathToRel.end()) return found->second;

        const QString baseName = QFileInfo(absPath).fileName();
        QString targetName = baseName;
        while (usedNames.count(targetName.toLower().toStdString()) > 0) {
            targetName = QStringLiteral("%1_%2").arg(prefixCounter++, 2, 10, QLatin1Char('0')).arg(baseName);
        }
        usedNames.insert(targetName.toLower().toStdString());

        const QString dstPath = QDir(mediaDir).filePath(targetName);
        if (canonicalCompareKey(absPath) != canonicalCompareKey(dstPath)) {
            QFile::remove(dstPath);
            if (!QFile::copy(absPath, dstPath)) {
                return absPath;
            }
        }
        const QString rel = QStringLiteral("media/") + targetName;
        pathToRel.emplace(srcKey, rel);
        return rel;
    };

    for (auto& m : doc.mediaBin) {
        m.sourcePath = mapAndCopy(m.sourcePath);
    }
    for (auto& c : doc.clips) {
        if (c.isText || c.isShape || c.sourcePath.isEmpty()) continue;
        c.sourcePath = mapAndCopy(c.sourcePath);
    }

    QStringList fontCandidates = doc.bundledFonts;
    for (const QString& fp : extraFontPaths) {
        if (!fp.trimmed().isEmpty() && !fontCandidates.contains(fp)) fontCandidates.push_back(fp);
    }
    doc.bundledFonts.clear();
    if (!fontCandidates.isEmpty()) {
        const QString fontsDir = QDir::cleanPath(bundleDir + QStringLiteral("/fonts"));
        std::unordered_set<std::string> usedFontNames;
        int fontPrefix = 1;
        for (const QString& srcFont : fontCandidates) {
            if (!QFileInfo::exists(srcFont)) continue;
            if (!QDir().mkpath(fontsDir)) break;
            const QString baseName = QFileInfo(srcFont).fileName();
            QString targetName = baseName;
            while (usedFontNames.count(targetName.toLower().toStdString()) > 0) {
                targetName = QStringLiteral("%1_%2").arg(fontPrefix++, 2, 10, QLatin1Char('0')).arg(baseName);
            }
            usedFontNames.insert(targetName.toLower().toStdString());
            const QString dstFont = QDir(fontsDir).filePath(targetName);
            if (canonicalCompareKey(srcFont) != canonicalCompareKey(dstFont)) {
                QFile::remove(dstFont);
                if (!QFile::copy(srcFont, dstFont)) continue;
            }
            doc.bundledFonts.push_back(QStringLiteral("fonts/") + targetName);
        }
    }

    if (!srcPoster.isEmpty()) {
        const QString dstPoster = QDir(bundleDir).filePath(doc.posterFile);
        QFile::remove(dstPoster);
        QFile::copy(srcPoster, dstPoster);
    }

    const QString outFile = QDir::cleanPath(bundleDir + QStringLiteral("/project.cernia"));
    if (!saveProjectDocument(doc, outFile, errorOut)) {
        return false;
    }
    outExportPath = bundleDir;
    return true;
}

}

#include "app/AppController.h"

#include <QFileInfo>
#include <QFontDatabase>
#include <QImage>
#include <QSettings>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace {

bool isStaticImagePath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("png") || suffix == QStringLiteral("jpg") ||
           suffix == QStringLiteral("jpeg") || suffix == QStringLiteral("webp") ||
           suffix == QStringLiteral("bmp");
}

}

std::optional<TimelineClip> AppController::evaluatedSelectedClip() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip) return std::nullopt;
    return evaluateClipAt(*clip, timelineModel_.positionMs());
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

bool AppController::selectedClipFontItalic() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isText && clip->fontItalic;
}

double AppController::selectedClipLetterSpacing() const {
    const auto clip = evaluatedSelectedClip();
    return clip && clip->isText ? clip->letterSpacing : 0.0;
}

double AppController::selectedClipLineHeight() const {
    const auto clip = evaluatedSelectedClip();
    return clip && clip->isText ? clip->lineHeight : 1.18;
}

QStringList AppController::availableFonts() const {
    QStringList list = QFontDatabase::families();
    list.removeDuplicates();
    list.sort(Qt::CaseInsensitive);
    if (list.isEmpty()) {
        list = { QStringLiteral("Segoe UI"), QStringLiteral("Arial"), QStringLiteral("Impact"),
                 QStringLiteral("Georgia"), QStringLiteral("Consolas"), QStringLiteral("Tahoma"), QStringLiteral("Verdana") };
    }
    return list;
}

bool AppController::setSelectedClipTypography(bool fontItalic, double letterSpacing, double lineHeight, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool ok = timelineModel_.updateClipTypography(id, fontItalic, letterSpacing, lineHeight, recordUndo);
    throttleVectorRefresh_ = false;
    return ok;
}

QString AppController::importCustomFont(const QUrl& fileUrl) {
    if (!fileUrl.isLocalFile()) return {};
    const QString localPath = fileUrl.toLocalFile();
    if (!QFileInfo::exists(localPath)) return {};
    const int fontId = QFontDatabase::addApplicationFont(localPath);
    if (fontId < 0) return {};
    const QStringList loaded = QFontDatabase::applicationFontFamilies(fontId);
    if (loaded.isEmpty()) return {};
    const QString family = loaded.front();

    QSettings settings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    QStringList paths = settings.value(QStringLiteral("customFonts/paths")).toStringList();
    if (!paths.contains(localPath, Qt::CaseInsensitive)) {
        paths.append(localPath);
        settings.setValue(QStringLiteral("customFonts/paths"), paths);
        settings.sync();
    }
    emit availableFontsChanged();

    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (clip && clip->isText) {
        setSelectedClipText(
            clip->textContent, family, clip->fontSize, clip->fontBold,
            clip->textColor, clip->outlineColor, clip->outlineWidth,
            clip->bgColor, clip->textAlign, true);
    }
    return family;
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

int AppController::selectedClipPolygonSides() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->polygonSides : 6;
}

QString AppController::selectedClipVectorPathData() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->vectorPathData : QString();
}

bool AppController::selectedClipVectorClosed() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->vectorClosed : true;
}

double AppController::selectedClipTrimStart() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->trimStart : 0.0;
}

double AppController::selectedClipTrimEnd() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->trimEnd : 1.0;
}

double AppController::selectedClipTrimOffset() const {
    const auto clip = evaluatedSelectedClip();
    return clip ? clip->trimOffset : 0.0;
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

QString AppController::selectedClipStrokeCap() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && !clip->isAudio ? clip->strokeCap : QStringLiteral("square");
}

QString AppController::selectedClipStrokeJoin() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && !clip->isAudio ? clip->strokeJoin : QStringLiteral("miter");
}

QString AppController::selectedClipStrokeStartMarker() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && !clip->isAudio ? clip->strokeStartMarker : QStringLiteral("none");
}

QString AppController::selectedClipStrokeEndMarker() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && !clip->isAudio ? clip->strokeEndMarker : QStringLiteral("none");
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

bool AppController::selectedClipIsNull() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isNull;
}

bool AppController::selectedClipIsCamera() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip && clip->isCamera;
}

int AppController::selectedClipParentId() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->parentClipId : -1;
}

QString AppController::selectedClipMaskMode() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->maskMode : QStringLiteral("none");
}

int AppController::selectedClipGroupId() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    return clip ? clip->groupId : 0;
}

QVariantList AppController::parentCandidateLayers() const {
    QVariantList out;
    const int selectedId = timelineModel_.selectedClipId();
    if (selectedId < 0) return out;
    for (const auto& c : timelineModel_.allClips()) {
        if (c.isAudio || c.id == selectedId) continue;
        bool isDescendant = false;
        int cursor = c.parentClipId;
        int depth = 0;
        while (cursor >= 0 && depth < 8) {
            if (cursor == selectedId) {
                isDescendant = true;
                break;
            }
            const TimelineClip* up = timelineModel_.clipById(cursor);
            if (!up) break;
            cursor = up->parentClipId;
            ++depth;
        }
        if (isDescendant) continue;
        QVariantMap item;
        item.insert(QStringLiteral("id"), c.id);
        item.insert(QStringLiteral("name"), c.fileName);
        out.push_back(item);
    }
    return out;
}

QVariantList AppController::rigLayers() const {
    QVariantList out;
    const int selectedId = timelineModel_.selectedClipId();
    for (const auto& c : timelineModel_.allClips()) {
        if (!c.isNull && !c.isCamera) continue;
        QVariantMap item;
        item.insert(QStringLiteral("id"), c.id);
        item.insert(QStringLiteral("name"), c.fileName);
        item.insert(QStringLiteral("kind"), c.isCamera ? QStringLiteral("camera") : QStringLiteral("null"));
        item.insert(QStringLiteral("startText"), formatSmpteTimecode(c.startMs, sequenceFps_));
        item.insert(QStringLiteral("durationText"), formatSmpteTimecode(c.durationMs, sequenceFps_));
        item.insert(QStringLiteral("visible"), c.layerVisible);
        item.insert(QStringLiteral("locked"), c.layerLocked);
        item.insert(QStringLiteral("selected"), c.id == selectedId);
        out.push_back(item);
    }
    return out;
}

bool AppController::setSelectedLayerParent(int parentClipId) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.setLayerParent(id, parentClipId);
}

bool AppController::setSelectedLayerMaskMode(const QString& maskMode) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    return timelineModel_.setLayerMaskMode(id, maskMode);
}

int AppController::groupSelectedLayers(bool asMaskGroup) {
    return timelineModel_.groupSelectedClips(asMaskGroup);
}

bool AppController::ungroupSelectedLayers() {
    return timelineModel_.ungroupSelectedClips();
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
        item.insert(QStringLiteral("previewUrl"), QStringLiteral("image://fxpreview/%1").arg(meta.type));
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
        item.insert(QStringLiteral("param3"), effect.param3);
        item.insert(QStringLiteral("param4"), effect.param4);
        item.insert(QStringLiteral("colorParam"), effect.colorParam);
        item.insert(QStringLiteral("p1Key"), QStringLiteral("fx:%1:p1").arg(effect.id));
        item.insert(QStringLiteral("p2Key"), QStringLiteral("fx:%1:p2").arg(effect.id));
        item.insert(QStringLiteral("p3Key"), QStringLiteral("fx:%1:p3").arg(effect.id));
        item.insert(QStringLiteral("p4Key"), QStringLiteral("fx:%1:p4").arg(effect.id));
        item.insert(QStringLiteral("colorKey"), QStringLiteral("fx:%1:color").arg(effect.id));
        const cernia::media::EffectMeta* meta = cernia::media::findEffectMeta(effect.type);
        const cernia::media::EffectParamMeta p1 = meta ? meta->param1 : cernia::media::EffectParamMeta{};
        const bool hasP2 = meta ? meta->hasParam2 : false;
        const cernia::media::EffectParamMeta p2 = meta ? meta->param2 : cernia::media::EffectParamMeta{};
        const bool hasP3 = meta ? meta->hasParam3 : false;
        const cernia::media::EffectParamMeta p3 = meta ? meta->param3 : cernia::media::EffectParamMeta{};
        const bool hasP4 = meta ? meta->hasParam4 : false;
        const cernia::media::EffectParamMeta p4 = meta ? meta->param4 : cernia::media::EffectParamMeta{};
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
        item.insert(QStringLiteral("hasP3"), hasP3);
        item.insert(QStringLiteral("p3Label"), p3.label);
        item.insert(QStringLiteral("p3Min"), p3.minVal);
        item.insert(QStringLiteral("p3Max"), p3.maxVal);
        item.insert(QStringLiteral("p3Default"), p3.defaultVal);
        item.insert(QStringLiteral("p3Step"), p3.stepSize);
        item.insert(QStringLiteral("p3Mult"), p3.displayMultiplier);
        item.insert(QStringLiteral("p3Decimals"), p3.decimals);
        item.insert(QStringLiteral("p3Suffix"), p3.suffix);
        item.insert(QStringLiteral("p3Centered"), p3.centeredZero);
        item.insert(QStringLiteral("p3Toggle"), p3.isToggle);
        item.insert(QStringLiteral("hasP4"), hasP4);
        item.insert(QStringLiteral("p4Label"), p4.label);
        item.insert(QStringLiteral("p4Min"), p4.minVal);
        item.insert(QStringLiteral("p4Max"), p4.maxVal);
        item.insert(QStringLiteral("p4Default"), p4.defaultVal);
        item.insert(QStringLiteral("p4Step"), p4.stepSize);
        item.insert(QStringLiteral("p4Mult"), p4.displayMultiplier);
        item.insert(QStringLiteral("p4Decimals"), p4.decimals);
        item.insert(QStringLiteral("p4Suffix"), p4.suffix);
        item.insert(QStringLiteral("p4Centered"), p4.centeredZero);
        item.insert(QStringLiteral("p4Toggle"), p4.isToggle);
        item.insert(QStringLiteral("hasColor"), meta ? meta->hasColorParam : false);
        item.insert(QStringLiteral("colorLabel"), meta ? meta->colorLabel : QStringLiteral("Color"));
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

QVariantMap AppController::selectedClipWorldTransform() const {
    QVariantMap out;
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip) return out;
    const qint64 posMs = timelineModel_.positionMs();
    const TimelineClip eval = evaluateClipAt(*clip, posMs);
    TimelineClip world = resolveLayerWorldTransform(timelineModel_.allClips(), eval, posMs);
    const auto activeCamera = timelineModel_.activeCameraAtPosition(posMs);
    if (activeCamera) {
        applyCameraTransform(world, evaluateClipAt(*activeCamera, posMs));
    }
    out.insert(QStringLiteral("offsetX"), world.offsetX);
    out.insert(QStringLiteral("offsetY"), world.offsetY);
    out.insert(QStringLiteral("offsetZ"), world.offsetZ);
    out.insert(QStringLiteral("scale"), world.scale);
    out.insert(QStringLiteral("scaleY"), world.scaleY);
    out.insert(QStringLiteral("rotationDeg"), world.rotationDeg);
    out.insert(QStringLiteral("pivotX"), world.pivotX);
    out.insert(QStringLiteral("pivotY"), world.pivotY);
    out.insert(QStringLiteral("skewX"), world.skewX);
    out.insert(QStringLiteral("skewY"), world.skewY);
    out.insert(QStringLiteral("flipH"), world.flipH);
    out.insert(QStringLiteral("flipV"), world.flipV);
    return out;
}

QVariantList AppController::selectedClipsOverlay() {
    QVariantList out;
    if (previewMode_ != QStringLiteral("program")) return out;
    const qint64 posMs = timelineModel_.positionMs();
    const int primaryId = timelineModel_.selectedClipId();
    const auto activeCamera = timelineModel_.activeCameraAtPosition(posMs);
    const std::optional<TimelineClip> evalCam = activeCamera
        ? std::optional<TimelineClip>(evaluateClipAt(*activeCamera, posMs))
        : std::nullopt;
    const auto selectedIds = timelineModel_.selectedClipIdsVariant();
    for (const QVariant& v : selectedIds) {
        const int id = v.toInt();
        const auto* clip = timelineModel_.clipById(id);
        if (!clip || clip->missing || clip->isAudio || clip->isCamera) continue;
        if (!clip->layerVisible || !timelineModel_.isTrackVisible(clip->trackIndex)) continue;
        if (posMs < clip->startMs || posMs >= clip->startMs + clip->durationMs) continue;
        const TimelineClip eval = evaluateClipAt(*clip, posMs);
        TimelineClip world = resolveLayerWorldTransform(timelineModel_.allClips(), eval, posMs);
        if (evalCam) applyCameraTransform(world, *evalCam);
        int nativeW = 0;
        int nativeH = 0;
        if (clip->isText || clip->isShape) {
            const auto& cached = ensureVectorFrame(eval);
            nativeW = static_cast<int>(std::llround(cached.logicalW));
            nativeH = static_cast<int>(std::llround(cached.logicalH));
        }
        QVariantMap item;
        item.insert(QStringLiteral("clipId"), clip->id);
        item.insert(QStringLiteral("name"), clip->fileName);
        item.insert(QStringLiteral("isPrimary"), clip->id == primaryId);
        item.insert(QStringLiteral("isNull"), clip->isNull);
        item.insert(QStringLiteral("offsetX"), world.offsetX);
        item.insert(QStringLiteral("offsetY"), world.offsetY);
        item.insert(QStringLiteral("offsetZ"), world.offsetZ);
        item.insert(QStringLiteral("scale"), world.scale);
        item.insert(QStringLiteral("scaleY"), world.scaleY);
        item.insert(QStringLiteral("rotationDeg"), world.rotationDeg);
        item.insert(QStringLiteral("pivotX"), world.pivotX);
        item.insert(QStringLiteral("pivotY"), world.pivotY);
        item.insert(QStringLiteral("skewX"), world.skewX);
        item.insert(QStringLiteral("skewY"), world.skewY);
        item.insert(QStringLiteral("nativeW"), nativeW);
        item.insert(QStringLiteral("nativeH"), nativeH);
        item.insert(QStringLiteral("aspectRatio"), clip->aspectRatio > 0.01 ? clip->aspectRatio : sequenceAspectRatio());
        out.push_back(item);
    }
    return out;
}

QString AppController::selectedClipTypeName() const {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip) return QStringLiteral("-");
    if (clip->isAudio) return QStringLiteral("Audio");
    if (clip->isNull) return QStringLiteral("Null");
    if (clip->isCamera) return QStringLiteral("Camera");
    if (clip->isText) return QStringLiteral("Text");
    if (clip->isShape) return QStringLiteral("Shape");
    if (isStaticImagePath(clip->sourcePath)) return QStringLiteral("Image");
    return QStringLiteral("Video");
}

int AppController::selectedClipLayerNumber() const {
    const int selectedId = timelineModel_.selectedClipId();
    if (selectedId < 0) return 0;
    const QVariantList ids = timelineModel_.orderedLayerIds();
    for (int i = 0; i < ids.size(); ++i) {
        if (ids[i].toInt() == selectedId) return i + 1;
    }
    return 0;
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

bool AppController::setSelectedLayerStrokeStyleEx(
    const QString& cap,
    const QString& join,
    const QString& startMarker,
    const QString& endMarker,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerStrokeStyleEx(id, cap, join, startMarker, endMarker, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::moveSelectedLayersBy(double dx, double dy, bool recordUndo) {
    const bool changed = timelineModel_.moveSelectedLayersBy(dx, dy, recordUndo);
    if (changed) emit selectedClipOverlayChanged();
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

bool AppController::setSelectedLayerPolygonSides(int sides, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerPolygonSides(id, sides, recordUndo);
    throttleVectorRefresh_ = false;
    return changed;
}

bool AppController::setSelectedLayerVectorPath(const QString& pathData, bool closed, bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerVectorPath(id, pathData, closed, recordUndo);
    throttleVectorRefresh_ = false;
    if (changed) emit selectedClipOverlayChanged();
    return changed;
}

bool AppController::setSelectedLayerTrimPath(
    double trimStart,
    double trimEnd,
    double trimOffset,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerTrimPath(id, trimStart, trimEnd, trimOffset, recordUndo);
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

bool AppController::setSelectedLayerEffectParamsEx(
    int effectId,
    double param1,
    double param2,
    double param3,
    double param4,
    const QString& colorParam,
    bool recordUndo) {
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    throttleVectorRefresh_ = !recordUndo;
    const bool changed = timelineModel_.updateLayerEffectParamsEx(
        id, effectId, param1, param2, param3, param4, colorParam, recordUndo);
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

bool AppController::copySelectedEffects() {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip || clip->isAudio || clip->isNull || clip->isCamera) return false;
    if (clip->effects.empty()) return false;
    copiedEffects_ = clip->effects;
    copiedEffectKeyframes_.clear();
    for (const auto& effect : clip->effects) {
        const std::string prefix = "fx:" + std::to_string(effect.id) + ":";
        for (const char* suffix : { "p1", "p2" }) {
            const std::string key = prefix + suffix;
            const auto it = clip->keyframes.find(key);
            if (it != clip->keyframes.end() && !it->second.empty()) copiedEffectKeyframes_[key] = it->second;
        }
    }
    emit selectedClipInfoChanged();
    return true;
}

bool AppController::pasteEffectsToSelected() {
    if (copiedEffects_.empty()) return false;
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    const bool ok = timelineModel_.replaceLayerEffects(id, copiedEffects_, copiedEffectKeyframes_);
    if (ok) emit selectedClipInfoChanged();
    return ok;
}

bool AppController::copySelectedLayerStyle() {
    const auto* clip = timelineModel_.clipById(timelineModel_.selectedClipId());
    if (!clip || clip->isAudio || clip->isNull || clip->isCamera) return false;
    copiedLayerStyle_ = *clip;
    emit selectedClipInfoChanged();
    return true;
}

bool AppController::pasteLayerStyleToSelected() {
    if (!copiedLayerStyle_.has_value()) return false;
    const int id = timelineModel_.selectedClipId();
    if (id < 0) return false;
    const bool ok = timelineModel_.applyLayerStyleFrom(id, *copiedLayerStyle_);
    if (ok) emit selectedClipInfoChanged();
    return ok;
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

bool AppController::flipLayer(int clipId, bool horizontal) {
    return timelineModel_.flipLayer(clipId, horizontal);
}

bool AppController::fillLayerToCanvas(int clipId, bool stretch) {
    return timelineModel_.fillLayerToCanvas(clipId, sequenceWidth_, sequenceHeight_, stretch);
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

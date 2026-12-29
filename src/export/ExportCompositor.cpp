#include "export/ExportCompositor.h"

#include "media/ParallelRows.h"

#include <QColor>
#include <QPainter>
#include <QRectF>

#include <algorithm>
#include <cmath>

namespace cernia::exporter {
namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

QColor parseExportBackground(const QString& bg) {
    const QString trimmed = bg.trimmed().toLower();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("transparent")) {
        return QColor(0, 0, 0, 255);
    }
    const QColor c(trimmed);
    return c.isValid() ? QColor(c.red(), c.green(), c.blue(), 255) : QColor(0, 0, 0, 255);
}

enum class BlendOp {
    Normal,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten,
    Add,
    Difference,
};

BlendOp blendOpFor(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m == QStringLiteral("multiply")) return BlendOp::Multiply;
    if (m == QStringLiteral("screen")) return BlendOp::Screen;
    if (m == QStringLiteral("overlay")) return BlendOp::Overlay;
    if (m == QStringLiteral("darken")) return BlendOp::Darken;
    if (m == QStringLiteral("lighten")) return BlendOp::Lighten;
    if (m == QStringLiteral("add")) return BlendOp::Add;
    if (m == QStringLiteral("difference")) return BlendOp::Difference;
    return BlendOp::Normal;
}

double blendChannel(BlendOp op, double cb, double cs) {
    switch (op) {
    case BlendOp::Multiply:
        return cb * cs;
    case BlendOp::Screen:
        return cb + cs - cb * cs;
    case BlendOp::Overlay:
        return cb < 0.5 ? 2.0 * cb * cs : 1.0 - 2.0 * (1.0 - cb) * (1.0 - cs);
    case BlendOp::Darken:
        return std::min(cb, cs);
    case BlendOp::Lighten:
        return std::max(cb, cs);
    case BlendOp::Add:
        return std::min(1.0, cb + cs);
    case BlendOp::Difference:
        return std::abs(cb - cs);
    case BlendOp::Normal:
        return cs;
    }
    return cs;
}

void blendImageOver(QImage& dst, const QImage& src, BlendOp op, double opacity) {
    if (dst.isNull() || src.isNull() || dst.size() != src.size()) return;
    const double opa = std::clamp(opacity, 0.0, 1.0);
    if (opa <= 0.0) return;
    const int width = dst.width();
    const int height = dst.height();
    uchar* dstBits = dst.bits();
    const int dstBpl = dst.bytesPerLine();
    const uchar* srcBits = src.constBits();
    const int srcBpl = src.bytesPerLine();
    cernia::media::parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            const uchar* srcRow = srcBits + static_cast<size_t>(y) * srcBpl;
            for (int x = 0; x < width; ++x) {
                const uchar* sp = srcRow + x * 4;
                uchar* dp = dstRow + x * 4;
                const double a = (static_cast<double>(sp[3]) / 255.0) * opa;
                if (a <= 0.0) continue;
                for (int c = 0; c < 3; ++c) {
                    const double cb = static_cast<double>(dp[c]) / 255.0;
                    const double cs = static_cast<double>(sp[c]) / 255.0;
                    const double blended = blendChannel(op, cb, cs);
                    const double result = cb + (blended - cb) * a;
                    dp[c] = static_cast<uchar>(std::lround(std::clamp(result, 0.0, 1.0) * 255.0));
                }
            }
        }
    });
}

}

ExportCompositor::ExportCompositor(
    int outWidth,
    int outHeight,
    int sequenceWidth,
    int sequenceHeight,
    const QString& background)
    : outWidth_(makeEvenDimension(outWidth, 16, 7680))
    , outHeight_(makeEvenDimension(outHeight, 16, 4320))
    , seqWidth_(sequenceWidth > 0 ? sequenceWidth : outWidth_)
    , seqHeight_(sequenceHeight > 0 ? sequenceHeight : outHeight_)
    , bgColor_(parseExportBackground(background))
    , canvas_(outWidth_, outHeight_, QImage::Format_RGBA8888) {}

const QImage& ExportCompositor::composeFrame(const std::vector<CompositeLayer>& layers) {
    canvas_.fill(bgColor_);
    if (layers.empty()) return canvas_;

    std::vector<const CompositeLayer*> ordered;
    ordered.reserve(layers.size());
    for (const auto& l : layers) {
        if (!l.image.isNull() && l.image.width() > 0 && l.image.height() > 0) {
            ordered.push_back(&l);
        }
    }
    std::sort(ordered.begin(), ordered.end(), [](const CompositeLayer* a, const CompositeLayer* b) {
        if (a->layerOrder != b->layerOrder) return a->layerOrder < b->layerOrder;
        return a->trackIndex < b->trackIndex;
    });

    const double outW = static_cast<double>(outWidth_);
    const double outH = static_cast<double>(outHeight_);
    const double cx = outW * 0.5;
    const double cy = outH * 0.5;
    const double mapX = seqWidth_ > 0 ? (outW / static_cast<double>(seqWidth_)) : 1.0;
    const double mapY = seqHeight_ > 0 ? (outH / static_cast<double>(seqHeight_)) : 1.0;

    const auto configurePainter = [&](QPainter& painter, const CompositeLayer& layer) {
        painter.translate(
            cx + (layer.offsetX + layer.pivotX) * mapX,
            cy + (layer.offsetY + layer.pivotY) * mapY);
        if (std::abs(layer.rotationDeg) > 1e-4) {
            painter.rotate(layer.rotationDeg);
        }
        const double zScale = 1000.0 / std::clamp(1000.0 - layer.offsetZ, 80.0, 4000.0);
        const double sx = std::clamp(layer.scale, 0.05, 8.0) * zScale;
        const double sy = std::clamp(layer.scaleY, 0.05, 8.0) * zScale;
        painter.scale((layer.flipH ? -1.0 : 1.0) * sx, (layer.flipV ? -1.0 : 1.0) * sy);
        if (std::abs(layer.skewX) > 1e-4 || std::abs(layer.skewY) > 1e-4) {
            painter.shear(std::tan(layer.skewX * kDegToRad), std::tan(layer.skewY * kDegToRad));
        }
        painter.translate(-(cx + layer.pivotX * mapX), -(cy + layer.pivotY * mapY));
    };

    const auto layerRect = [&](const CompositeLayer& layer) {
        if (layer.useNativeSize) {
            return QRectF(
                cx + (layer.centerShiftX - layer.image.width() * 0.5) * mapX,
                cy + (layer.centerShiftY - layer.image.height() * 0.5) * mapY,
                layer.image.width() * mapX,
                layer.image.height() * mapY);
        }
        const double aspect = static_cast<double>(layer.image.width()) / static_cast<double>(layer.image.height());
        const double targetW = std::min(outW, outH * aspect);
        const double targetH = std::min(outH, outW / aspect);
        return QRectF((outW - targetW) * 0.5, (outH - targetH) * 0.5, targetW, targetH);
    };

    const auto drawTransformed = [&](QImage& target, const CompositeLayer& layer, double opacity) {
        QPainter painter(&target);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.setOpacity(std::clamp(opacity, 0.0, 1.0));
        configurePainter(painter, layer);
        painter.drawImage(layerRect(layer), layer.image);
    };

    std::vector<bool> consumed(ordered.size(), false);
    for (size_t i = 0; i < ordered.size(); ++i) {
        if (consumed[i]) continue;
        const CompositeLayer* layer = ordered[i];

        if (layer->groupId > 0) {
            bool hasGroupMask = false;
            for (size_t j = i; j < ordered.size(); ++j) {
                if (ordered[j]->groupId == layer->groupId &&
                    (ordered[j]->groupMask || ordered[j]->maskMode != QStringLiteral("none"))) {
                    hasGroupMask = true;
                    break;
                }
            }
            if (hasGroupMask) {
                QImage groupBuf(outWidth_, outHeight_, QImage::Format_RGBA8888_Premultiplied);
                groupBuf.fill(Qt::transparent);
                std::vector<const CompositeLayer*> groupMasks;
                for (size_t j = i; j < ordered.size(); ++j) {
                    if (ordered[j]->groupId != layer->groupId) continue;
                    consumed[j] = true;
                    const CompositeLayer* member = ordered[j];
                    if (member->groupMask || member->maskMode != QStringLiteral("none")) {
                        groupMasks.push_back(member);
                        continue;
                    }
                    const BlendOp memberOp = blendOpFor(member->blendMode);
                    if (memberOp == BlendOp::Normal) {
                        drawTransformed(groupBuf, *member, member->opacity);
                    } else {
                        QImage scratch(outWidth_, outHeight_, QImage::Format_RGBA8888);
                        scratch.fill(Qt::transparent);
                        drawTransformed(scratch, *member, 1.0);
                        QImage groupStraight = groupBuf.convertToFormat(QImage::Format_RGBA8888);
                        blendImageOver(groupStraight, scratch, memberOp, member->opacity);
                        groupBuf = groupStraight.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
                    }
                }
                for (const CompositeLayer* maskLayer : groupMasks) {
                    QImage maskBuf(outWidth_, outHeight_, QImage::Format_RGBA8888_Premultiplied);
                    maskBuf.fill(Qt::transparent);
                    drawTransformed(maskBuf, *maskLayer, maskLayer->opacity);
                    QPainter maskPainter(&groupBuf);
                    maskPainter.setCompositionMode(maskLayer->maskMode == QStringLiteral("exclude")
                        ? QPainter::CompositionMode_DestinationOut
                        : QPainter::CompositionMode_DestinationIn);
                    maskPainter.drawImage(0, 0, maskBuf);
                }
                QPainter outPainter(&canvas_);
                outPainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
                outPainter.drawImage(0, 0, groupBuf);
                continue;
            }
        }

        const bool hasMaskLayer = i + 1 < ordered.size() &&
            !consumed[i + 1] &&
            (ordered[i + 1]->maskMode == QStringLiteral("mask") || ordered[i + 1]->maskMode == QStringLiteral("exclude")) &&
            layer->maskMode == QStringLiteral("none");
        if (hasMaskLayer) {
            const CompositeLayer* maskLayer = ordered[i + 1];
            QImage layerBuf(outWidth_, outHeight_, QImage::Format_RGBA8888_Premultiplied);
            layerBuf.fill(Qt::transparent);
            drawTransformed(layerBuf, *layer, 1.0);
            QImage maskBuf(outWidth_, outHeight_, QImage::Format_RGBA8888_Premultiplied);
            maskBuf.fill(Qt::transparent);
            drawTransformed(maskBuf, *maskLayer, maskLayer->opacity);
            {
                QPainter maskPainter(&layerBuf);
                maskPainter.setCompositionMode(maskLayer->maskMode == QStringLiteral("exclude")
                    ? QPainter::CompositionMode_DestinationOut
                    : QPainter::CompositionMode_DestinationIn);
                maskPainter.drawImage(0, 0, maskBuf);
            }
            const BlendOp op = blendOpFor(layer->blendMode);
            if (op == BlendOp::Normal) {
                QPainter painter(&canvas_);
                painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
                painter.setOpacity(std::clamp(layer->opacity, 0.0, 1.0));
                painter.drawImage(0, 0, layerBuf);
            } else {
                const QImage layerStraight = layerBuf.convertToFormat(QImage::Format_RGBA8888);
                blendImageOver(canvas_, layerStraight, op, layer->opacity);
            }
            consumed[i + 1] = true;
            ++i;
            continue;
        }
        if (layer->maskMode == QStringLiteral("mask") || layer->maskMode == QStringLiteral("exclude")) {
            continue;
        }

        const QRectF rect = layerRect(*layer);
        const BlendOp op = blendOpFor(layer->blendMode);
        if (op == BlendOp::Normal) {
            QPainter painter(&canvas_);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.setOpacity(std::clamp(layer->opacity, 0.0, 1.0));
            configurePainter(painter, *layer);
            painter.drawImage(rect, layer->image);
            continue;
        }

        QImage scratch(outWidth_, outHeight_, QImage::Format_RGBA8888);
        scratch.fill(Qt::transparent);
        QPainter scratchPainter(&scratch);
        scratchPainter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        scratchPainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        configurePainter(scratchPainter, *layer);
        scratchPainter.drawImage(rect, layer->image);
        scratchPainter.end();
        blendImageOver(canvas_, scratch, op, layer->opacity);
    }

    return canvas_;
}

}

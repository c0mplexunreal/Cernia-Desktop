#include "export/ExportCompositor.h"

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

QPainter::CompositionMode blendModeFor(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m == QStringLiteral("multiply")) return QPainter::CompositionMode_Multiply;
    if (m == QStringLiteral("screen")) return QPainter::CompositionMode_Screen;
    if (m == QStringLiteral("overlay")) return QPainter::CompositionMode_Overlay;
    if (m == QStringLiteral("darken")) return QPainter::CompositionMode_Darken;
    if (m == QStringLiteral("lighten")) return QPainter::CompositionMode_Lighten;
    if (m == QStringLiteral("add")) return QPainter::CompositionMode_Plus;
    if (m == QStringLiteral("difference")) return QPainter::CompositionMode_Difference;
    return QPainter::CompositionMode_SourceOver;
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

    QPainter painter(&canvas_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const double outW = static_cast<double>(outWidth_);
    const double outH = static_cast<double>(outHeight_);
    const double cx = outW * 0.5;
    const double cy = outH * 0.5;
    const double mapX = seqWidth_ > 0 ? (outW / static_cast<double>(seqWidth_)) : 1.0;
    const double mapY = seqHeight_ > 0 ? (outH / static_cast<double>(seqHeight_)) : 1.0;

    for (const CompositeLayer* layer : ordered) {
        QRectF rect;
        if (layer->useNativeSize) {
            rect = QRectF(
                cx + (layer->centerShiftX - layer->image.width() * 0.5) * mapX,
                cy + (layer->centerShiftY - layer->image.height() * 0.5) * mapY,
                layer->image.width() * mapX,
                layer->image.height() * mapY);
        } else {
            const double aspect = static_cast<double>(layer->image.width()) / static_cast<double>(layer->image.height());
            const double targetW = std::min(outW, outH * aspect);
            const double targetH = std::min(outH, outW / aspect);
            rect = QRectF((outW - targetW) * 0.5, (outH - targetH) * 0.5, targetW, targetH);
        }

        painter.save();
        painter.setOpacity(std::clamp(layer->opacity, 0.0, 1.0));
        painter.setCompositionMode(blendModeFor(layer->blendMode));
        painter.translate(
            cx + (layer->offsetX + layer->pivotX) * mapX,
            cy + (layer->offsetY + layer->pivotY) * mapY);
        if (std::abs(layer->rotationDeg) > 1e-4) {
            painter.rotate(layer->rotationDeg);
        }
        const double zScale = 1000.0 / std::clamp(1000.0 - layer->offsetZ, 80.0, 4000.0);
        const double sx = std::clamp(layer->scale, 0.05, 8.0) * zScale;
        const double sy = std::clamp(layer->scaleY, 0.05, 8.0) * zScale;
        painter.scale((layer->flipH ? -1.0 : 1.0) * sx, (layer->flipV ? -1.0 : 1.0) * sy);
        if (std::abs(layer->skewX) > 1e-4 || std::abs(layer->skewY) > 1e-4) {
            painter.shear(std::tan(layer->skewX * kDegToRad), std::tan(layer->skewY * kDegToRad));
        }
        painter.translate(-(cx + layer->pivotX * mapX), -(cy + layer->pivotY * mapY));
        painter.drawImage(rect, layer->image);
        painter.restore();
    }

    painter.end();
    return canvas_;
}

}

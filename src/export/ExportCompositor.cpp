#include "export/ExportCompositor.h"

#include <QColor>
#include <QPainter>
#include <QRectF>

#include <algorithm>

namespace cernia::exporter {
namespace {

QColor parseExportBackground(const QString& bg) {
    const QString trimmed = bg.trimmed().toLower();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("transparent")) {
        return QColor(0, 0, 0, 255);
    }
    const QColor c(trimmed);
    return c.isValid() ? QColor(c.red(), c.green(), c.blue(), 255) : QColor(0, 0, 0, 255);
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
        const double aspect = static_cast<double>(layer->image.width()) / static_cast<double>(layer->image.height());
        const double targetW = std::min(outW, outH * aspect);
        const double targetH = std::min(outH, outW / aspect);
        const double x = (outW - targetW) * 0.5;
        const double y = (outH - targetH) * 0.5;

        painter.save();
        painter.setOpacity(std::clamp(layer->opacity, 0.0, 1.0));
        painter.translate(cx + layer->offsetX * mapX, cy + layer->offsetY * mapY);
        const double s = std::clamp(layer->scale, 0.05, 8.0);
        painter.scale(s, s);
        painter.translate(-cx, -cy);
        painter.drawImage(QRectF(x, y, targetW, targetH), layer->image);
        painter.restore();
    }

    painter.end();
    return canvas_;
}

}

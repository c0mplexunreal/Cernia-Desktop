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

QColor parseExportBackground(const QString& bg, bool preserveAlpha) {
    const QString trimmed = bg.trimmed().toLower();
    if (trimmed == QStringLiteral("transparent")) {
        return preserveAlpha ? QColor(0, 0, 0, 0) : QColor(0, 0, 0, 255);
    }
    if (trimmed.isEmpty()) {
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
    DarkerColor,
    Lighten,
    LighterColor,
    Add,
    Difference,
    SoftLight,
    HardLight,
    SoftOverlay,
    VividLight,
    LinearLight,
    PinLight,
    ColorDodge,
    ColorBurn,
    LinearBurn,
    Exclusion,
    Subtract,
    Divide,
    Hue,
    Saturation,
    Color,
    Luminosity,
};

BlendOp blendOpFor(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m == QStringLiteral("multiply")) return BlendOp::Multiply;
    if (m == QStringLiteral("screen")) return BlendOp::Screen;
    if (m == QStringLiteral("overlay")) return BlendOp::Overlay;
    if (m == QStringLiteral("darken")) return BlendOp::Darken;
    if (m == QStringLiteral("darker_color")) return BlendOp::DarkerColor;
    if (m == QStringLiteral("lighten")) return BlendOp::Lighten;
    if (m == QStringLiteral("lighter_color")) return BlendOp::LighterColor;
    if (m == QStringLiteral("add")) return BlendOp::Add;
    if (m == QStringLiteral("difference")) return BlendOp::Difference;
    if (m == QStringLiteral("soft_light")) return BlendOp::SoftLight;
    if (m == QStringLiteral("hard_light")) return BlendOp::HardLight;
    if (m == QStringLiteral("soft_overlay")) return BlendOp::SoftOverlay;
    if (m == QStringLiteral("vivid_light")) return BlendOp::VividLight;
    if (m == QStringLiteral("linear_light")) return BlendOp::LinearLight;
    if (m == QStringLiteral("pin_light")) return BlendOp::PinLight;
    if (m == QStringLiteral("color_dodge")) return BlendOp::ColorDodge;
    if (m == QStringLiteral("color_burn")) return BlendOp::ColorBurn;
    if (m == QStringLiteral("linear_burn")) return BlendOp::LinearBurn;
    if (m == QStringLiteral("exclusion")) return BlendOp::Exclusion;
    if (m == QStringLiteral("subtract")) return BlendOp::Subtract;
    if (m == QStringLiteral("divide")) return BlendOp::Divide;
    if (m == QStringLiteral("hue")) return BlendOp::Hue;
    if (m == QStringLiteral("saturation")) return BlendOp::Saturation;
    if (m == QStringLiteral("color")) return BlendOp::Color;
    if (m == QStringLiteral("luminosity")) return BlendOp::Luminosity;
    return BlendOp::Normal;
}

double lumOf(double r, double g, double b) {
    return 0.3 * r + 0.59 * g + 0.11 * b;
}

double satOf(double r, double g, double b) {
    return std::max({ r, g, b }) - std::min({ r, g, b });
}

void clipColor(double& r, double& g, double& b) {
    const double l = lumOf(r, g, b);
    const double n = std::min({ r, g, b });
    const double x = std::max({ r, g, b });
    if (n < 0.0 && l > n) {
        r = l + ((r - l) * l) / (l - n);
        g = l + ((g - l) * l) / (l - n);
        b = l + ((b - l) * l) / (l - n);
    }
    if (x > 1.0 && x > l) {
        r = l + ((r - l) * (1.0 - l)) / (x - l);
        g = l + ((g - l) * (1.0 - l)) / (x - l);
        b = l + ((b - l) * (1.0 - l)) / (x - l);
    }
}

void setLum(double& r, double& g, double& b, double l) {
    const double d = l - lumOf(r, g, b);
    r += d;
    g += d;
    b += d;
    clipColor(r, g, b);
}

void setSat(double& r, double& g, double& b, double s) {
    double* c[3] = { &r, &g, &b };
    if (*c[0] > *c[1]) std::swap(c[0], c[1]);
    if (*c[1] > *c[2]) std::swap(c[1], c[2]);
    if (*c[0] > *c[1]) std::swap(c[0], c[1]);
    if (*c[2] > *c[0]) {
        *c[1] = ((*c[1] - *c[0]) * s) / (*c[2] - *c[0]);
        *c[2] = s;
    } else {
        *c[1] = 0.0;
        *c[2] = 0.0;
    }
    *c[0] = 0.0;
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
    case BlendOp::SoftLight:
        if (cs <= 0.5) return cb - (1.0 - 2.0 * cs) * cb * (1.0 - cb);
        return cb + (2.0 * cs - 1.0) * (std::sqrt(std::max(0.0, cb)) - cb);
    case BlendOp::SoftOverlay:
        return (1.0 - 2.0 * cs) * cb * cb + 2.0 * cs * cb;
    case BlendOp::HardLight:
        return cs < 0.5 ? 2.0 * cb * cs : 1.0 - 2.0 * (1.0 - cb) * (1.0 - cs);
    case BlendOp::VividLight:
        if (cs <= 0.5) {
            if (cb >= 1.0) return 1.0;
            if (cs <= 0.0) return 0.0;
            return 1.0 - std::min(1.0, (1.0 - cb) / std::max(1e-6, 2.0 * cs));
        }
        if (cb <= 0.0) return 0.0;
        if (cs >= 1.0) return 1.0;
        return std::min(1.0, cb / std::max(1e-6, 2.0 * (1.0 - cs)));
    case BlendOp::LinearLight:
        return std::clamp(cb + 2.0 * cs - 1.0, 0.0, 1.0);
    case BlendOp::PinLight:
        return cs <= 0.5 ? std::min(cb, 2.0 * cs) : std::max(cb, 2.0 * cs - 1.0);
    case BlendOp::ColorDodge:
        if (cb <= 0.0) return 0.0;
        if (cs >= 1.0) return 1.0;
        return std::min(1.0, cb / std::max(1e-6, 1.0 - cs));
    case BlendOp::ColorBurn:
        if (cb >= 1.0) return 1.0;
        if (cs <= 0.0) return 0.0;
        return 1.0 - std::min(1.0, (1.0 - cb) / std::max(1e-6, cs));
    case BlendOp::LinearBurn:
        return std::max(0.0, cb + cs - 1.0);
    case BlendOp::Exclusion:
        return cb + cs - 2.0 * cb * cs;
    case BlendOp::Subtract:
        return std::max(0.0, cb - cs);
    case BlendOp::Divide:
        if (cs <= 1e-6) return cb <= 1e-6 ? 0.0 : 1.0;
        return std::min(1.0, cb / cs);
    default:
        return cs;
    }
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
    const bool nonSep = (op == BlendOp::Hue || op == BlendOp::Saturation ||
                         op == BlendOp::Color || op == BlendOp::Luminosity ||
                         op == BlendOp::DarkerColor || op == BlendOp::LighterColor);
    cernia::media::parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            const uchar* srcRow = srcBits + static_cast<size_t>(y) * srcBpl;
            for (int x = 0; x < width; ++x) {
                const uchar* sp = srcRow + x * 4;
                uchar* dp = dstRow + x * 4;
                const double a = (static_cast<double>(sp[3]) / 255.0) * opa;
                if (a <= 0.0) continue;
                if (nonSep) {
                    const double br = dp[0] / 255.0;
                    const double bg = dp[1] / 255.0;
                    const double bb = dp[2] / 255.0;
                    const double sr = sp[0] / 255.0;
                    const double sg = sp[1] / 255.0;
                    const double sb = sp[2] / 255.0;
                    double rr = br, rg = bg, rb = bb;
                    if (op == BlendOp::DarkerColor) {
                        const bool takeSrc = lumOf(sr, sg, sb) < lumOf(br, bg, bb);
                        rr = takeSrc ? sr : br;
                        rg = takeSrc ? sg : bg;
                        rb = takeSrc ? sb : bb;
                    } else if (op == BlendOp::LighterColor) {
                        const bool takeSrc = lumOf(sr, sg, sb) > lumOf(br, bg, bb);
                        rr = takeSrc ? sr : br;
                        rg = takeSrc ? sg : bg;
                        rb = takeSrc ? sb : bb;
                    } else if (op == BlendOp::Hue) {
                        rr = sr; rg = sg; rb = sb;
                        setSat(rr, rg, rb, satOf(br, bg, bb));
                        setLum(rr, rg, rb, lumOf(br, bg, bb));
                    } else if (op == BlendOp::Saturation) {
                        rr = br; rg = bg; rb = bb;
                        setSat(rr, rg, rb, satOf(sr, sg, sb));
                        setLum(rr, rg, rb, lumOf(br, bg, bb));
                    } else if (op == BlendOp::Color) {
                        rr = sr; rg = sg; rb = sb;
                        setLum(rr, rg, rb, lumOf(br, bg, bb));
                    } else {
                        rr = br; rg = bg; rb = bb;
                        setLum(rr, rg, rb, lumOf(sr, sg, sb));
                    }
                    dp[0] = static_cast<uchar>(std::lround(std::clamp(br + (rr - br) * a, 0.0, 1.0) * 255.0));
                    dp[1] = static_cast<uchar>(std::lround(std::clamp(bg + (rg - bg) * a, 0.0, 1.0) * 255.0));
                    dp[2] = static_cast<uchar>(std::lround(std::clamp(bb + (rb - bb) * a, 0.0, 1.0) * 255.0));
                    dp[3] = static_cast<uchar>(std::lround(std::clamp((dp[3] / 255.0) + a * (1.0 - dp[3] / 255.0), 0.0, 1.0) * 255.0));
                } else {
                    for (int c = 0; c < 3; ++c) {
                        const double cb = static_cast<double>(dp[c]) / 255.0;
                        const double cs = static_cast<double>(sp[c]) / 255.0;
                        const double blended = blendChannel(op, cb, cs);
                        const double result = cb + (blended - cb) * a;
                        dp[c] = static_cast<uchar>(std::lround(std::clamp(result, 0.0, 1.0) * 255.0));
                    }
                    dp[3] = static_cast<uchar>(std::lround(std::clamp((dp[3] / 255.0) + a * (1.0 - dp[3] / 255.0), 0.0, 1.0) * 255.0));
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
    const QString& background,
    bool preserveAlpha)
    : outWidth_(makeEvenDimension(outWidth, 16, 7680))
    , outHeight_(makeEvenDimension(outHeight, 16, 4320))
    , seqWidth_(sequenceWidth > 0 ? sequenceWidth : outWidth_)
    , seqHeight_(sequenceHeight > 0 ? sequenceHeight : outHeight_)
    , bgColor_(parseExportBackground(background, preserveAlpha))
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
        const double zScale = 1000.0 / std::clamp(1000.0 - layer.offsetZ, 1.0, 1001000.0);
        const double sx = std::clamp(layer.scale, 0.0001, 1000.0) * zScale;
        const double sy = std::clamp(layer.scaleY, 0.0001, 1000.0) * zScale;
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
        const double aspect = layer.contentAspect > 0.01
            ? layer.contentAspect
            : (static_cast<double>(layer.image.width()) / static_cast<double>(layer.image.height()));
        const double targetW = std::min(outW, outH * aspect) * std::max(0.01, layer.expandX);
        const double targetH = std::min(outH, outW / aspect) * std::max(0.01, layer.expandY);
        return QRectF((outW - targetW) * 0.5, (outH - targetH) * 0.5, targetW, targetH);
    };

    const auto drawTransformed = [&](QImage& target, const CompositeLayer& layer, double opacity) {
        QPainter painter(&target);
        painter.setRenderHint(QPainter::Antialiasing, true);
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
            painter.setRenderHint(QPainter::Antialiasing, true);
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
        scratchPainter.setRenderHint(QPainter::Antialiasing, true);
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

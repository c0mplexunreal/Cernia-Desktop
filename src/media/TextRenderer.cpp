#include "media/TextRenderer.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSize>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace cernia::media {
namespace {

constexpr qreal kPi = 3.14159265358979323846;

QPainterPath buildShapePath(const TextRenderSpec& spec, qreal cx, qreal cy) {
    const qreal w = std::clamp(spec.shapeWidth, 16.0, 4096.0);
    const qreal h = std::clamp(spec.shapeHeight, 16.0, 4096.0);
    const qreal left = cx - w * 0.5;
    const qreal top = cy - h * 0.5;
    QPainterPath path;
    if (spec.shapeType == QStringLiteral("rect")) {
        path.addRect(QRectF(left, top, w, h));
    } else if (spec.shapeType == QStringLiteral("ellipse")) {
        path.addEllipse(QPointF(cx, cy), w * 0.5, h * 0.5);
    } else if (spec.shapeType == QStringLiteral("triangle")) {
        path.moveTo(cx, top);
        path.lineTo(left + w, top + h);
        path.lineTo(left, top + h);
        path.closeSubpath();
    } else if (spec.shapeType == QStringLiteral("star")) {
        const qreal outerRx = w * 0.5;
        const qreal outerRy = h * 0.5;
        const qreal innerRx = outerRx * 0.42;
        const qreal innerRy = outerRy * 0.42;
        for (int i = 0; i < 10; ++i) {
            const qreal angle = -kPi * 0.5 + static_cast<qreal>(i) * kPi / 5.0;
            const bool inner = (i % 2) == 1;
            const QPointF p(
                cx + std::cos(angle) * (inner ? innerRx : outerRx),
                cy + std::sin(angle) * (inner ? innerRy : outerRy));
            if (i == 0) path.moveTo(p);
            else path.lineTo(p);
        }
        path.closeSubpath();
    } else {
        const qreal radius = std::clamp(spec.cornerRadius, 0.0, std::min(w, h) * 0.5);
        path.addRoundedRect(QRectF(left, top, w, h), radius, radius);
    }
    return path;
}

QImage blurAlphaMask(const QImage& mask, int radius) {
    const int w = mask.width();
    const int h = mask.height();
    if (w <= 0 || h <= 0) return {};
    std::vector<int> src(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const uchar* line = mask.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            src[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = line[x * 4 + 3];
        }
    }
    if (radius > 0) {
        const int win = radius * 2 + 1;
        std::vector<int> tmp(src.size());
        for (int y = 0; y < h; ++y) {
            const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                sum += src[row + static_cast<size_t>(std::clamp(k, 0, w - 1))];
            }
            for (int x = 0; x < w; ++x) {
                tmp[row + static_cast<size_t>(x)] = sum / win;
                sum -= src[row + static_cast<size_t>(std::clamp(x - radius, 0, w - 1))];
                sum += src[row + static_cast<size_t>(std::clamp(x + radius + 1, 0, w - 1))];
            }
        }
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                sum += tmp[static_cast<size_t>(std::clamp(k, 0, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            }
            for (int y = 0; y < h; ++y) {
                src[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = sum / win;
                sum -= tmp[static_cast<size_t>(std::clamp(y - radius, 0, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                sum += tmp[static_cast<size_t>(std::clamp(y + radius + 1, 0, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            }
        }
    }
    QImage out(w, h, QImage::Format_RGBA8888_Premultiplied);
    out.fill(Qt::transparent);
    for (int y = 0; y < h; ++y) {
        uchar* line = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            line[x * 4 + 3] = static_cast<uchar>(std::clamp(src[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)], 0, 255));
        }
    }
    return out;
}

void drawDropShadow(QPainter& painter, const QPainterPath& path, const QImage& shapeMask, const TextRenderSpec& spec) {
    if (!spec.shadowEnabled) return;
    const QColor shadowColor(spec.shadowColor);
    if (!shadowColor.isValid() || shadowColor.alpha() <= 0) return;
    QImage mask = shapeMask;
    if (mask.isNull()) {
        const QSize size(painter.device()->width(), painter.device()->height());
        if (size.isEmpty()) return;
        mask = QImage(size, QImage::Format_RGBA8888_Premultiplied);
        mask.fill(Qt::transparent);
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        mp.fillPath(path, Qt::white);
    }
    const QImage alpha = blurAlphaMask(mask, std::clamp(spec.shadowBlur, 0, 32));
    if (alpha.isNull()) return;
    QImage shadow(alpha.width(), alpha.height(), QImage::Format_RGBA8888_Premultiplied);
    shadow.fill(Qt::transparent);
    const int colorAlpha = shadowColor.alpha();
    for (int y = 0; y < alpha.height(); ++y) {
        const uchar* aLine = alpha.constScanLine(y);
        uchar* sLine = shadow.scanLine(y);
        for (int x = 0; x < alpha.width(); ++x) {
            const int a = (aLine[x * 4 + 3] * colorAlpha) / 255;
            sLine[x * 4 + 0] = static_cast<uchar>((shadowColor.red() * a) / 255);
            sLine[x * 4 + 1] = static_cast<uchar>((shadowColor.green() * a) / 255);
            sLine[x * 4 + 2] = static_cast<uchar>((shadowColor.blue() * a) / 255);
            sLine[x * 4 + 3] = static_cast<uchar>(a);
        }
    }
    painter.save();
    painter.drawImage(QPointF(spec.shadowOffsetX, spec.shadowOffsetY), shadow);
    painter.restore();
}

}

QImage renderTextLayer(const TextRenderSpec& spec) {
    const int w = std::clamp(spec.canvasWidth, 64, 7680);
    const int h = std::clamp(spec.canvasHeight, 64, 4320);
    QImage img(w, h, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);
    if (spec.textContent.trimmed().isEmpty()) return img;

    QFont font(spec.fontFamily);
    font.setPixelSize(std::clamp(spec.fontSize, 16, 240));
    font.setBold(spec.fontBold);
    font.setStyleStrategy(QFont::PreferAntialias);

    const QStringList lines = spec.textContent.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QFontMetricsF fm(font);
    const qreal lineHeight = fm.height() * 1.18;
    qreal maxLineW = 0.0;
    for (const QString& line : lines) {
        maxLineW = std::max(maxLineW, fm.horizontalAdvance(line));
    }
    const qreal totalH = lines.size() * lineHeight;
    const qreal blockLeft = w * 0.5 - maxLineW * 0.5;
    const qreal blockTop = h * 0.5 - totalH * 0.5;

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const qreal fontSize = font.pixelSize();
    const QColor bg(spec.bgColor);
    if (spec.bgColor != QStringLiteral("transparent") && bg.isValid() && bg.alpha() > 0) {
        const qreal padX = fontSize * 0.42;
        const qreal padY = fontSize * 0.24;
        const qreal radius = std::min(16.0, fontSize * 0.22);
        painter.setPen(Qt::NoPen);
        painter.setBrush(bg);
        painter.drawRoundedRect(
            QRectF(blockLeft - padX, blockTop - padY, maxLineW + padX * 2, totalH + padY * 2),
            radius,
            radius);
    }

    QPainterPath path;
    for (int i = 0; i < lines.size(); ++i) {
        const qreal advance = fm.horizontalAdvance(lines[i]);
        qreal lineX = blockLeft;
        if (spec.textAlign == 1) lineX += (maxLineW - advance) * 0.5;
        else if (spec.textAlign == 2) lineX += maxLineW - advance;
        const qreal baselineY = blockTop + i * lineHeight + fm.ascent();
        path.addText(lineX, baselineY, font, lines[i]);
    }

    if (spec.outlineWidth > 0) {
        painter.setPen(QPen(
            QColor(spec.outlineColor),
            spec.outlineWidth * 2.0,
            Qt::SolidLine,
            Qt::RoundCap,
            Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    }
    painter.fillPath(path, QColor(spec.textColor));
    return img;
}

TightLayerRender renderVectorLayerTight(const TextRenderSpec& spec) {
    if (!spec.isShape && spec.textContent.trimmed().isEmpty()) return {};

    const qreal canvasW = std::max(4, spec.canvasWidth);
    const qreal canvasH = std::max(4, spec.canvasHeight);

    QStringList lines;
    qreal lineHeight = 0.0;
    qreal maxLineW = 0.0;
    qreal totalH = 0.0;
    qreal bgPadX = 0.0;
    qreal bgPadY = 0.0;
    bool hasBg = false;
    QColor bg;
    std::unique_ptr<QFont> font;
    std::unique_ptr<QFontMetricsF> fm;
    if (!spec.isShape) {
        font = std::make_unique<QFont>(spec.fontFamily);
        font->setPixelSize(std::clamp(spec.fontSize, 16, 240));
        font->setBold(spec.fontBold);
        font->setStyleStrategy(QFont::PreferAntialias);
        fm = std::make_unique<QFontMetricsF>(*font);
        lines = spec.textContent.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        lineHeight = fm->height() * 1.18;
        for (const QString& line : lines) {
            maxLineW = std::max(maxLineW, fm->horizontalAdvance(line));
        }
        totalH = lines.size() * lineHeight;
        bg = QColor(spec.bgColor);
        hasBg = spec.bgColor != QStringLiteral("transparent") && bg.isValid() && bg.alpha() > 0;
        if (hasBg) {
            const qreal fs = font->pixelSize();
            bgPadX = fs * 0.42;
            bgPadY = fs * 0.24;
        }
    }

    const double contentW = spec.isShape
        ? std::clamp(spec.shapeWidth, 16.0, 4096.0)
        : maxLineW + bgPadX * 2.0;
    const double contentH = spec.isShape
        ? std::clamp(spec.shapeHeight, 16.0, 4096.0)
        : totalH + bgPadY * 2.0;
    if (contentW <= 0.0 || contentH <= 0.0) return {};

    const double strokePad = spec.strokeEnabled
        ? static_cast<double>(std::clamp(spec.outlineWidth, 0, 32)) + 2.0
        : 2.0;
    const double blurPad = spec.shadowEnabled
        ? static_cast<double>(std::clamp(spec.shadowBlur, 0, 32)) + 2.0
        : 0.0;
    const double padL = strokePad + blurPad + std::max(0.0, -spec.shadowOffsetX);
    const double padR = strokePad + blurPad + std::max(0.0, spec.shadowOffsetX);
    const double padT = strokePad + blurPad + std::max(0.0, -spec.shadowOffsetY);
    const double padB = strokePad + blurPad + std::max(0.0, spec.shadowOffsetY);

    TightLayerRender out;
    out.logicalW = contentW;
    out.logicalH = contentH;
    out.centerShiftX = (padR - padL) * 0.5;
    out.centerShiftY = (padB - padT) * 0.5;
    const int boxW = static_cast<int>(std::clamp(std::ceil(contentW + padL + padR), 4.0, canvasW));
    const int boxH = static_cast<int>(std::clamp(std::ceil(contentH + padT + padB), 4.0, canvasH));
    out.image = QImage(boxW, boxH, QImage::Format_RGBA8888_Premultiplied);
    out.image.fill(Qt::transparent);

    const qreal cx = boxW * 0.5 - out.centerShiftX;
    const qreal cy = boxH * 0.5 - out.centerShiftY;
    const qreal blockLeft = cx - maxLineW * 0.5;
    const qreal blockTop = cy - totalH * 0.5;
    const qreal bgRadius = hasBg
        ? std::min(16.0, static_cast<qreal>(font->pixelSize()) * 0.22)
        : 0.0;

    QPainterPath path;
    if (spec.isShape) {
        path = buildShapePath(spec, cx, cy);
    } else {
        for (int i = 0; i < lines.size(); ++i) {
            const qreal advance = fm->horizontalAdvance(lines[i]);
            qreal lineX = blockLeft;
            if (spec.textAlign == 1) lineX += (maxLineW - advance) * 0.5;
            else if (spec.textAlign == 2) lineX += maxLineW - advance;
            const qreal baselineY = blockTop + i * lineHeight + fm->ascent();
            path.addText(lineX, baselineY, *font, lines[i]);
        }
    }

    QImage mask;
    if (spec.shadowEnabled) {
        mask = QImage(boxW, boxH, QImage::Format_RGBA8888_Premultiplied);
        mask.fill(Qt::transparent);
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        if (hasBg) {
            mp.setPen(Qt::NoPen);
            mp.setBrush(Qt::white);
            mp.drawRoundedRect(
                QRectF(blockLeft - bgPadX, blockTop - bgPadY, maxLineW + bgPadX * 2, totalH + bgPadY * 2),
                bgRadius,
                bgRadius);
        }
        mp.fillPath(path, Qt::white);
    }

    QPainter painter(&out.image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    drawDropShadow(painter, path, mask, spec);

    if (hasBg) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(bg);
        painter.drawRoundedRect(
            QRectF(blockLeft - bgPadX, blockTop - bgPadY, maxLineW + bgPadX * 2, totalH + bgPadY * 2),
            bgRadius,
            bgRadius);
    }

    if (spec.strokeEnabled && spec.outlineWidth > 0) {
        const bool longText = !spec.isShape && spec.textContent.size() > 60;
        painter.setPen(QPen(
            QColor(spec.outlineColor),
            spec.outlineWidth * 2.0,
            Qt::SolidLine,
            longText ? Qt::FlatCap : Qt::RoundCap,
            longText ? Qt::BevelJoin : Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    }
    if (spec.fillEnabled) {
        painter.fillPath(path, QColor(spec.textColor));
    }
    return out;
}

TextRenderSpec textSpecFromClip(const TimelineClip& clip, int canvasWidth, int canvasHeight) {
    TextRenderSpec spec;
    spec.textContent = clip.textContent;
    spec.fontFamily = clip.fontFamily;
    spec.fontSize = clip.fontSize;
    spec.fontBold = clip.fontBold;
    spec.textColor = clip.textColor;
    spec.outlineColor = clip.outlineColor;
    spec.outlineWidth = clip.outlineWidth;
    spec.bgColor = clip.bgColor;
    spec.textAlign = clip.textAlign;
    spec.canvasWidth = canvasWidth;
    spec.canvasHeight = canvasHeight;
    spec.isShape = clip.isShape;
    spec.shapeType = clip.shapeType;
    spec.shapeWidth = clip.shapeWidth;
    spec.shapeHeight = clip.shapeHeight;
    spec.cornerRadius = clip.cornerRadius;
    spec.fillEnabled = clip.fillEnabled;
    spec.strokeEnabled = clip.strokeEnabled;
    spec.shadowEnabled = clip.shadowEnabled;
    spec.shadowColor = clip.shadowColor;
    spec.shadowBlur = clip.shadowBlur;
    spec.shadowOffsetX = clip.shadowOffsetX;
    spec.shadowOffsetY = clip.shadowOffsetY;
    return spec;
}

}

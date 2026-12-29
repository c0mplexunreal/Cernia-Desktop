#include "media/TextRenderer.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRadialGradient>
#include <QRectF>
#include <QSize>
#include <QtMath>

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
    const int w = mask.width();
    const int h = mask.height();
    if (w <= 0 || h <= 0) return;
    std::vector<uchar> alpha(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const uchar* line = mask.constScanLine(y);
        uchar* dst = alpha.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) dst[x] = line[x * 4 + 3];
    }
    const int radius = std::clamp(spec.shadowBlur, 0, 32);
    if (radius > 0) {
        const int win = radius * 2 + 1;
        std::vector<uchar> tmp(alpha.size());
        for (int y = 0; y < h; ++y) {
            const uchar* row = alpha.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
            uchar* outRow = tmp.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                sum += row[k < 0 ? 0 : (k >= w ? w - 1 : k)];
            }
            for (int x = 0; x < w; ++x) {
                outRow[x] = static_cast<uchar>(sum / win);
                const int removeX = x - radius < 0 ? 0 : (x - radius >= w ? w - 1 : x - radius);
                const int addX = x + radius + 1 >= w ? w - 1 : x + radius + 1;
                sum += row[addX] - row[removeX];
            }
        }
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int yy = k < 0 ? 0 : (k >= h ? h - 1 : k);
                sum += tmp[static_cast<size_t>(yy) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            }
            for (int y = 0; y < h; ++y) {
                alpha[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                    static_cast<uchar>(sum / win);
                const int removeY = y - radius < 0 ? 0 : (y - radius >= h ? h - 1 : y - radius);
                const int addY = y + radius + 1 >= h ? h - 1 : y + radius + 1;
                sum -= tmp[static_cast<size_t>(removeY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                sum += tmp[static_cast<size_t>(addY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            }
        }
    }
    QImage shadow(w, h, QImage::Format_RGBA8888_Premultiplied);
    shadow.fill(Qt::transparent);
    const int colorAlpha = static_cast<int>(std::lround(
        shadowColor.alpha() * std::clamp(spec.shadowAlpha, 0.0, 1.0)));
    const uchar red = static_cast<uchar>(shadowColor.red());
    const uchar green = static_cast<uchar>(shadowColor.green());
    const uchar blue = static_cast<uchar>(shadowColor.blue());
    for (int y = 0; y < h; ++y) {
        const uchar* aLine = alpha.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
        uchar* sLine = shadow.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int a = (aLine[x] * colorAlpha) / 255;
            sLine[x * 4 + 0] = static_cast<uchar>((red * a) / 255);
            sLine[x * 4 + 1] = static_cast<uchar>((green * a) / 255);
            sLine[x * 4 + 2] = static_cast<uchar>((blue * a) / 255);
            sLine[x * 4 + 3] = static_cast<uchar>(a);
        }
    }
    painter.save();
    painter.drawImage(QPointF(spec.shadowOffsetX, spec.shadowOffsetY), shadow);
    painter.restore();
}

QBrush makeTextGradient(
    const TextRenderSpec& spec,
    const QRectF& rect,
    const QString& color1,
    const QString& color2) {
    const QColor c1(color1);
    const QColor c2(color2);
    if (spec.fillGradientType == QStringLiteral("radial")) {
        QRadialGradient gradient(rect.center(), std::max(rect.width(), rect.height()) * 0.5);
        gradient.setColorAt(0.0, c1);
        gradient.setColorAt(1.0, c2);
        return QBrush(gradient);
    }
    const double rad = qDegreesToRadians(spec.fillGradientAngle);
    const double dx = std::cos(rad);
    const double dy = std::sin(rad);
    const QPointF center = rect.center();
    const double half = (std::abs(rect.width() * dx) + std::abs(rect.height() * dy)) * 0.5;
    QLinearGradient gradient(
        center.x() - dx * half,
        center.y() - dy * half,
        center.x() + dx * half,
        center.y() + dy * half);
    gradient.setColorAt(0.0, c1);
    gradient.setColorAt(1.0, c2);
    return QBrush(gradient);
}

bool isShapeTrimActive(const TextRenderSpec& spec) {
    if (!spec.isShape) return false;
    const double s = std::clamp(spec.trimStart, 0.0, 1.0);
    const double e = std::clamp(spec.trimEnd, 0.0, 1.0);
    return std::abs(e - s) < (1.0 - 1e-4);
}

QPainterPath extractTrimmedSubpath(const QPainterPath& fullPath, double start01, double end01, double offsetDeg) {
    double s = std::clamp(start01, 0.0, 1.0);
    double e = std::clamp(end01, 0.0, 1.0);
    if (s > e) std::swap(s, e);
    const double span = e - s;
    if (span <= 1e-4) return QPainterPath();
    if (span >= 1.0 - 1e-4) return fullPath;

    const qreal totalLen = fullPath.length();
    if (totalLen <= 1e-3) return QPainterPath();

    double off = std::fmod(offsetDeg / 360.0, 1.0);
    if (off < 0.0) off += 1.0;

    const int steps = std::clamp(static_cast<int>(std::ceil(totalLen * span / 2.5)), 32, 420);
    QPainterPath trimmed;
    for (int i = 0; i <= steps; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(steps);
        double p = std::fmod(s + span * u + off, 1.0);
        if (p < 0.0) p += 1.0;
        const qreal pct = fullPath.percentAtLength(std::clamp(p * totalLen, 0.0, totalLen));
        const QPointF pt = fullPath.pointAtPercent(std::clamp(pct, 0.0, 1.0));
        if (i == 0) trimmed.moveTo(pt);
        else trimmed.lineTo(pt);
    }
    return trimmed;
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
    font.setItalic(spec.fontItalic);
    if (std::abs(spec.letterSpacing) > 1e-4) {
        font.setLetterSpacing(QFont::AbsoluteSpacing, std::clamp(spec.letterSpacing, -20.0, 80.0));
    }
    font.setStyleStrategy(QFont::PreferAntialias);

    const QStringList lines = spec.textContent.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QFontMetricsF fm(font);
    const qreal lineHeight = fm.height() * std::clamp(spec.lineHeight, 0.6, 3.0);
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
        font->setItalic(spec.fontItalic);
        if (std::abs(spec.letterSpacing) > 1e-4) {
            font->setLetterSpacing(QFont::AbsoluteSpacing, std::clamp(spec.letterSpacing, -20.0, 80.0));
        }
        font->setStyleStrategy(QFont::PreferAntialias);
        fm = std::make_unique<QFontMetricsF>(*font);
        lines = spec.textContent.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        lineHeight = fm->height() * std::clamp(spec.lineHeight, 0.6, 3.0);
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

    const bool trimActive = isShapeTrimActive(spec);
    const double outlineW = static_cast<double>(std::clamp(spec.outlineWidth, 0, 32));
    const double effectiveTrimStroke = trimActive
        ? (spec.strokeEnabled && outlineW > 0.0 ? outlineW : 4.0)
        : outlineW;
    const double strokePad = (spec.strokeEnabled || trimActive) ? effectiveTrimStroke + 2.0 : 2.0;
    double extraPad = 0.0;
    if (spec.strokeEnabled && spec.strokeStyle == QStringLiteral("offset_square")) {
        extraPad = std::max(extraPad, std::max(5.0, outlineW * 0.75) + outlineW + 2.0);
    }
    if (spec.borderEnabled && spec.borderAlign != QStringLiteral("inside")) {
        extraPad = std::max(extraPad, static_cast<double>(std::clamp(spec.borderWidth, 0, 32)) + 2.0);
    }
    const double blurPad = spec.shadowEnabled
        ? static_cast<double>(std::clamp(spec.shadowBlur, 0, 32)) + 2.0
        : 0.0;
    const double padL = strokePad + extraPad + blurPad + std::max(0.0, -spec.shadowOffsetX);
    const double padR = strokePad + extraPad + blurPad + std::max(0.0, spec.shadowOffsetX);
    const double padT = strokePad + extraPad + blurPad + std::max(0.0, -spec.shadowOffsetY);
    const double padB = strokePad + extraPad + blurPad + std::max(0.0, spec.shadowOffsetY);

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
    QPainterPath trimmedPath;
    if (spec.isShape) {
        path = buildShapePath(spec, cx, cy);
        if (trimActive) {
            trimmedPath = extractTrimmedSubpath(path, spec.trimStart, spec.trimEnd, spec.trimOffset);
        }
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
        if (trimActive) {
            const double penW = spec.strokeEnabled && spec.outlineWidth > 0 ? spec.outlineWidth * 2.0 : 8.0;
            mp.setPen(QPen(Qt::white, penW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            mp.setBrush(Qt::NoBrush);
            mp.drawPath(trimmedPath);
        } else {
            mp.fillPath(path, Qt::white);
        }
    }

    QPainter painter(&out.image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    drawDropShadow(painter, trimActive ? trimmedPath : path, mask, spec);

    if (hasBg) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(bg);
        painter.drawRoundedRect(
            QRectF(blockLeft - bgPadX, blockTop - bgPadY, maxLineW + bgPadX * 2, totalH + bgPadY * 2),
            bgRadius,
            bgRadius);
    }

    if (trimActive) {
        if (!trimmedPath.isEmpty()) {
            const bool useOutline = spec.strokeEnabled && spec.outlineWidth > 0;
            const double penW = useOutline ? spec.outlineWidth * 2.0 : 8.0;
            const QColor penCol = useOutline ? QColor(spec.outlineColor) : QColor(spec.textColor);
            const Qt::PenCapStyle cap = spec.strokeStyle == QStringLiteral("round") ? Qt::RoundCap : Qt::SquareCap;
            const Qt::PenJoinStyle join = spec.strokeStyle == QStringLiteral("round") ? Qt::RoundJoin : Qt::MiterJoin;
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(penCol, penW, Qt::SolidLine, cap, join));
            painter.drawPath(trimmedPath);
        }
        return out;
    }

    if (spec.strokeEnabled && spec.outlineWidth > 0) {
        painter.setBrush(Qt::NoBrush);
        if (spec.strokeStyle == QStringLiteral("offset_square")) {
            const double gap = std::max(5.0, spec.outlineWidth * 0.75);
            const QRectF rect = path.boundingRect().adjusted(-gap, -gap, gap, gap);
            painter.setPen(QPen(
                QColor(spec.outlineColor),
                spec.outlineWidth * 2.0,
                Qt::SolidLine,
                Qt::SquareCap,
                Qt::MiterJoin));
            painter.drawRect(rect);
        } else if (spec.strokeStyle == QStringLiteral("round")) {
            painter.setPen(QPen(
                QColor(spec.outlineColor),
                spec.outlineWidth * 2.0,
                Qt::SolidLine,
                Qt::RoundCap,
                Qt::RoundJoin));
            painter.drawPath(path);
        } else {
            // shortcut: miter join on long glyph paths exceeds the render budget, switch back when path stroking is batched
            const bool longText = !spec.isShape && spec.textContent.size() > 60;
            painter.setPen(QPen(
                QColor(spec.outlineColor),
                spec.outlineWidth * 2.0,
                Qt::SolidLine,
                longText ? Qt::FlatCap : Qt::SquareCap,
                longText ? Qt::BevelJoin : Qt::MiterJoin));
            painter.drawPath(path);
        }
    }
    if (spec.fillEnabled && spec.fillMode != QStringLiteral("none")) {
        if (spec.fillMode == QStringLiteral("gradient")) {
            painter.fillPath(
                path,
                makeTextGradient(spec, path.boundingRect(), spec.textColor, spec.fillColor2));
        } else {
            painter.fillPath(path, QColor(spec.textColor));
        }
    }
    if (spec.borderEnabled && spec.borderWidth > 0) {
        const double bw = static_cast<double>(std::clamp(spec.borderWidth, 0, 32));
        QRectF rect = path.boundingRect();
        if (spec.borderAlign == QStringLiteral("inside")) {
            rect = rect.adjusted(bw * 0.5, bw * 0.5, -bw * 0.5, -bw * 0.5);
        } else if (spec.borderAlign == QStringLiteral("outside")) {
            rect = rect.adjusted(-bw * 0.5, -bw * 0.5, bw * 0.5, bw * 0.5);
        }
        painter.setPen(QPen(QColor(spec.borderColor), bw, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect);
    }
    return out;
}

TextRenderSpec textSpecFromClip(const TimelineClip& clip, int canvasWidth, int canvasHeight) {
    TextRenderSpec spec;
    spec.textContent = clip.textContent;
    spec.fontFamily = clip.fontFamily;
    spec.fontSize = clip.fontSize;
    spec.fontBold = clip.fontBold;
    spec.fontItalic = clip.fontItalic;
    spec.letterSpacing = clip.letterSpacing;
    spec.lineHeight = clip.lineHeight;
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
    spec.trimStart = clip.trimStart;
    spec.trimEnd = clip.trimEnd;
    spec.trimOffset = clip.trimOffset;
    spec.fillEnabled = clip.fillEnabled;
    spec.strokeEnabled = clip.strokeEnabled;
    spec.shadowEnabled = clip.shadowEnabled;
    spec.shadowColor = clip.shadowColor;
    spec.shadowBlur = clip.shadowBlur;
    spec.shadowOffsetX = clip.shadowOffsetX;
    spec.shadowOffsetY = clip.shadowOffsetY;
    spec.fillMode = clip.fillMode;
    spec.fillColor2 = clip.fillColor2;
    spec.fillGradientType = clip.fillGradientType;
    spec.fillGradientAngle = clip.fillGradientAngle;
    spec.strokeStyle = clip.strokeStyle;
    spec.borderEnabled = clip.borderEnabled;
    spec.borderColor = clip.borderColor;
    spec.borderWidth = clip.borderWidth;
    spec.borderAlign = clip.borderAlign;
    spec.shadowAlpha = clip.shadowAlpha;
    return spec;
}

}

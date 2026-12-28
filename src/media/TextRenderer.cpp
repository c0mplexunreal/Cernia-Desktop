#include "media/TextRenderer.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

#include <algorithm>

namespace cernia::media {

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
    return spec;
}

}

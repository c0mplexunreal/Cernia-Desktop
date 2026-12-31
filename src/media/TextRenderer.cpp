#include "media/TextRenderer.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

bool isCustomVectorShape(const QString& shapeType) {
    return shapeType == QStringLiteral("vectorPath") || shapeType == QStringLiteral("freehand");
}

QPainterPath buildCustomVectorPath(const QString& jsonData, bool closed, qreal cx, qreal cy) {
    QPainterPath path;
    if (jsonData.trimmed().isEmpty()) return path;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData.toUtf8());
    if (!doc.isArray()) return path;
    const QJsonArray arr = doc.array();
    if (arr.isEmpty()) return path;

    struct Node {
        qreal x = 0.0;
        qreal y = 0.0;
        qreal ix = 0.0;
        qreal iy = 0.0;
        qreal ox = 0.0;
        qreal oy = 0.0;
    };
    std::vector<Node> nodes;
    nodes.reserve(static_cast<size_t>(arr.size()));
    for (const QJsonValue& v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        Node n;
        n.x = std::clamp(o.value(QStringLiteral("x")).toDouble(0.0), -10000.0, 10000.0);
        n.y = std::clamp(o.value(QStringLiteral("y")).toDouble(0.0), -10000.0, 10000.0);
        n.ix = std::clamp(o.value(QStringLiteral("ix")).toDouble(0.0), -10000.0, 10000.0);
        n.iy = std::clamp(o.value(QStringLiteral("iy")).toDouble(0.0), -10000.0, 10000.0);
        n.ox = std::clamp(o.value(QStringLiteral("ox")).toDouble(0.0), -10000.0, 10000.0);
        n.oy = std::clamp(o.value(QStringLiteral("oy")).toDouble(0.0), -10000.0, 10000.0);
        nodes.push_back(n);
    }
    if (nodes.empty()) return path;

    path.moveTo(cx + nodes[0].x, cy + nodes[0].y);
    auto appendSeg = [&](const Node& a, const Node& b) {
        const bool curved = (std::abs(a.ox) > 1e-3 || std::abs(a.oy) > 1e-3 ||
            std::abs(b.ix) > 1e-3 || std::abs(b.iy) > 1e-3);
        if (curved) {
            path.cubicTo(
                cx + a.x + a.ox, cy + a.y + a.oy,
                cx + b.x + b.ix, cy + b.y + b.iy,
                cx + b.x, cy + b.y);
        } else {
            path.lineTo(cx + b.x, cy + b.y);
        }
    };
    for (size_t i = 1; i < nodes.size(); ++i) {
        appendSeg(nodes[i - 1], nodes[i]);
    }
    if (closed && nodes.size() >= 2) {
        appendSeg(nodes.back(), nodes.front());
        path.closeSubpath();
    }
    return path;
}

QPainterPath buildShapePath(const TextRenderSpec& spec, qreal cx, qreal cy) {
    if (isCustomVectorShape(spec.shapeType)) {
        return buildCustomVectorPath(spec.vectorPathData, spec.vectorClosed, cx, cy);
    }
    const qreal w = std::clamp(spec.shapeWidth, 16.0, 4096.0);
    const qreal h = std::clamp(spec.shapeHeight, 16.0, 4096.0);
    const qreal rx = w * 0.5;
    const qreal ry = h * 0.5;
    const qreal left = cx - rx;
    const qreal top = cy - ry;
    auto regularPoly = [&](int sides, qreal phaseOffset = -kPi * 0.5) {
        QPainterPath p;
        const int n = std::clamp(sides, 3, 24);
        for (int i = 0; i < n; ++i) {
            const qreal a = phaseOffset + static_cast<qreal>(i) * (2.0 * kPi / static_cast<qreal>(n));
            const QPointF pt(cx + std::cos(a) * rx, cy + std::sin(a) * ry);
            if (i == 0) p.moveTo(pt);
            else p.lineTo(pt);
        }
        p.closeSubpath();
        return p;
    };
    QPainterPath path;
    const QString& t = spec.shapeType;
    if (t == QStringLiteral("rect")) {
        path.addRect(QRectF(left, top, w, h));
    } else if (t == QStringLiteral("ellipse")) {
        path.addEllipse(QPointF(cx, cy), rx, ry);
    } else if (t == QStringLiteral("triangle")) {
        path.moveTo(cx, top);
        path.lineTo(left + w, top + h);
        path.lineTo(left, top + h);
        path.closeSubpath();
    } else if (t == QStringLiteral("diamond")) {
        path.moveTo(cx, top);
        path.lineTo(left + w, cy);
        path.lineTo(cx, top + h);
        path.lineTo(left, cy);
        path.closeSubpath();
    } else if (t == QStringLiteral("pentagon")) {
        return regularPoly(5);
    } else if (t == QStringLiteral("hexagon")) {
        return regularPoly(6);
    } else if (t == QStringLiteral("octagon")) {
        return regularPoly(8, -kPi * 0.5 + kPi / 8.0);
    } else if (t == QStringLiteral("polygon")) {
        return regularPoly(spec.polygonSides);
    } else if (t == QStringLiteral("star")) {
        const qreal innerRx = rx * 0.42;
        const qreal innerRy = ry * 0.42;
        for (int i = 0; i < 10; ++i) {
            const qreal angle = -kPi * 0.5 + static_cast<qreal>(i) * kPi / 5.0;
            const bool inner = (i % 2) == 1;
            const QPointF p(
                cx + std::cos(angle) * (inner ? innerRx : rx),
                cy + std::sin(angle) * (inner ? innerRy : ry));
            if (i == 0) path.moveTo(p);
            else path.lineTo(p);
        }
        path.closeSubpath();
    } else if (t == QStringLiteral("arrow")) {
        const qreal shaftTop = cy - h * 0.20;
        const qreal shaftBot = cy + h * 0.20;
        const qreal headX = left + w * 0.56;
        path.moveTo(left, shaftTop);
        path.lineTo(headX, shaftTop);
        path.lineTo(headX, top);
        path.lineTo(left + w, cy);
        path.lineTo(headX, top + h);
        path.lineTo(headX, shaftBot);
        path.lineTo(left, shaftBot);
        path.closeSubpath();
    } else if (t == QStringLiteral("plus")) {
        const qreal armX = w * 0.19;
        const qreal armY = h * 0.19;
        path.moveTo(cx - armX, top);
        path.lineTo(cx + armX, top);
        path.lineTo(cx + armX, cy - armY);
        path.lineTo(left + w, cy - armY);
        path.lineTo(left + w, cy + armY);
        path.lineTo(cx + armX, cy + armY);
        path.lineTo(cx + armX, top + h);
        path.lineTo(cx - armX, top + h);
        path.lineTo(cx - armX, cy + armY);
        path.lineTo(left, cy + armY);
        path.lineTo(left, cy - armY);
        path.lineTo(cx - armX, cy - armY);
        path.closeSubpath();
    } else if (t == QStringLiteral("heart")) {
        path.moveTo(cx, top + h * 0.92);
        path.cubicTo(left - w * 0.05, cy + h * 0.18, left + w * 0.05, top - h * 0.08, cx, top + h * 0.28);
        path.cubicTo(left + w * 0.95, top - h * 0.08, left + w * 1.05, cy + h * 0.18, cx, top + h * 0.92);
        path.closeSubpath();
    } else if (t == QStringLiteral("ring")) {
        path.setFillRule(Qt::OddEvenFill);
        path.addEllipse(QPointF(cx, cy), rx, ry);
        path.addEllipse(QPointF(cx, cy), rx * 0.56, ry * 0.56);
    } else if (t == QStringLiteral("pie")) {
        path.moveTo(cx, cy);
        path.arcTo(QRectF(left, top, w, h), 35.0, 290.0);
        path.closeSubpath();
    } else if (t == QStringLiteral("speechBubble")) {
        const qreal bodyH = h * 0.78;
        const qreal rad = std::clamp(spec.cornerRadius, 0.0, std::min(w, bodyH) * 0.45);
        path.addRoundedRect(QRectF(left, top, w, bodyH), rad, rad);
        QPainterPath tail;
        tail.moveTo(left + w * 0.24, top + bodyH - 2.0);
        tail.lineTo(left + w * 0.16, top + h);
        tail.lineTo(left + w * 0.44, top + bodyH - 2.0);
        tail.closeSubpath();
        path = path.united(tail);
    } else if (t == QStringLiteral("line")) {
        const qreal halfThick = std::max<qreal>(4.0, h * 0.06);
        path.addRoundedRect(QRectF(left, cy - halfThick, w, halfThick * 2.0), halfThick, halfThick);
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
    const int boxCount = 3;
    std::vector<float> fAlpha(alpha.size());
    for (size_t i = 0; i < alpha.size(); ++i) fAlpha[i] = static_cast<float>(alpha[i]);
    if (radius > 0) {
        const float passSigma = static_cast<float>(radius) * 0.56f;
        const float wIdeal = std::sqrt((12.0f * passSigma * passSigma / static_cast<float>(boxCount)) + 1.0f);
        int wl = static_cast<int>(std::floor(wIdeal));
        if (wl % 2 == 0) --wl;
        wl = std::max(1, wl);
        const int wu = wl + 2;
        const float mIdeal = (12.0f * passSigma * passSigma
            - static_cast<float>(boxCount * wl * wl + 4 * boxCount * wl + 3 * boxCount))
            / static_cast<float>(-4 * wl - 4);
        const int m = std::clamp(static_cast<int>(std::lround(mIdeal)), 0, boxCount);
        std::vector<float> tmp(fAlpha.size());
        for (int pass = 0; pass < boxCount; ++pass) {
            const int pRad = ((pass < m ? wl : wu) - 1) / 2;
            if (pRad <= 0) continue;
            const float invWin = 1.0f / static_cast<float>(pRad * 2 + 1);
            for (int y = 0; y < h; ++y) {
                const float* row = fAlpha.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
                float* outRow = tmp.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
                float sum = 0.0f;
                for (int k = -pRad; k <= pRad; ++k) {
                    sum += row[k < 0 ? 0 : (k >= w ? w - 1 : k)];
                }
                for (int x = 0; x < w; ++x) {
                    outRow[x] = sum * invWin;
                    const int removeX = x - pRad < 0 ? 0 : (x - pRad >= w ? w - 1 : x - pRad);
                    const int addX = x + pRad + 1 >= w ? w - 1 : x + pRad + 1;
                    sum += row[addX] - row[removeX];
                }
            }
            for (int x = 0; x < w; ++x) {
                float sum = 0.0f;
                for (int k = -pRad; k <= pRad; ++k) {
                    const int yy = k < 0 ? 0 : (k >= h ? h - 1 : k);
                    sum += tmp[static_cast<size_t>(yy) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                }
                for (int y = 0; y < h; ++y) {
                    fAlpha[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = sum * invWin;
                    const int removeY = y - pRad < 0 ? 0 : (y - pRad >= h ? h - 1 : y - pRad);
                    const int addY = y + pRad + 1 >= h ? h - 1 : y + pRad + 1;
                    sum -= tmp[static_cast<size_t>(removeY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                    sum += tmp[static_cast<size_t>(addY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                }
            }
        }
    }
    QImage shadow(w, h, QImage::Format_RGBA8888_Premultiplied);
    shadow.fill(Qt::transparent);
    const float colorAlpha = static_cast<float>(shadowColor.alpha())
        * static_cast<float>(std::clamp(spec.shadowAlpha, 0.0, 1.0)) / 255.0f;
    const float rf = static_cast<float>(shadowColor.red()) / 255.0f;
    const float gf = static_cast<float>(shadowColor.green()) / 255.0f;
    const float bf = static_cast<float>(shadowColor.blue()) / 255.0f;
    for (int y = 0; y < h; ++y) {
        const float* aLine = fAlpha.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
        uchar* sLine = shadow.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const float af = aLine[x] * colorAlpha;
            if (af <= 0.001f) continue;
            const float ign = std::fmod(52.9829189f * std::fmod(0.06711056f * x + 0.00583715f * y, 1.0f), 1.0f) - 0.5f;
            const int a = std::clamp(static_cast<int>(std::lround(af + ign * 0.7f)), 0, 255);
            const float pm = static_cast<float>(a);
            sLine[x * 4 + 0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(rf * pm + ign * 0.35f)), 0, a));
            sLine[x * 4 + 1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(gf * pm + ign * 0.35f)), 0, a));
            sLine[x * 4 + 2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(bf * pm + ign * 0.35f)), 0, a));
            sLine[x * 4 + 3] = static_cast<uchar>(a);
        }
    }
    painter.save();
    painter.drawImage(QPointF(spec.shadowOffsetX, spec.shadowOffsetY), shadow);
    painter.restore();
}

void applyGradientDither(QImage& image) {
    const int w = image.width();
    const int h = image.height();
    for (int y = 0; y < h; ++y) {
        uchar* row = image.scanLine(y);
        for (int x = 0; x < w; ++x) {
            uchar* p = row + x * 4;
            const int a = p[3];
            if (a == 0) continue;
            const float ign = std::fmod(52.9829189f * std::fmod(0.06711056f * x + 0.00583715f * y, 1.0f), 1.0f) - 0.5f;
            const float d = ign * 0.85f;
            const int na = std::clamp(static_cast<int>(std::lround(static_cast<float>(a) + d * (a < 255 ? 0.8f : 0.0f))), 0, 255);
            p[0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(static_cast<float>(p[0]) + d)), 0, na));
            p[1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(static_cast<float>(p[1]) + d)), 0, na));
            p[2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(static_cast<float>(p[2]) + d)), 0, na));
            p[3] = static_cast<uchar>(na);
        }
    }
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

void drawStrokeMarker(
    QPainter& painter,
    const QPointF& pt,
    qreal angleDeg,
    const QString& markerType,
    qreal size,
    const QColor& color) {
    if (markerType == QStringLiteral("none") || markerType.isEmpty() || size <= 0.5) return;
    painter.save();
    painter.translate(pt);
    painter.rotate(-angleDeg);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    if (markerType == QStringLiteral("arrow")) {
        QPainterPath p;
        p.moveTo(size * 0.9, 0.0);
        p.lineTo(-size * 0.8, -size * 0.65);
        p.lineTo(-size * 0.4, 0.0);
        p.lineTo(-size * 0.8, size * 0.65);
        p.closeSubpath();
        painter.drawPath(p);
    } else if (markerType == QStringLiteral("diamond")) {
        QPainterPath p;
        p.moveTo(size * 0.8, 0.0);
        p.lineTo(0.0, -size * 0.62);
        p.lineTo(-size * 0.8, 0.0);
        p.lineTo(0.0, size * 0.62);
        p.closeSubpath();
        painter.drawPath(p);
    } else if (markerType == QStringLiteral("square")) {
        painter.drawRect(QRectF(-size * 0.55, -size * 0.55, size * 1.1, size * 1.1));
    }
    painter.restore();
}

Qt::PenCapStyle penCapFromSpec(const TextRenderSpec& spec, bool defaultFlat) {
    if (spec.strokeCap == QStringLiteral("butt")) return Qt::FlatCap;
    if (spec.strokeCap == QStringLiteral("round")) return Qt::RoundCap;
    if (spec.strokeStyle == QStringLiteral("round")) return Qt::RoundCap;
    return defaultFlat ? Qt::FlatCap : Qt::SquareCap;
}

Qt::PenJoinStyle penJoinFromSpec(const TextRenderSpec& spec, bool defaultBevel) {
    if (spec.strokeJoin == QStringLiteral("round")) return Qt::RoundJoin;
    if (spec.strokeJoin == QStringLiteral("bevel")) return Qt::BevelJoin;
    if (spec.strokeStyle == QStringLiteral("round")) return Qt::RoundJoin;
    return defaultBevel ? Qt::BevelJoin : Qt::MiterJoin;
}

bool isShapeTrimActive(const TextRenderSpec& spec) {
    if (!spec.isShape) return false;
    const double s = std::clamp(spec.trimStart, 0.0, 1.0);
    const double e = std::clamp(spec.trimEnd, 0.0, 1.0);
    return std::abs(e - s) < (1.0 - 1e-4);
}

QPainterPath extractTrimmedSubpath(const QPainterPath& fullPath, double start01, double end01, double offsetDeg, bool closedPath) {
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
        double p = s + span * u + off;
        if (closedPath || std::abs(off) > 1e-4) {
            p = std::fmod(p, 1.0);
            if (p < 0.0) p += 1.0;
        } else {
            p = std::clamp(p, 0.0, 1.0);
        }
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
        font->setHintingPreference(QFont::PreferNoHinting);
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

    const bool customVector = spec.isShape && isCustomVectorShape(spec.shapeType);
    QPainterPath localCustomPath;
    double contentW = 0.0;
    double contentH = 0.0;
    if (customVector) {
        localCustomPath = buildCustomVectorPath(spec.vectorPathData, spec.vectorClosed, 0.0, 0.0);
        if (localCustomPath.isEmpty()) return {};
        const QRectF br = localCustomPath.boundingRect();
        const double halfW = std::max({ 8.0, std::abs(br.left()), std::abs(br.right()) });
        const double halfH = std::max({ 8.0, std::abs(br.top()), std::abs(br.bottom()) });
        contentW = std::clamp(halfW * 2.0, 16.0, 4096.0);
        contentH = std::clamp(halfH * 2.0, 16.0, 4096.0);
    } else {
        contentW = spec.isShape
            ? std::clamp(spec.shapeWidth, 16.0, 4096.0)
            : maxLineW + bgPadX * 2.0;
        contentH = spec.isShape
            ? std::clamp(spec.shapeHeight, 16.0, 4096.0)
            : totalH + bgPadY * 2.0;
    }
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
    const bool hasMarkers = spec.isShape && (spec.strokeStartMarker != QStringLiteral("none") || spec.strokeEndMarker != QStringLiteral("none"));
    if (hasMarkers) {
        extraPad = std::max(extraPad, std::max(16.0, outlineW * 2.8));
    }
    const double blurPad = spec.shadowEnabled
        ? static_cast<double>(std::clamp(spec.shadowBlur, 0, 32)) * 2.0 + 4.0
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
        path = customVector ? localCustomPath.translated(cx, cy) : buildShapePath(spec, cx, cy);
        if (trimActive) {
            const bool isClosed = !customVector || spec.vectorClosed;
            trimmedPath = extractTrimmedSubpath(path, spec.trimStart, spec.trimEnd, spec.trimOffset, isClosed);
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
            const Qt::PenCapStyle cap = penCapFromSpec(spec, false);
            const Qt::PenJoinStyle join = penJoinFromSpec(spec, false);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(penCol, penW, Qt::SolidLine, cap, join));
            painter.drawPath(trimmedPath);
            if (spec.isShape && trimmedPath.length() > 1.0) {
                const qreal markerSz = std::max<qreal>(12.0, penW * 1.45);
                if (spec.strokeStartMarker != QStringLiteral("none")) {
                    drawStrokeMarker(painter, trimmedPath.pointAtPercent(0.0), trimmedPath.angleAtPercent(0.0) + 180.0, spec.strokeStartMarker, markerSz, penCol);
                }
                if (spec.strokeEndMarker != QStringLiteral("none")) {
                    drawStrokeMarker(painter, trimmedPath.pointAtPercent(1.0), trimmedPath.angleAtPercent(1.0), spec.strokeEndMarker, markerSz, penCol);
                }
            }
        }
        return out;
    }

    if (spec.strokeEnabled && spec.outlineWidth > 0) {
        painter.setBrush(Qt::NoBrush);
        const bool longText = !spec.isShape && spec.textContent.size() > 60;
        const Qt::PenCapStyle cap = penCapFromSpec(spec, longText);
        const Qt::PenJoinStyle join = penJoinFromSpec(spec, longText);
        if (spec.strokeStyle == QStringLiteral("offset_square")) {
            const double gap = std::max(5.0, spec.outlineWidth * 0.75);
            const QRectF rect = path.boundingRect().adjusted(-gap, -gap, gap, gap);
            painter.setPen(QPen(
                QColor(spec.outlineColor),
                spec.outlineWidth * 2.0,
                Qt::SolidLine,
                cap,
                join));
            painter.drawRect(rect);
        } else {
            painter.setPen(QPen(
                QColor(spec.outlineColor),
                spec.outlineWidth * 2.0,
                Qt::SolidLine,
                cap,
                join));
            painter.drawPath(path);
        }
    }
    if (spec.isShape &&
        (spec.strokeStartMarker != QStringLiteral("none") || spec.strokeEndMarker != QStringLiteral("none")) &&
        (spec.shapeType == QStringLiteral("line") || (customVector && !spec.vectorClosed))) {
        const QColor markerCol = (spec.strokeEnabled && spec.outlineWidth > 0) ? QColor(spec.outlineColor) : QColor(spec.textColor);
        const qreal markerSz = std::max<qreal>(14.0, spec.outlineWidth * 2.2);
        if (customVector && path.length() > 1.0) {
            if (spec.strokeStartMarker != QStringLiteral("none")) {
                drawStrokeMarker(painter, path.pointAtPercent(0.0), path.angleAtPercent(0.0) + 180.0, spec.strokeStartMarker, markerSz, markerCol);
            }
            if (spec.strokeEndMarker != QStringLiteral("none")) {
                drawStrokeMarker(painter, path.pointAtPercent(1.0), path.angleAtPercent(1.0), spec.strokeEndMarker, markerSz, markerCol);
            }
        } else if (spec.shapeType == QStringLiteral("line")) {
            const qreal halfW = std::clamp(spec.shapeWidth, 16.0, 4096.0) * 0.5;
            if (spec.strokeStartMarker != QStringLiteral("none")) {
                drawStrokeMarker(painter, QPointF(cx - halfW, cy), 180.0, spec.strokeStartMarker, markerSz, markerCol);
            }
            if (spec.strokeEndMarker != QStringLiteral("none")) {
                drawStrokeMarker(painter, QPointF(cx + halfW, cy), 0.0, spec.strokeEndMarker, markerSz, markerCol);
            }
        }
    }
    if (spec.fillEnabled && spec.fillMode != QStringLiteral("none")) {
        if (spec.fillMode == QStringLiteral("gradient")) {
            painter.fillPath(
                path,
                makeTextGradient(spec, path.boundingRect(), spec.textColor, spec.fillColor2));
            painter.end();
            applyGradientDither(out.image);
        } else {
            painter.fillPath(path, QColor(spec.textColor));
        }
    }
    if (!painter.isActive()) painter.begin(&out.image);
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
    spec.polygonSides = clip.polygonSides;
    spec.vectorPathData = clip.vectorPathData;
    spec.vectorClosed = clip.vectorClosed;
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
    spec.strokeCap = clip.strokeCap;
    spec.strokeJoin = clip.strokeJoin;
    spec.strokeStartMarker = clip.strokeStartMarker;
    spec.strokeEndMarker = clip.strokeEndMarker;
    spec.borderEnabled = clip.borderEnabled;
    spec.borderColor = clip.borderColor;
    spec.borderWidth = clip.borderWidth;
    spec.borderAlign = clip.borderAlign;
    spec.shadowAlpha = clip.shadowAlpha;
    return spec;
}

}

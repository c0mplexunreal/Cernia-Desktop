#include "render/EffectPreviewImageProvider.h"

#include "export/ExportCompositor.h"
#include "media/LayerEffectProcessor.h"

#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRadialGradient>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kOutW = 260;
constexpr int kOutH = 160;
constexpr int kRenderW = 520;
constexpr int kRenderH = 320;
constexpr int kBlendOutW = 128;
constexpr int kBlendOutH = 128;

QImage roundCornersWithRim(const QImage& src, qreal radiusPx, bool drawRim = true) {
    const int w = src.width();
    const int h = src.height();
    QImage out(w, h, QImage::Format_RGBA8888_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0.0, 0.0, w, h), radiusPx, radiusPx);
    p.setClipPath(clip);
    p.drawImage(0, 0, src);
    if (drawRim) {
        p.setClipping(false);
        p.setPen(QPen(QColor(255, 255, 255, 32), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(0.5, 0.5, w - 1.0, h - 1.0), radiusPx, radiusPx);
    }
    p.end();
    return out.convertToFormat(QImage::Format_RGBA8888);
}

QImage makeSubtleCheckerBackdrop(const QColor& c1, const QColor& c2, int cell) {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    QPainter p(&img);
    for (int y = 0; y < kRenderH; y += cell) {
        for (int x = 0; x < kRenderW; x += cell) {
            p.fillRect(x, y, cell, cell, (((x / cell) + (y / cell)) & 1) == 0 ? c1 : c2);
        }
    }
    return img;
}

QImage makeStudioBackdrop() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    QRadialGradient bg(kRenderW * 0.5, kRenderH * 0.44, kRenderW * 0.65);
    bg.setColorAt(0.0, QColor(34, 38, 52));
    bg.setColorAt(0.55, QColor(18, 20, 28));
    bg.setColorAt(1.0, QColor(10, 11, 16));
    p.fillRect(0, 0, kRenderW, kRenderH, bg);
    return img;
}

QImage makeAbstractStudioCard() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QLinearGradient baseBg(0, 0, kRenderW, kRenderH);
    baseBg.setColorAt(0.0, QColor(12, 18, 42));
    baseBg.setColorAt(0.45, QColor(24, 38, 86));
    baseBg.setColorAt(1.0, QColor(18, 24, 48));
    p.fillRect(0, 0, kRenderW, kRenderH, baseBg);

    QRadialGradient meshCyan(kRenderW * 0.24, kRenderH * 0.28, kRenderW * 0.58);
    meshCyan.setColorAt(0.0, QColor(56, 189, 248, 205));
    meshCyan.setColorAt(0.52, QColor(37, 99, 235, 95));
    meshCyan.setColorAt(1.0, QColor(14, 24, 62, 0));
    p.fillRect(0, 0, kRenderW, kRenderH, meshCyan);

    QRadialGradient meshCoral(kRenderW * 0.80, kRenderH * 0.34, kRenderW * 0.56);
    meshCoral.setColorAt(0.0, QColor(251, 146, 60, 215));
    meshCoral.setColorAt(0.42, QColor(236, 72, 153, 130));
    meshCoral.setColorAt(1.0, QColor(124, 58, 237, 0));
    p.fillRect(0, 0, kRenderW, kRenderH, meshCoral);

    QRadialGradient meshEmerald(kRenderW * 0.52, kRenderH * 0.92, kRenderW * 0.55);
    meshEmerald.setColorAt(0.0, QColor(45, 212, 191, 140));
    meshEmerald.setColorAt(0.55, QColor(16, 185, 129, 48));
    meshEmerald.setColorAt(1.0, QColor(10, 24, 40, 0));
    p.fillRect(0, 0, kRenderW, kRenderH, meshEmerald);

    QPainterPath ribbon;
    ribbon.moveTo(-30, kRenderH * 0.72);
    ribbon.cubicTo(kRenderW * 0.26, kRenderH * 0.14, kRenderW * 0.64, kRenderH * 0.94, kRenderW + 30, kRenderH * 0.24);
    QLinearGradient ribGlow(0, 0, kRenderW, kRenderH);
    ribGlow.setColorAt(0.0, QColor(125, 211, 252, 80));
    ribGlow.setColorAt(0.5, QColor(244, 114, 182, 95));
    ribGlow.setColorAt(1.0, QColor(253, 224, 71, 80));
    p.setPen(QPen(ribGlow, 34.0, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawPath(ribbon);

    QLinearGradient ribCore(0, 0, kRenderW, kRenderH);
    ribCore.setColorAt(0.0, QColor(224, 242, 254, 190));
    ribCore.setColorAt(0.5, QColor(255, 255, 255, 210));
    ribCore.setColorAt(1.0, QColor(254, 240, 138, 190));
    p.setPen(QPen(ribCore, 6.0, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(ribbon);

    p.setPen(Qt::NoPen);

    const QPointF orb1(172, 168);
    QRadialGradient s1Shadow(orb1.x() + 14, orb1.y() + 24, 96);
    s1Shadow.setColorAt(0.0, QColor(4, 8, 22, 140));
    s1Shadow.setColorAt(1.0, QColor(4, 8, 22, 0));
    p.setBrush(s1Shadow);
    p.drawEllipse(QPointF(orb1.x() + 10, orb1.y() + 22), 86, 78);

    QRadialGradient orb1Grad(orb1.x() - 28, orb1.y() - 28, 116);
    orb1Grad.setColorAt(0.0, QColor(255, 255, 255));
    orb1Grad.setColorAt(0.24, QColor(186, 230, 253));
    orb1Grad.setColorAt(0.62, QColor(79, 70, 229));
    orb1Grad.setColorAt(1.0, QColor(24, 20, 68));
    p.setBrush(orb1Grad);
    p.drawEllipse(orb1, 78, 78);

    QRadialGradient orb1Rim(orb1.x() + 34, orb1.y() + 34, 72);
    orb1Rim.setColorAt(0.65, QColor(56, 189, 248, 0));
    orb1Rim.setColorAt(1.0, QColor(125, 211, 252, 95));
    p.setBrush(orb1Rim);
    p.drawEllipse(orb1, 78, 78);

    const QPointF orb2(354, 178);
    QRadialGradient s2Shadow(orb2.x() + 10, orb2.y() + 18, 74);
    s2Shadow.setColorAt(0.0, QColor(6, 10, 24, 130));
    s2Shadow.setColorAt(1.0, QColor(6, 10, 24, 0));
    p.setBrush(s2Shadow);
    p.drawEllipse(QPointF(orb2.x() + 8, orb2.y() + 18), 66, 58);

    QRadialGradient orb2Grad(orb2.x() - 22, orb2.y() - 22, 92);
    orb2Grad.setColorAt(0.0, QColor(254, 249, 195));
    orb2Grad.setColorAt(0.30, QColor(251, 146, 60));
    orb2Grad.setColorAt(0.70, QColor(225, 29, 72));
    orb2Grad.setColorAt(1.0, QColor(76, 5, 36));
    p.setBrush(orb2Grad);
    p.drawEllipse(orb2, 58, 58);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 115), 2.5));
    p.drawEllipse(QPointF(274, 122), 46, 46);

    return img;
}

QImage makeStarLayer() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double cx = kRenderW * 0.5;
    const double cy = kRenderH * 0.5;
    QPainterPath star;
    QPointF pts[10];
    for (int i = 0; i < 10; ++i) {
        const double a = (i * 0.62831853) - 1.5707963;
        const double r = (i % 2 == 0) ? 104.0 : 48.0;
        pts[i] = QPointF(cx + std::cos(a) * r, cy + std::sin(a) * r);
    }
    for (int i = 0; i < 10; ++i) {
        const QPointF prev = pts[(i + 9) % 10];
        const QPointF curr = pts[i];
        const QPointF next = pts[(i + 1) % 10];
        const QPointF p1 = curr + (prev - curr) * 0.16;
        const QPointF p2 = curr + (next - curr) * 0.16;
        if (i == 0) star.moveTo(p1);
        else star.lineTo(p1);
        star.quadTo(curr, p2);
    }
    star.closeSubpath();

    QLinearGradient fill(cx - 95, cy - 95, cx + 95, cy + 95);
    fill.setColorAt(0.0, QColor(165, 180, 252));
    fill.setColorAt(0.48, QColor(99, 102, 241));
    fill.setColorAt(1.0, QColor(14, 165, 233));
    p.setBrush(fill);
    p.setPen(QPen(QColor(224, 242, 254, 210), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(star);

    QRadialGradient sheen(cx - 28, cy - 36, 78);
    sheen.setColorAt(0.0, QColor(255, 255, 255, 115));
    sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setClipPath(star);
    p.fillRect(img.rect(), sheen);
    return img;
}

QImage make3DCheckerPlane() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int cell = 38;
    for (int y = 0; y < kRenderH; y += cell) {
        for (int x = 0; x < kRenderW; x += cell) {
            const bool even = (((x / cell) + (y / cell)) & 1) == 0;
            p.fillRect(x, y, cell, cell, even ? QColor(238, 242, 248) : QColor(148, 158, 176));
        }
    }
    QLinearGradient tint(0, 0, kRenderW, kRenderH);
    tint.setColorAt(0.0, QColor(255, 255, 255, 34));
    tint.setColorAt(1.0, QColor(30, 41, 59, 44));
    p.fillRect(img.rect(), tint);
    return img;
}

QImage makeMotionBadge() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPointF c(kRenderW * 0.5, kRenderH * 0.5);
    QRadialGradient g(c.x() - 24, c.y() - 24, 102);
    g.setColorAt(0.0, QColor(254, 215, 170));
    g.setColorAt(0.28, QColor(251, 146, 60));
    g.setColorAt(0.78, QColor(236, 72, 153));
    g.setColorAt(1.0, QColor(131, 24, 67));
    p.setBrush(g);
    p.setPen(QPen(QColor(255, 255, 255, 110), 3.0));
    p.drawEllipse(c, 74.0, 74.0);
    return img;
}

QImage makeChromaCard() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    QRadialGradient green(kRenderW * 0.5, kRenderH * 0.45, kRenderW * 0.65);
    green.setColorAt(0.0, QColor(42, 212, 98));
    green.setColorAt(1.0, QColor(20, 168, 68));
    p.fillRect(0, 0, kRenderW, kRenderH, green);

    p.setPen(Qt::NoPen);
    QRadialGradient orbA(205, 138, 92);
    orbA.setColorAt(0.0, QColor(129, 140, 248));
    orbA.setColorAt(0.55, QColor(49, 46, 129));
    orbA.setColorAt(1.0, QColor(17, 24, 39));
    p.setBrush(orbA);
    p.drawEllipse(QPointF(226, 164), 70, 70);

    QRadialGradient orbB(340, 158, 66);
    orbB.setColorAt(0.0, QColor(254, 240, 138));
    orbB.setColorAt(0.55, QColor(245, 158, 11));
    orbB.setColorAt(1.0, QColor(180, 83, 9));
    p.setBrush(orbB);
    p.drawEllipse(QPointF(352, 174), 52, 52);
    return img;
}

QImage makeTextCard() {
    QImage img(kRenderW, kRenderH, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    QFont f(QStringLiteral("Segoe UI"), 84, QFont::Bold);
    f.setLetterSpacing(QFont::PercentageSpacing, 108);
    QPainterPath txt;
    txt.addText(0, 0, f, QStringLiteral("CERNIA"));
    const QRectF br = txt.boundingRect();
    txt.translate(kRenderW * 0.5 - br.center().x(), kRenderH * 0.5 - br.center().y());

    QLinearGradient tg(0, kRenderH * 0.3, kRenderW, kRenderH * 0.7);
    tg.setColorAt(0.0, QColor(125, 211, 252));
    tg.setColorAt(0.55, QColor(56, 189, 248));
    tg.setColorAt(1.0, QColor(129, 140, 248));
    p.fillPath(txt, tg);
    return img;
}

bool usesBeforeAfterSplit(const QString& type, const QString& cat) {
    if (type == QStringLiteral("long_shadow") || type == QStringLiteral("radial_shadow") ||
        type == QStringLiteral("four_color_gradient") || type == QStringLiteral("rays") ||
        type == QStringLiteral("soft_glow") || type == QStringLiteral("dark_glow") ||
        type == QStringLiteral("light_glow") || type == QStringLiteral("rgb_split")) {
        return false;
    }
    if (cat == QStringLiteral("color_light")) return true;
    if (type == QStringLiteral("sharpen") || type == QStringLiteral("unsharp_mask") ||
        type == QStringLiteral("find_edges") || type == QStringLiteral("edge_glow") ||
        type == QStringLiteral("key_spill_cleaner") || type == QStringLiteral("chroma_key") ||
        type == QStringLiteral("advanced_chroma_key") || type == QStringLiteral("luma_key") ||
        type == QStringLiteral("luma_stamper")) {
        return true;
    }
    return false;
}

}

EffectPreviewImageProvider::EffectPreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage EffectPreviewImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString key = id;
    const int qIdx = key.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) key = key.left(qIdx);

    QImage img = key.startsWith(QStringLiteral("blend/"))
        ? renderPreviewForBlendMode(key.mid(6))
        : renderPreviewForEffect(key);

    if (requestedSize.width() > 0 && requestedSize.height() > 0 &&
        (requestedSize.width() != img.width() || requestedSize.height() != img.height())) {
        img = img.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    }
    if (size) *size = img.size();
    return img;
}

QImage EffectPreviewImageProvider::renderPreviewForBlendMode(const QString& blendMode) {
    const QString cacheKey = QStringLiteral("blend/") + blendMode;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = cache_.find(cacheKey);
        if (it != cache_.end()) return it->second;
    }

    const int rw = kBlendOutW * 2;
    const int rh = kBlendOutH * 2;

    if (blendMode == QStringLiteral("mask_preview") || blendMode == QStringLiteral("exclude_preview")) {
        const bool exclude = (blendMode == QStringLiteral("exclude_preview"));
        QImage out(rw, rh, QImage::Format_RGBA8888);
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        const int cell = 24;
        for (int y = 0; y < rh; y += cell) {
            for (int x = 0; x < rw; x += cell) {
                p.fillRect(x, y, cell, cell, (((x / cell) + (y / cell)) & 1) == 0 ? QColor(72, 78, 92) : QColor(44, 48, 58));
            }
        }
        QLinearGradient scene(0, 0, rw, rh);
        scene.setColorAt(0.0, QColor(37, 99, 235));
        scene.setColorAt(0.48, QColor(14, 165, 233));
        scene.setColorAt(1.0, QColor(249, 115, 22));
        const qreal circleR = rw * 0.36;
        QPainterPath clipPath;
        if (exclude) {
            clipPath.setFillRule(Qt::OddEvenFill);
            clipPath.addRect(QRectF(0, 0, rw, rh));
            clipPath.addEllipse(QPointF(rw * 0.5, rh * 0.5), circleR, circleR);
        } else {
            clipPath.addEllipse(QPointF(rw * 0.5, rh * 0.5), circleR, circleR);
        }
        p.setClipPath(clipPath);
        p.fillRect(0, 0, rw, rh, scene);
        QRadialGradient sun(rw * 0.66, rh * 0.32, rw * 0.36);
        sun.setColorAt(0.0, QColor(254, 240, 138));
        sun.setColorAt(0.55, QColor(251, 146, 60, 135));
        sun.setColorAt(1.0, QColor(251, 146, 60, 0));
        p.fillRect(0, 0, rw, rh, sun);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(15, 23, 42, 165));
        QPainterPath ridge;
        ridge.moveTo(0, rh);
        ridge.lineTo(0, rh * 0.72);
        ridge.lineTo(rw * 0.30, rh * 0.52);
        ridge.lineTo(rw * 0.56, rh * 0.70);
        ridge.lineTo(rw * 0.80, rh * 0.48);
        ridge.lineTo(rw, rh * 0.66);
        ridge.lineTo(rw, rh);
        ridge.closeSubpath();
        p.drawPath(ridge);
        p.setClipping(false);
        p.setPen(QPen(QColor(255, 255, 255, 195), 3.0));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(rw * 0.5, rh * 0.5), circleR, circleR);
        p.end();
        const QImage down = out.scaled(kBlendOutW, kBlendOutH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage finalImg = roundCornersWithRim(down, 20.0, true);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            cache_.emplace(cacheKey, finalImg);
        }
        return finalImg;
    }

    QImage bottom(rw, rh, QImage::Format_RGBA8888);
    {
        QPainter p(&bottom);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient bg(0, 0, rw, rh);
        bg.setColorAt(0.0, QColor(24, 36, 86));
        bg.setColorAt(0.45, QColor(30, 64, 175));
        bg.setColorAt(0.78, QColor(13, 148, 136));
        bg.setColorAt(1.0, QColor(16, 185, 129));
        p.fillRect(0, 0, rw, rh, bg);
        QRadialGradient skyGlow(rw * 0.25, rh * 0.22, rw * 0.65);
        skyGlow.setColorAt(0.0, QColor(186, 230, 253, 215));
        skyGlow.setColorAt(0.55, QColor(56, 189, 248, 65));
        skyGlow.setColorAt(1.0, QColor(14, 116, 144, 0));
        p.fillRect(0, 0, rw, rh, skyGlow);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(12, 18, 38, 185));
        QPainterPath hill1;
        hill1.moveTo(0, rh);
        hill1.lineTo(0, rh * 0.66);
        hill1.lineTo(rw * 0.28, rh * 0.44);
        hill1.lineTo(rw * 0.56, rh * 0.68);
        hill1.lineTo(rw * 0.82, rh * 0.40);
        hill1.lineTo(rw, rh * 0.60);
        hill1.lineTo(rw, rh);
        hill1.closeSubpath();
        p.drawPath(hill1);
        p.setBrush(QColor(226, 232, 240, 210));
        p.drawRect(QRectF(rw * 0.14, rh * 0.72, rw * 0.14, rh * 0.28));
        p.drawRect(QRectF(rw * 0.72, rh * 0.68, rw * 0.16, rh * 0.32));
    }

    QImage top(rw, rh, QImage::Format_RGBA8888);
    top.fill(Qt::transparent);
    {
        QPainter p(&top);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient disc(rw * 0.18, rh * 0.16, rw * 0.82, rh * 0.84);
        disc.setColorAt(0.0, QColor(254, 240, 138));
        disc.setColorAt(0.45, QColor(251, 113, 133));
        disc.setColorAt(1.0, QColor(192, 38, 211));
        p.setPen(Qt::NoPen);
        p.setBrush(disc);
        p.drawEllipse(QPointF(rw * 0.5, rh * 0.48), rw * 0.35, rw * 0.35);
    }

    cernia::exporter::ExportCompositor comp(rw, rh, rw, rh, QStringLiteral("#0d0f16"));
    cernia::exporter::CompositeLayer l0;
    l0.trackIndex = 0;
    l0.layerOrder = 0;
    l0.image = bottom;
    l0.blendMode = QStringLiteral("normal");
    l0.opacity = 1.0;

    cernia::exporter::CompositeLayer l1;
    l1.trackIndex = 0;
    l1.layerOrder = 1;
    l1.image = top;
    l1.blendMode = blendMode;
    l1.opacity = 1.0;

    const QImage composed = comp.composeFrame({ l0, l1 }).copy();
    const QImage down = composed.scaled(kBlendOutW, kBlendOutH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage finalImg = roundCornersWithRim(down, 20.0, true);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        cache_.emplace(cacheKey, finalImg);
    }
    return finalImg;
}

QImage EffectPreviewImageProvider::renderPreviewForEffect(const QString& effectType) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = cache_.find(effectType);
        if (it != cache_.end()) return it->second;
    }

    const auto* meta = cernia::media::findEffectMeta(effectType);
    const QString cat = meta ? meta->categoryId : QString();

    cernia::media::LayerEffect fx = cernia::media::makeDefaultLayerEffect(1, effectType);
    if (effectType == QStringLiteral("brightness_contrast")) {
        fx.param1 = 0.2;
        fx.param2 = 0.48;
    } else if (effectType == QStringLiteral("hue_saturation")) {
        fx.param1 = 42.0;
        fx.param2 = 0.6;
    } else if (effectType == QStringLiteral("wipe")) {
        fx.param1 = 0.5;
        fx.param2 = 35.0;
    } else if (effectType == QStringLiteral("fade_in_out")) {
        fx.param1 = 1.2;
        fx.param3 = 0.9;
    }

    const bool useStar =
        effectType == QStringLiteral("long_shadow") ||
        effectType == QStringLiteral("radial_shadow") ||
        effectType == QStringLiteral("solid_color") ||
        effectType == QStringLiteral("contour_gradient") ||
        effectType == QStringLiteral("glow") ||
        effectType == QStringLiteral("inner_glow") ||
        effectType == QStringLiteral("roughen_edges") ||
        effectType == QStringLiteral("stroke_color") ||
        effectType == QStringLiteral("drawing_progress") ||
        effectType == QStringLiteral("smooth_edges") ||
        effectType == QStringLiteral("electric_edges") ||
        effectType == QStringLiteral("stroke_taper") ||
        effectType == QStringLiteral("smooth_bevel") ||
        effectType == QStringLiteral("contour_lines") ||
        effectType == QStringLiteral("solid_matte") ||
        effectType == QStringLiteral("matte_choker") ||
        effectType == QStringLiteral("matte_fringe") ||
        effectType == QStringLiteral("raster_extrude") ||
        effectType == QStringLiteral("echo_keyframes") ||
        cat == QStringLiteral("opacity");

    QImage base;
    bool transparentLayer = false;
    bool is3DSolid = false;
    if (cat == QStringLiteral("3d") && effectType != QStringLiteral("raster_extrude")) {
        base = make3DCheckerPlane();
        transparentLayer = true;
        is3DSolid = (effectType != QStringLiteral("tunnel_3d") && effectType != QStringLiteral("page_curl"));
    } else if (cat == QStringLiteral("text")) {
        if (effectType == QStringLiteral("timecode_overlay") || effectType == QStringLiteral("count_up_down")) {
            base = makeStudioBackdrop();
        } else {
            base = makeTextCard();
            transparentLayer = true;
        }
    } else if (cat == QStringLiteral("move_transform") || cat == QStringLiteral("repeat")) {
        base = (effectType == QStringLiteral("scatter_field")) ? makeAbstractStudioCard() : makeMotionBadge();
        transparentLayer = (effectType != QStringLiteral("scatter_field"));
    } else if (effectType == QStringLiteral("chroma_key") ||
               effectType == QStringLiteral("advanced_chroma_key") ||
               effectType == QStringLiteral("key_spill_cleaner")) {
        base = makeChromaCard();
        transparentLayer = true;
    } else if (useStar) {
        base = makeStarLayer();
        transparentLayer = true;
    } else if (cat == QStringLiteral("procedural")) {
        if (effectType == QStringLiteral("grunge") || effectType == QStringLiteral("noise_grain") ||
            effectType == QStringLiteral("omino_diffusion") || effectType == QStringLiteral("contour_strips")) {
            base = makeAbstractStudioCard();
        } else {
            base = QImage(kRenderW, kRenderH, QImage::Format_RGBA8888);
            base.fill(QColor(12, 14, 20, 255));
        }
    } else {
        base = makeAbstractStudioCard();
    }

    QImage rendered;
    if (effectType == QStringLiteral("motion_blur")) {
        rendered = cernia::media::applyMotionBlurVelocity(base, 1.0, 12, { 54.0, -14.0, 5.0, 0.05 });
    } else {
        rendered = cernia::media::applyLayerEffects(base, { fx }, false, 0.65);
    }

    QImage hiRes;
    const bool useChecker =
        cat == QStringLiteral("matte_mask") ||
        cat == QStringLiteral("opacity") ||
        effectType == QStringLiteral("wipe") ||
        effectType == QStringLiteral("radial_wipe") ||
        effectType == QStringLiteral("page_curl");

    if (useChecker) {
        hiRes = makeSubtleCheckerBackdrop(QColor(22, 24, 32), QColor(30, 33, 44), 20);
    } else if (transparentLayer) {
        hiRes = makeStudioBackdrop();
    } else {
        hiRes = QImage(kRenderW, kRenderH, QImage::Format_RGBA8888);
        hiRes.fill(QColor(14, 15, 20, 255));
    }

    QPainter painter(&hiRes);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (is3DSolid) {
        QRadialGradient shadow(kRenderW * 0.5, kRenderH * 0.85, kRenderW * 0.28);
        shadow.setColorAt(0.0, QColor(0, 0, 0, 150));
        shadow.setColorAt(1.0, QColor(0, 0, 0, 0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(shadow);
        painter.drawEllipse(QPointF(kRenderW * 0.5, kRenderH * 0.85), 140, 28);
    }

    if (usesBeforeAfterSplit(effectType, cat)) {
        const int halfW = kRenderW / 2;
        painter.drawImage(QRect(0, 0, halfW, kRenderH), base, QRect(0, 0, halfW, kRenderH));
        painter.drawImage(QRect(halfW, 0, kRenderW - halfW, kRenderH), rendered, QRect(halfW, 0, kRenderW - halfW, kRenderH));
        painter.fillRect(QRect(halfW - 3, 0, 6, kRenderH), QColor(0, 0, 0, 72));
        painter.fillRect(QRect(halfW - 1, 0, 2, kRenderH), QColor(255, 255, 255, 215));
    } else {
        painter.drawImage(0, 0, rendered);
    }

    QRadialGradient vig(kRenderW * 0.5, kRenderH * 0.5, kRenderW * 0.72);
    vig.setColorAt(0.68, QColor(0, 0, 0, 0));
    vig.setColorAt(1.0, QColor(0, 0, 0, 64));
    painter.fillRect(hiRes.rect(), vig);
    painter.end();

    const QImage down = hiRes.scaled(kOutW, kOutH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage finalImg = roundCornersWithRim(down, 6.0, true);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        cache_.emplace(effectType, finalImg);
    }
    return finalImg;
}

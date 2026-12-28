#include "media/LayerEffectProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace cernia::media {
namespace {

void blurHorizontal(const QImage& src, QImage& dst, int radius) {
    const int width = src.width();
    const int height = src.height();
    const int window = radius * 2 + 1;
    for (int y = 0; y < height; ++y) {
        const uchar* in = src.constScanLine(y);
        uchar* out = dst.scanLine(y);
        int sum[4] = { 0, 0, 0, 0 };
        for (int dx = -radius; dx <= radius; ++dx) {
            const int x = std::clamp(dx, 0, width - 1);
            for (int c = 0; c < 4; ++c) sum[c] += in[x * 4 + c];
        }
        for (int x = 0; x < width; ++x) {
            for (int c = 0; c < 4; ++c) {
                out[x * 4 + c] = static_cast<uchar>(sum[c] / window);
                const int addX = std::clamp(x + radius + 1, 0, width - 1);
                const int removeX = std::clamp(x - radius, 0, width - 1);
                sum[c] += static_cast<int>(in[addX * 4 + c]) - static_cast<int>(in[removeX * 4 + c]);
            }
        }
    }
}

void blurVertical(const QImage& src, QImage& dst, int radius) {
    const int width = src.width();
    const int height = src.height();
    const int window = radius * 2 + 1;
    for (int x = 0; x < width; ++x) {
        int sum[4] = { 0, 0, 0, 0 };
        for (int dy = -radius; dy <= radius; ++dy) {
            const int y = std::clamp(dy, 0, height - 1);
            const uchar* in = src.constScanLine(y);
            for (int c = 0; c < 4; ++c) sum[c] += in[x * 4 + c];
        }
        for (int y = 0; y < height; ++y) {
            const int addY = std::clamp(y + radius + 1, 0, height - 1);
            const int removeY = std::clamp(y - radius, 0, height - 1);
            const uchar* addRow = src.constScanLine(addY);
            const uchar* removeRow = src.constScanLine(removeY);
            uchar* out = dst.scanLine(y);
            for (int c = 0; c < 4; ++c) {
                out[x * 4 + c] = static_cast<uchar>(sum[c] / window);
                sum[c] += static_cast<int>(addRow[x * 4 + c]) - static_cast<int>(removeRow[x * 4 + c]);
            }
        }
    }
}

void gaussianBlur(QImage& image, int radius) {
    QImage temp(image.size(), QImage::Format_RGBA8888);
    for (int pass = 0; pass < 2; ++pass) {
        blurHorizontal(image, temp, radius);
        blurVertical(temp, image, radius);
    }
}

void brightnessContrast(QImage& image, double brightness, double contrast) {
    const double factor = (1.0 + contrast) / std::max(0.05, 1.0 - contrast * 0.95);
    uchar lut[256];
    for (int i = 0; i < 256; ++i) {
        const double normalized = static_cast<double>(i) / 255.0;
        const double value = std::clamp((normalized - 0.5) * factor + 0.5 + brightness, 0.0, 1.0);
        lut[i] = static_cast<uchar>(std::lround(value * 255.0));
    }
    for (int y = 0; y < image.height(); ++y) {
        uchar* pixels = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x) {
            uchar* pixel = pixels + x * 4;
            pixel[0] = lut[pixel[0]];
            pixel[1] = lut[pixel[1]];
            pixel[2] = lut[pixel[2]];
        }
    }
}

void rgbToHsv(double r, double g, double b, double& h, double& s, double& v) {
    const double maxValue = std::max({ r, g, b });
    const double minValue = std::min({ r, g, b });
    const double delta = maxValue - minValue;
    v = maxValue;
    s = maxValue > 0.0 ? delta / maxValue : 0.0;
    if (delta <= 0.0) {
        h = 0.0;
        return;
    }
    if (maxValue == r) h = 60.0 * std::fmod((g - b) / delta, 6.0);
    else if (maxValue == g) h = 60.0 * ((b - r) / delta + 2.0);
    else h = 60.0 * ((r - g) / delta + 4.0);
    if (h < 0.0) h += 360.0;
}

void hsvToRgb(double h, double s, double v, uchar& r, uchar& g, uchar& b) {
    const double c = v * s;
    const double hp = h / 60.0;
    const double x = c * (1.0 - std::abs(std::fmod(hp, 2.0) - 1.0));
    double rf = 0.0;
    double gf = 0.0;
    double bf = 0.0;
    if (hp < 1.0) { rf = c; gf = x; }
    else if (hp < 2.0) { rf = x; gf = c; }
    else if (hp < 3.0) { gf = c; bf = x; }
    else if (hp < 4.0) { gf = x; bf = c; }
    else if (hp < 5.0) { rf = x; bf = c; }
    else { rf = c; bf = x; }
    const double m = v - c;
    r = static_cast<uchar>(std::lround(std::clamp(rf + m, 0.0, 1.0) * 255.0));
    g = static_cast<uchar>(std::lround(std::clamp(gf + m, 0.0, 1.0) * 255.0));
    b = static_cast<uchar>(std::lround(std::clamp(bf + m, 0.0, 1.0) * 255.0));
}

void hueSaturation(QImage& image, double hueDeg, double satDelta) {
    for (int y = 0; y < image.height(); ++y) {
        uchar* pixels = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x) {
            uchar* pixel = pixels + x * 4;
            if (pixel[3] == 0) continue;
            double h = 0.0;
            double s = 0.0;
            double v = 0.0;
            rgbToHsv(pixel[0] / 255.0, pixel[1] / 255.0, pixel[2] / 255.0, h, s, v);
            h = std::fmod(h + hueDeg, 360.0);
            if (h < 0.0) h += 360.0;
            s = std::clamp(s * (1.0 + satDelta), 0.0, 1.0);
            hsvToRgb(h, s, v, pixel[0], pixel[1], pixel[2]);
        }
    }
}

void vignette(QImage& image, double size, double strength) {
    const int width = image.width();
    const int height = image.height();
    const double cx = std::max(0.5, (width - 1) * 0.5);
    const double cy = std::max(0.5, (height - 1) * 0.5);
    for (int y = 0; y < height; ++y) {
        const double dy = (y - cy) / cy;
        uchar* pixels = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            const double dx = (x - cx) / cx;
            const double distance = std::hypot(dx, dy);
            if (distance <= size) continue;
            const double t = std::clamp((distance - size) / (std::sqrt(2.0) - size), 0.0, 1.0);
            const double falloff = t * t * (3.0 - 2.0 * t);
            const double factor = 1.0 - strength * falloff;
            uchar* pixel = pixels + x * 4;
            for (int c = 0; c < 3; ++c) {
                pixel[c] = static_cast<uchar>(std::lround(pixel[c] * factor));
            }
        }
    }
}

long long floorDiv(long long value, long long divisor) {
    long long quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

void tiles(QImage& image, double crop, bool mirror) {
    const int width = image.width();
    const int height = image.height();
    const double cx = width * 0.5;
    const double cy = height * 0.5;
    std::vector<int> sourceX(static_cast<size_t>(width));
    std::vector<int> sourceY(static_cast<size_t>(height));
    for (int x = 0; x < width; ++x) {
        const long long sx = static_cast<long long>(std::floor((x + 0.5 - cx) * crop + cx));
        const long long tile = floorDiv(sx, width);
        int rem = static_cast<int>(sx - tile * width);
        if (mirror && tile % 2 != 0) rem = width - 1 - rem;
        sourceX[static_cast<size_t>(x)] = rem;
    }
    for (int y = 0; y < height; ++y) {
        const long long sy = static_cast<long long>(std::floor((y + 0.5 - cy) * crop + cy));
        const long long tile = floorDiv(sy, height);
        int rem = static_cast<int>(sy - tile * height);
        if (mirror && tile % 2 != 0) rem = height - 1 - rem;
        sourceY[static_cast<size_t>(y)] = rem;
    }
    QImage out(image.size(), image.format());
    for (int y = 0; y < height; ++y) {
        const uchar* src = image.constScanLine(sourceY[static_cast<size_t>(y)]);
        uchar* dst = out.scanLine(y);
        for (int x = 0; x < width; ++x) {
            const uchar* pixel = src + sourceX[static_cast<size_t>(x)] * 4;
            uchar* target = dst + x * 4;
            target[0] = pixel[0];
            target[1] = pixel[1];
            target[2] = pixel[2];
            target[3] = pixel[3];
        }
    }
    image = std::move(out);
}

}

LayerEffect makeDefaultLayerEffect(int id, const QString& type) {
    LayerEffect effect{ id, type };
    if (type == QStringLiteral("gaussian_blur")) {
        effect.param1 = 8.0;
        effect.param2 = 0.0;
    } else if (type == QStringLiteral("brightness_contrast")) {
        effect.param1 = 0.0;
        effect.param2 = 0.0;
    } else if (type == QStringLiteral("hue_saturation")) {
        effect.param1 = 0.0;
        effect.param2 = 0.0;
    } else if (type == QStringLiteral("vignette")) {
        effect.param1 = 0.65;
        effect.param2 = 0.5;
    } else if (type == QStringLiteral("tiles")) {
        effect.param1 = 1.5;
        effect.param2 = 1.0;
    }
    return effect;
}

bool hasEnabledEffects(const std::vector<LayerEffect>& effects) {
    return std::any_of(effects.begin(), effects.end(), [](const LayerEffect& effect) {
        return effect.enabled;
    });
}

QImage applyLayerEffects(const QImage& input, const std::vector<LayerEffect>& effects, bool previewDownscale) {
    if (input.isNull() || !hasEnabledEffects(effects)) return input;

    QImage image = input.convertToFormat(QImage::Format_RGBA8888);
    double scale = 1.0;
    const bool hasBlur = std::any_of(effects.begin(), effects.end(), [](const LayerEffect& effect) {
        return effect.enabled && effect.type == QStringLiteral("gaussian_blur");
    });
    if (previewDownscale && hasBlur && (image.width() > 960 || image.height() > 540)) {
        const int originalWidth = image.width();
        const int originalHeight = image.height();
        image = image.scaled(960, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scale = std::min(
            static_cast<double>(image.width()) / originalWidth,
            static_cast<double>(image.height()) / originalHeight);
    }

    for (const LayerEffect& effect : effects) {
        if (!effect.enabled) continue;
        if (effect.type == QStringLiteral("gaussian_blur")) {
            const int radius = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 0, 40);
            if (radius > 0) gaussianBlur(image, radius);
        } else if (effect.type == QStringLiteral("brightness_contrast")) {
            const double brightness = std::clamp(effect.param1, -1.0, 1.0);
            const double contrast = std::clamp(effect.param2, -1.0, 1.0);
            brightnessContrast(image, brightness, contrast);
        } else if (effect.type == QStringLiteral("hue_saturation")) {
            const double hueDeg = std::clamp(effect.param1, -180.0, 180.0);
            const double satDelta = std::clamp(effect.param2, -1.0, 1.0);
            hueSaturation(image, hueDeg, satDelta);
        } else if (effect.type == QStringLiteral("vignette")) {
            const double size = std::clamp(effect.param1, 0.1, 1.0);
            const double strength = std::clamp(effect.param2, 0.0, 1.0);
            vignette(image, size, strength);
        } else if (effect.type == QStringLiteral("tiles")) {
            const double crop = std::clamp(effect.param1, 1.0, 4.0);
            tiles(image, crop, effect.param2 >= 0.5);
        }
    }
    return image;
}

}

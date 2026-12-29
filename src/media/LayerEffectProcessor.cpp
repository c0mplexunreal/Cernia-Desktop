#include "media/LayerEffectProcessor.h"

#include "media/ParallelRows.h"
#include "render/GpuEffectEngine.h"

#include <QBrush>
#include <QColor>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRadialGradient>
#include <QtMath>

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
    uchar* dstBits = dst.bits();
    const int dstBpl = dst.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const uchar* in = src.constScanLine(y);
            uchar* out = dstBits + static_cast<size_t>(y) * dstBpl;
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
    });
}

void blurVertical(const QImage& src, QImage& dst, int radius) {
    const int width = src.width();
    const int height = src.height();
    const int window = radius * 2 + 1;
    uchar* dstBits = dst.bits();
    const int dstBpl = dst.bytesPerLine();
    parallelForRows(width, [&](int x0, int x1) {
        for (int x = x0; x < x1; ++x) {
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
                uchar* out = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int c = 0; c < 4; ++c) {
                    out[x * 4 + c] = static_cast<uchar>(sum[c] / window);
                    sum[c] += static_cast<int>(addRow[x * 4 + c]) - static_cast<int>(removeRow[x * 4 + c]);
                }
            }
        }
    });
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
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* pixel = pixels + x * 4;
                pixel[0] = lut[pixel[0]];
                pixel[1] = lut[pixel[1]];
                pixel[2] = lut[pixel[2]];
            }
        }
    });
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
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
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
    });
}

void vignette(QImage& image, double size, double strength) {
    const int width = image.width();
    const int height = image.height();
    const double cx = std::max(0.5, (width - 1) * 0.5);
    const double cy = std::max(0.5, (height - 1) * 0.5);
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double dy = (y - cy) / cy;
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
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
    });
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
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const uchar* src = image.constScanLine(sourceY[static_cast<size_t>(y)]);
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const uchar* pixel = src + sourceX[static_cast<size_t>(x)] * 4;
                uchar* target = dst + x * 4;
                target[0] = pixel[0];
                target[1] = pixel[1];
                target[2] = pixel[2];
                target[3] = pixel[3];
            }
        }
    });
    image = std::move(out);
}

void exposureGamma(QImage& image, double exposure, double gamma) {
    const double gain = std::pow(2.0, std::clamp(exposure, -2.0, 2.0));
    const double invGamma = 1.0 / std::clamp(gamma, 0.05, 4.0);
    uchar lut[256];
    for (int i = 0; i < 256; ++i) {
        const double linear = std::clamp(static_cast<double>(i) / 255.0 * gain, 0.0, 1.0);
        lut[i] = static_cast<uchar>(std::lround(std::pow(linear, invGamma) * 255.0));
    }
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                p[0] = lut[p[0]];
                p[1] = lut[p[1]];
                p[2] = lut[p[2]];
            }
        }
    });
}

void invertColor(QImage& image, double strength, bool preserveLuma) {
    const double alpha = std::clamp(strength, 0.0, 1.0);
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                if (p[3] == 0) continue;
                const double r = p[0] / 255.0;
                const double g = p[1] / 255.0;
                const double b = p[2] / 255.0;
                double ir = 1.0 - r;
                double ig = 1.0 - g;
                double ib = 1.0 - b;
                if (preserveLuma) {
                    const double luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    const double invLuma = 0.2126 * ir + 0.7152 * ig + 0.0722 * ib;
                    const double shift = luma - invLuma;
                    ir = std::clamp(ir + shift, 0.0, 1.0);
                    ig = std::clamp(ig + shift, 0.0, 1.0);
                    ib = std::clamp(ib + shift, 0.0, 1.0);
                }
                p[0] = static_cast<uchar>(std::lround(std::clamp(r + (ir - r) * alpha, 0.0, 1.0) * 255.0));
                p[1] = static_cast<uchar>(std::lround(std::clamp(g + (ig - g) * alpha, 0.0, 1.0) * 255.0));
                p[2] = static_cast<uchar>(std::lround(std::clamp(b + (ib - b) * alpha, 0.0, 1.0) * 255.0));
            }
        }
    });
}

void edgeGlow(QImage& image, double strength, double threshold) {
    const int width = image.width();
    const int height = image.height();
    if (width < 3 || height < 3) return;
    std::vector<double> luma(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (int y = 0; y < height; ++y) {
        const uchar* pixels = image.constScanLine(y);
        for (int x = 0; x < width; ++x) {
            const uchar* p = pixels + x * 4;
            luma[static_cast<size_t>(y) * width + x] =
                (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
        }
    }
    const auto sample = [&](int x, int y) {
        return luma[static_cast<size_t>(std::clamp(y, 0, height - 1)) * width +
                    std::clamp(x, 0, width - 1)];
    };
    const double thresh = std::clamp(threshold, 0.0, 1.0);
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                const double gx = -sample(x - 1, y - 1) - 2.0 * sample(x - 1, y) - sample(x - 1, y + 1)
                    + sample(x + 1, y - 1) + 2.0 * sample(x + 1, y) + sample(x + 1, y + 1);
                const double gy = -sample(x - 1, y - 1) - 2.0 * sample(x, y - 1) - sample(x + 1, y - 1)
                    + sample(x - 1, y + 1) + 2.0 * sample(x, y + 1) + sample(x + 1, y + 1);
                const double magnitude = std::hypot(gx, gy) / 4.0;
                if (magnitude <= thresh) continue;
                const double amount = std::clamp(
                    (magnitude - thresh) / std::max(0.05, 1.0 - thresh) * strength, 0.0, 1.0);
                uchar* p = pixels + x * 4;
                for (int c = 0; c < 3; ++c) {
                    p[c] = static_cast<uchar>(std::lround(p[c] + (255 - p[c]) * amount));
                }
            }
        }
    });
}

void directionalBlur(QImage& image, double length, double angleDeg, double scale) {
    const double radius = std::clamp(length, 0.0, 40.0) * scale;
    const double rad = qDegreesToRadians(angleDeg);
    const double dx = std::cos(rad) * radius;
    const double dy = std::sin(rad) * radius;
    const int width = image.width();
    const int height = image.height();
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                int sum[4] = { 0, 0, 0, 0 };
                for (int tap = 0; tap < 9; ++tap) {
                    const double t = (tap - 4) / 4.0;
                    const int sx = std::clamp(static_cast<int>(std::lround(x + dx * t)), 0, width - 1);
                    const int sy = std::clamp(static_cast<int>(std::lround(y + dy * t)), 0, height - 1);
                    const uchar* src = image.constScanLine(sy) + sx * 4;
                    for (int c = 0; c < 4; ++c) sum[c] += src[c];
                }
                uchar* p = dst + x * 4;
                for (int c = 0; c < 4; ++c) p[c] = static_cast<uchar>(sum[c] / 9);
            }
        }
    });
    image = std::move(out);
}

void waveWarp(QImage& image, double amplitude, double frequency, double scale) {
    const int width = image.width();
    const int height = image.height();
    const double amp = std::clamp(amplitude, 0.0, 60.0) * scale;
    const double freq = std::clamp(frequency, 0.0, 24.0);
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double dx = amp * std::sin(2.0 * 3.14159265358979323846 * freq * static_cast<double>(y) / std::max(1, height));
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const int sx = std::clamp(static_cast<int>(std::lround(x + dx)), 0, width - 1);
                const uchar* src = image.constScanLine(y) + sx * 4;
                uchar* p = dst + x * 4;
                for (int c = 0; c < 4; ++c) p[c] = src[c];
            }
        }
    });
    image = std::move(out);
}

void pinchBulge(QImage& image, double strength, double radius) {
    const int width = image.width();
    const int height = image.height();
    const double cx = (width - 1) * 0.5;
    const double cy = (height - 1) * 0.5;
    const double maxR = std::max(1.0, 0.5 * std::min(width, height));
    const double radiusPx = maxR * std::clamp(radius, 0.05, 1.0);
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const double ox = x - cx;
                const double oy = y - cy;
                const double dist = std::hypot(ox, oy);
                double sx = x;
                double sy = y;
                if (dist < radiusPx && dist > 0.0) {
                    const double t = dist / radiusPx;
                    const double warp = 1.0 - strength * (1.0 - t * t);
                    sx = cx + ox * warp;
                    sy = cy + oy * warp;
                }
                const int px = std::clamp(static_cast<int>(std::lround(sx)), 0, width - 1);
                const int py = std::clamp(static_cast<int>(std::lround(sy)), 0, height - 1);
                const uchar* src = image.constScanLine(py) + px * 4;
                uchar* p = dst + x * 4;
                for (int c = 0; c < 4; ++c) p[c] = src[c];
            }
        }
    });
    image = std::move(out);
}

uint32_t grainHash(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 374761393u + y * 668265263u + seed * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

void noiseGrain(QImage& image, double amount, bool monochrome) {
    const double amp = std::clamp(amount, 0.0, 1.0) * 255.0;
    if (amp <= 0.0) return;
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                if (p[3] == 0) continue;
                if (monochrome) {
                    const double n = ((grainHash(static_cast<uint32_t>(x), static_cast<uint32_t>(y), 1) & 0xffffu) / 65535.0 * 2.0 - 1.0) * amp;
                    for (int c = 0; c < 3; ++c) {
                        p[c] = static_cast<uchar>(std::clamp(std::lround(p[c] + n), 0L, 255L));
                    }
                } else {
                    for (int c = 0; c < 3; ++c) {
                        const double n = ((grainHash(static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(c + 2)) & 0xffffu) / 65535.0 * 2.0 - 1.0) * amp;
                        p[c] = static_cast<uchar>(std::clamp(std::lround(p[c] + n), 0L, 255L));
                    }
                }
            }
        }
    });
}

void perspectiveTilt(QImage& image, double tiltX, double tiltY) {
    const int width = image.width();
    const int height = image.height();
    QImage out(image.size(), image.format());
    out.fill(Qt::transparent);
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double v = (y + 0.5) / height * 2.0 - 1.0;
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const double u = (x + 0.5) / width * 2.0 - 1.0;
                const double denomX = 1.0 + tiltX * v;
                const double denomY = 1.0 + tiltY * u;
                if (std::abs(denomX) < 0.15 || std::abs(denomY) < 0.15) continue;
                const double sx = (u / denomX + 1.0) * 0.5 * width - 0.5;
                const double sy = (v / denomY + 1.0) * 0.5 * height - 0.5;
                if (sx < 0.0 || sy < 0.0 || sx >= width - 0.5 || sy >= height - 0.5) continue;
                const int px = std::clamp(static_cast<int>(std::lround(sx)), 0, width - 1);
                const int py = std::clamp(static_cast<int>(std::lround(sy)), 0, height - 1);
                const uchar* src = image.constScanLine(py) + px * 4;
                uchar* p = dst + x * 4;
                for (int c = 0; c < 4; ++c) p[c] = src[c];
            }
        }
    });
    image = std::move(out);
}

void oscillateShift(QImage& image, double shiftX, double shiftY, double scale) {
    const int width = image.width();
    const int height = image.height();
    const int dx = static_cast<int>(std::lround(shiftX * scale));
    const int dy = static_cast<int>(std::lround(shiftY * scale));
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int sy = ((y - dy) % height + height) % height;
            const uchar* src = image.constScanLine(sy);
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const int sx = ((x - dx) % width + width) % width;
                const uchar* p = src + sx * 4;
                uchar* t = dst + x * 4;
                for (int c = 0; c < 4; ++c) t[c] = p[c];
            }
        }
    });
    image = std::move(out);
}

void mirrorRepeat(QImage& image, bool mirrorH, bool mirrorV) {
    const int width = image.width();
    const int height = image.height();
    if (!mirrorH && !mirrorV) return;
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int sy = (mirrorV && y >= height / 2) ? height - 1 - y : y;
            const uchar* src = image.constScanLine(sy);
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const int sx = (mirrorH && x >= width / 2) ? width - 1 - x : x;
                const uchar* p = src + sx * 4;
                uchar* t = dst + x * 4;
                for (int c = 0; c < 4; ++c) t[c] = p[c];
            }
        }
    });
    image = std::move(out);
}

void chromaKey(QImage& image, double targetHue, double tolerance) {
    const double tol = std::clamp(tolerance, 0.0, 1.0);
    if (tol <= 0.0) return;
    const double inner = tol * 0.65;
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                if (p[3] == 0) continue;
                double h = 0.0;
                double s = 0.0;
                double v = 0.0;
                rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, h, s, v);
                if (s < 0.08) continue;
                double hueDist = std::abs(h - targetHue);
                if (hueDist > 180.0) hueDist = 360.0 - hueDist;
                const double d = hueDist / 360.0;
                if (d >= tol) continue;
                const double factor = d <= inner ? 0.0 : std::clamp((d - inner) / (tol - inner), 0.0, 1.0);
                p[3] = static_cast<uchar>(std::lround(p[3] * factor));
            }
        }
    });
}

void alphaFade(QImage& image, double opacity, double lumaKey) {
    const double op = std::clamp(opacity, 0.0, 1.0);
    const double key = std::clamp(lumaKey, 0.0, 1.0);
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                const double luma = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
                const double factor = op * (1.0 - key * luma);
                p[3] = static_cast<uchar>(std::lround(std::clamp(p[3] * factor, 0.0, 255.0)));
            }
        }
    });
}

void outlineHighlight(QImage& image, double strength, double width, double scale) {
    const int w = image.width();
    const int h = image.height();
    const int radius = std::max(1, static_cast<int>(std::lround(std::clamp(width, 1.0, 10.0) * scale)));
    const double alpha = std::clamp(strength, 0.0, 1.0);
    QImage source = image;
    const auto alphaAt = [&](int x, int y) -> int {
        if (x < 0 || y < 0 || x >= w || y >= h) return 0;
        return source.constScanLine(y)[x * 4 + 3];
    };
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < w; ++x) {
                const int a = alphaAt(x, y);
                const bool opaqueEdge = a > 128 && (
                    alphaAt(x - radius, y) < 128 || alphaAt(x + radius, y) < 128 ||
                    alphaAt(x, y - radius) < 128 || alphaAt(x, y + radius) < 128);
                const bool transparentEdge = a <= 128 && (
                    alphaAt(x - radius, y) > 128 || alphaAt(x + radius, y) > 128 ||
                    alphaAt(x, y - radius) > 128 || alphaAt(x, y + radius) > 128);
                if (!opaqueEdge && !transparentEdge) continue;
                uchar* p = pixels + x * 4;
                if (opaqueEdge) {
                    for (int c = 0; c < 3; ++c) {
                        p[c] = static_cast<uchar>(std::lround(p[c] + (255 - p[c]) * alpha));
                    }
                } else {
                    p[0] = 255;
                    p[1] = 255;
                    p[2] = 255;
                    p[3] = static_cast<uchar>(std::max(a, static_cast<int>(std::lround(alpha * 255.0))));
                }
            }
        }
    });
}

void pixelate(QImage& image, double blockSize, double mix, double scale) {
    const int width = image.width();
    const int height = image.height();
    const int block = std::max(1, static_cast<int>(std::lround(std::clamp(blockSize, 1.0, 128.0) * scale)));
    const double blend = std::clamp(mix, 0.0, 1.0);
    if (blend <= 0.0) return;
    const int blockCols = (width + block - 1) / block;
    const int blockRows = (height + block - 1) / block;
    std::vector<double> averages(static_cast<size_t>(blockRows) * static_cast<size_t>(blockCols) * 4, 0.0);
    parallelForRows(blockRows, [&](int br0, int br1) {
        for (int br = br0; br < br1; ++br) {
            const int by = br * block;
            const int yEnd = std::min(height, by + block);
            for (int bc = 0; bc < blockCols; ++bc) {
                const int bx = bc * block;
                const int xEnd = std::min(width, bx + block);
                long long sum[4] = { 0, 0, 0, 0 };
                int count = 0;
                for (int y = by; y < yEnd; ++y) {
                    const uchar* src = image.constScanLine(y);
                    for (int x = bx; x < xEnd; ++x) {
                        const uchar* p = src + x * 4;
                        for (int c = 0; c < 4; ++c) sum[c] += p[c];
                        ++count;
                    }
                }
                const size_t base = (static_cast<size_t>(br) * static_cast<size_t>(blockCols) + static_cast<size_t>(bc)) * 4;
                if (count > 0) {
                    for (int c = 0; c < 4; ++c) {
                        averages[base + static_cast<size_t>(c)] = static_cast<double>(sum[c]) / count;
                    }
                }
            }
        }
    });
    QImage out = image;
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int br = y / block;
            const uchar* src = image.constScanLine(y);
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                const int bc = x / block;
                const size_t base = (static_cast<size_t>(br) * static_cast<size_t>(blockCols) + static_cast<size_t>(bc)) * 4;
                const uchar* p = src + x * 4;
                uchar* t = dst + x * 4;
                for (int c = 0; c < 4; ++c) {
                    const double avg = averages[base + static_cast<size_t>(c)];
                    t[c] = static_cast<uchar>(std::lround(p[c] + (avg - p[c]) * blend));
                }
            }
        }
    });
    image = std::move(out);
}

void rgbSplit(QImage& image, double shift, double angleDeg, double scale) {
    const double dist = std::clamp(shift, 0.0, 40.0) * scale;
    const double rad = qDegreesToRadians(angleDeg);
    const int dx = static_cast<int>(std::lround(std::cos(rad) * dist));
    const int dy = static_cast<int>(std::lround(std::sin(rad) * dist));
    if (dx == 0 && dy == 0) return;
    const int width = image.width();
    const int height = image.height();
    QImage out(image.size(), image.format());
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    const auto sample = [&](int x, int y, int channel) -> uchar {
        x = std::clamp(x, 0, width - 1);
        y = std::clamp(y, 0, height - 1);
        return image.constScanLine(y)[x * 4 + channel];
    };
    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dst = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = dst + x * 4;
                p[0] = sample(x - dx, y - dy, 0);
                p[1] = sample(x, y, 1);
                p[2] = sample(x + dx, y + dy, 2);
                p[3] = sample(x, y, 3);
            }
        }
    });
    image = std::move(out);
}

void posterize(QImage& image, double levels, double mix) {
    const int count = std::clamp(static_cast<int>(std::lround(levels)), 2, 16);
    const double steps = count - 1;
    const double blend = std::clamp(mix, 0.0, 1.0);
    uchar lut[256];
    for (int i = 0; i < 256; ++i) {
        const double q = std::round(static_cast<double>(i) / 255.0 * steps) / steps * 255.0;
        lut[i] = static_cast<uchar>(std::lround(std::clamp(q, 0.0, 255.0)));
    }
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    const int width = image.width();
    parallelForRows(image.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* pixels = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < width; ++x) {
                uchar* p = pixels + x * 4;
                for (int c = 0; c < 3; ++c) {
                    const double q = lut[p[c]];
                    p[c] = static_cast<uchar>(std::lround(p[c] + (q - p[c]) * blend));
                }
            }
        }
    });
}

double smoothNoise2D(double x, double y) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const double xf = x - xi;
    const double yf = y - yi;
    const auto hash2 = [](int ix, int iy) {
        uint32_t h = static_cast<uint32_t>(ix) * 374761393u + static_cast<uint32_t>(iy) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= (h >> 16);
        return static_cast<double>(h) / 4294967295.0;
    };
    const double u = xf * xf * (3.0 - 2.0 * xf);
    const double v = yf * yf * (3.0 - 2.0 * yf);
    const double a = hash2(xi, yi);
    const double b = hash2(xi + 1, yi);
    const double c = hash2(xi, yi + 1);
    const double d = hash2(xi + 1, yi + 1);
    return (a + (b - a) * u) + ((c - a) + (a - b - c + d) * u) * v;
}

void oscillateMotion(QImage& image, double angleDeg, double freqHz, double magnitudePx, double phaseDeg, double scale, double timeSec) {
    const double rad = qDegreesToRadians(angleDeg);
    const double phase = qDegreesToRadians(phaseDeg);
    const double disp = std::sin(2.0 * 3.14159265358979323846 * freqHz * timeSec + phase) * magnitudePx * scale;
    const double dx = std::cos(rad) * disp;
    const double dy = std::sin(rad) * disp;
    if (std::hypot(dx, dy) < 0.25) return;
    const int w = image.width();
    const int h = image.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    const uchar* srcBits = image.constBits();
    const int srcBpl = image.bytesPerLine();
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int sy = static_cast<int>(std::lround(y - dy));
            if (sy < 0 || sy >= h) continue;
            const uchar* srcRow = srcBits + static_cast<size_t>(sy) * srcBpl;
            uchar* dstRow = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < w; ++x) {
                const int sx = static_cast<int>(std::lround(x - dx));
                if (sx < 0 || sx >= w) continue;
                const uchar* sp = srcRow + sx * 4;
                uchar* dp = dstRow + x * 4;
                dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            }
        }
    });
    image = std::move(out);
}

void swingMotion(QImage& image, double freqHz, double angle1Deg, double angle2Deg, double phaseDeg, double timeSec) {
    const double phase = qDegreesToRadians(phaseDeg);
    const double wave = 0.5 + 0.5 * std::sin(2.0 * 3.14159265358979323846 * freqHz * timeSec + phase);
    const double angleDeg = angle1Deg + (angle2Deg - angle1Deg) * wave;
    if (std::abs(angleDeg) < 0.05) return;
    const double rad = -qDegreesToRadians(angleDeg);
    const double cosA = std::cos(rad);
    const double sinA = std::sin(rad);
    const int w = image.width();
    const int h = image.height();
    const double cx = (w - 1) * 0.5;
    const double cy = (h - 1) * 0.5;
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    const uchar* srcBits = image.constBits();
    const int srcBpl = image.bytesPerLine();
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double ry = y - cy;
            uchar* dstRow = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < w; ++x) {
                const double rx = x - cx;
                const int sx = static_cast<int>(std::lround(cx + rx * cosA - ry * sinA));
                const int sy = static_cast<int>(std::lround(cy + rx * sinA + ry * cosA));
                if (sx < 0 || sx >= w || sy < 0 || sy >= h) continue;
                const uchar* sp = srcBits + static_cast<size_t>(sy) * srcBpl + sx * 4;
                uchar* dp = dstRow + x * 4;
                dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            }
        }
    });
    image = std::move(out);
}

void zoomBlur(QImage& image, double strength, double centerXNorm, double centerYNorm, int samples) {
    const double str = std::clamp(strength, 0.0, 1.0);
    if (str <= 0.002) return;
    const int w = image.width();
    const int h = image.height();
    const int count = std::clamp(samples, 4, 16);
    const double cx = (w - 1) * (0.5 + std::clamp(centerXNorm, -1.0, 1.0) * 0.5);
    const double cy = (h - 1) * (0.5 + std::clamp(centerYNorm, -1.0, 1.0) * 0.5);
    QImage out(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = image.constBits();
    const int srcBpl = image.bytesPerLine();
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    const double invCount = 1.0 / static_cast<double>(count);
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = outBits + static_cast<size_t>(y) * outBpl;
            const double dy = y - cy;
            for (int x = 0; x < w; ++x) {
                const double dx = x - cx;
                double r = 0.0, g = 0.0, b = 0.0, a = 0.0;
                for (int i = 0; i < count; ++i) {
                    const double f = 1.0 - str * 0.5 * (static_cast<double>(i) / std::max(1, count - 1));
                    const int sx = std::clamp(static_cast<int>(std::lround(cx + dx * f)), 0, w - 1);
                    const int sy = std::clamp(static_cast<int>(std::lround(cy + dy * f)), 0, h - 1);
                    const uchar* p = srcBits + static_cast<size_t>(sy) * srcBpl + sx * 4;
                    r += p[0]; g += p[1]; b += p[2]; a += p[3];
                }
                uchar* dp = dstRow + x * 4;
                dp[0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(r * invCount)), 0, 255));
                dp[1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(g * invCount)), 0, 255));
                dp[2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(b * invCount)), 0, 255));
                dp[3] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(a * invCount)), 0, 255));
            }
        }
    });
    image = std::move(out);
}

void coloredGlow(QImage& image, double radiusPx, double intensity, double threshold, const QString& colorHex, double scale) {
    const int radius = std::clamp(static_cast<int>(std::lround(radiusPx * scale)), 1, 40);
    const double gain = std::clamp(intensity, 0.0, 2.0);
    if (gain <= 0.001) return;
    const double thr = std::clamp(threshold, 0.0, 0.99);
    const QColor tint(colorHex);
    const double tr = tint.isValid() ? tint.redF() : 1.0;
    const double tg = tint.isValid() ? tint.greenF() : 1.0;
    const double tb = tint.isValid() ? tint.blueF() : 1.0;
    const int w = image.width();
    const int h = image.height();
    QImage bright(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = image.constBits();
    const int srcBpl = image.bytesPerLine();
    uchar* brBits = bright.bits();
    const int brBpl = bright.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
            uchar* dr = brBits + static_cast<size_t>(y) * brBpl;
            for (int x = 0; x < w; ++x) {
                const uchar* p = sr + x * 4;
                const double luma = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
                const double k = luma > thr ? (luma - thr) / std::max(0.01, 1.0 - thr) : 0.0;
                const double aFactor = (p[3] / 255.0) * k;
                dr[x * 4 + 0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(p[0] * tr * aFactor)), 0, 255));
                dr[x * 4 + 1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(p[1] * tg * aFactor)), 0, 255));
                dr[x * 4 + 2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(p[2] * tb * aFactor)), 0, 255));
                dr[x * 4 + 3] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(255.0 * aFactor)), 0, 255));
            }
        }
    });
    gaussianBlur(bright, radius);
    uchar* dstBits = image.bits();
    const int dstBpl = image.bytesPerLine();
    const uchar* gBits = bright.constBits();
    const int gBpl = bright.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
            const uchar* gr = gBits + static_cast<size_t>(y) * gBpl;
            for (int x = 0; x < w; ++x) {
                uchar* dp = dr + x * 4;
                const uchar* gp = gr + x * 4;
                dp[0] = static_cast<uchar>(std::min(255, static_cast<int>(std::lround(dp[0] + gp[0] * gain))));
                dp[1] = static_cast<uchar>(std::min(255, static_cast<int>(std::lround(dp[1] + gp[1] * gain))));
                dp[2] = static_cast<uchar>(std::min(255, static_cast<int>(std::lround(dp[2] + gp[2] * gain))));
                dp[3] = static_cast<uchar>(std::min(255, static_cast<int>(std::lround(dp[3] + gp[3] * gain * 0.6))));
            }
        }
    });
}

void turbulentDisplace(QImage& image, double strengthPx, double scalePx, double evolution, int octaves, double scale, double timeSec) {
    const double amp = std::clamp(strengthPx, 0.0, 120.0) * scale;
    if (amp < 0.25) return;
    const double invScale = 1.0 / std::max(4.0, std::clamp(scalePx, 10.0, 200.0) * scale);
    const double evo = evolution * (1.0 + timeSec * 1.2);
    const int oct = std::clamp(octaves, 1, 3);
    const int w = image.width();
    const int h = image.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = image.constBits();
    const int srcBpl = image.bytesPerLine();
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = outBits + static_cast<size_t>(y) * outBpl;
            for (int x = 0; x < w; ++x) {
                double nx = 0.0, ny = 0.0;
                double freq = invScale;
                double weight = 1.0;
                double norm = 0.0;
                for (int o = 0; o < oct; ++o) {
                    nx += (smoothNoise2D(x * freq + evo, y * freq + 17.3) - 0.5) * weight;
                    ny += (smoothNoise2D(x * freq + 43.1, y * freq - evo) - 0.5) * weight;
                    norm += weight;
                    freq *= 2.0;
                    weight *= 0.5;
                }
                const int sx = std::clamp(static_cast<int>(std::lround(x + (nx / norm) * amp * 2.0)), 0, w - 1);
                const int sy = std::clamp(static_cast<int>(std::lround(y + (ny / norm) * amp * 2.0)), 0, h - 1);
                const uchar* sp = srcBits + static_cast<size_t>(sy) * srcBpl + sx * 4;
                uchar* dp = dstRow + x * 4;
                dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            }
        }
    });
    image = std::move(out);
}

void linearWipe(QImage& image, double progress, double angleDeg, double feather, bool invert) {
    const double prog = std::clamp(progress, 0.0, 1.0);
    const double fth = std::clamp(feather, 0.001, 0.5);
    const double rad = qDegreesToRadians(angleDeg);
    const double dx = std::cos(rad);
    const double dy = std::sin(rad);
    const int w = image.width();
    const int h = image.height();
    const double cx = (w - 1) * 0.5;
    const double cy = (h - 1) * 0.5;
    const double halfSpan = std::max(1.0, (std::abs(w * dx) + std::abs(h * dy)) * 0.5);
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* row = bits + static_cast<size_t>(y) * bpl;
            const double ry = y - cy;
            for (int x = 0; x < w; ++x) {
                const double rx = x - cx;
                const double proj = ((rx * dx + ry * dy) / (2.0 * halfSpan)) + 0.5;
                double mask = std::clamp((proj - prog) / fth + 0.5, 0.0, 1.0);
                if (invert) mask = 1.0 - mask;
                row[x * 4 + 3] = static_cast<uchar>(std::lround(row[x * 4 + 3] * mask));
            }
        }
    });
}

void colorizeTint(QImage& image, double strength, bool preserveLuma, const QString& colorHex) {
    const double mix = std::clamp(strength, 0.0, 1.0);
    if (mix <= 0.001) return;
    const QColor tint(colorHex);
    const double tr = tint.isValid() ? tint.redF() : 1.0;
    const double tg = tint.isValid() ? tint.greenF() : 1.0;
    const double tb = tint.isValid() ? tint.blueF() : 1.0;
    const int w = image.width();
    const int h = image.height();
    uchar* bits = image.bits();
    const int bpl = image.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* row = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < w; ++x) {
                uchar* p = row + x * 4;
                if (p[3] == 0) continue;
                const double r = p[0] / 255.0;
                const double g = p[1] / 255.0;
                const double b = p[2] / 255.0;
                double nr = tr;
                double ng = tg;
                double nb = tb;
                if (preserveLuma) {
                    const double luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    nr = std::clamp(tr * luma * 1.45, 0.0, 1.0);
                    ng = std::clamp(tg * luma * 1.45, 0.0, 1.0);
                    nb = std::clamp(tb * luma * 1.45, 0.0, 1.0);
                }
                p[0] = static_cast<uchar>(std::lround(std::clamp(r + (nr - r) * mix, 0.0, 1.0) * 255.0));
                p[1] = static_cast<uchar>(std::lround(std::clamp(g + (ng - g) * mix, 0.0, 1.0) * 255.0));
                p[2] = static_cast<uchar>(std::lround(std::clamp(b + (nb - b) * mix, 0.0, 1.0) * 255.0));
            }
        }
    });
}

void runSingleEffectCpu(QImage& image, const LayerEffect& effect, double scale, double timeSec) {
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
    } else if (effect.type == QStringLiteral("exposure_gamma")) {
        exposureGamma(image, std::clamp(effect.param1, -2.0, 2.0), std::clamp(effect.param2, 0.2, 3.0));
    } else if (effect.type == QStringLiteral("invert_color")) {
        invertColor(image, std::clamp(effect.param1, 0.0, 1.0), effect.param2 >= 0.5);
    } else if (effect.type == QStringLiteral("edge_glow")) {
        edgeGlow(image, std::clamp(effect.param1, 0.0, 2.0), std::clamp(effect.param2, 0.0, 1.0));
    } else if (effect.type == QStringLiteral("directional_blur")) {
        directionalBlur(image, std::clamp(effect.param1, 0.0, 40.0), effect.param2, scale);
    } else if (effect.type == QStringLiteral("wave_warp")) {
        waveWarp(image, std::clamp(effect.param1, 0.0, 60.0), std::clamp(effect.param2, 1.0, 20.0), scale);
    } else if (effect.type == QStringLiteral("pinch_bulge")) {
        pinchBulge(image, std::clamp(effect.param1, -1.0, 1.0), std::clamp(effect.param2, 0.1, 1.0));
    } else if (effect.type == QStringLiteral("noise_grain")) {
        noiseGrain(image, std::clamp(effect.param1, 0.0, 1.0), effect.param2 >= 0.5);
    } else if (effect.type == QStringLiteral("perspective_tilt")) {
        perspectiveTilt(image, std::clamp(effect.param1, -1.0, 1.0), std::clamp(effect.param2, -1.0, 1.0));
    } else if (effect.type == QStringLiteral("oscillate_shift")) {
        oscillateShift(image, std::clamp(effect.param1, -200.0, 200.0), std::clamp(effect.param2, -200.0, 200.0), scale);
    } else if (effect.type == QStringLiteral("mirror_repeat")) {
        mirrorRepeat(image, effect.param1 >= 0.5, effect.param2 >= 0.5);
    } else if (effect.type == QStringLiteral("chroma_key")) {
        chromaKey(image, effect.param1, std::clamp(effect.param2, 0.05, 0.6));
    } else if (effect.type == QStringLiteral("alpha_fade")) {
        alphaFade(image, std::clamp(effect.param1, 0.0, 1.0), std::clamp(effect.param2, 0.0, 1.0));
    } else if (effect.type == QStringLiteral("outline_highlight")) {
        outlineHighlight(image, std::clamp(effect.param1, 0.0, 1.0), std::clamp(effect.param2, 1.0, 10.0), scale);
    } else if (effect.type == QStringLiteral("pixelate")) {
        pixelate(image, std::clamp(effect.param1, 2.0, 64.0), std::clamp(effect.param2, 0.0, 1.0), scale);
    } else if (effect.type == QStringLiteral("rgb_split")) {
        rgbSplit(image, std::clamp(effect.param1, 0.0, 40.0), effect.param2, scale);
    } else if (effect.type == QStringLiteral("posterize")) {
        posterize(image, effect.param1, std::clamp(effect.param2, 0.0, 1.0));
    } else if (effect.type == QStringLiteral("oscillate")) {
        oscillateMotion(image, effect.param1, std::clamp(effect.param2, 0.1, 10.0), std::clamp(effect.param3, 0.0, 200.0), effect.param4, scale, timeSec);
    } else if (effect.type == QStringLiteral("swing")) {
        swingMotion(image, std::clamp(effect.param1, 0.1, 10.0), std::clamp(effect.param2, -90.0, 90.0), std::clamp(effect.param3, -90.0, 90.0), effect.param4, timeSec);
    } else if (effect.type == QStringLiteral("zoom_blur")) {
        zoomBlur(image, effect.param1, effect.param2, effect.param3, static_cast<int>(std::lround(effect.param4)));
    } else if (effect.type == QStringLiteral("glow")) {
        coloredGlow(image, effect.param1, effect.param2, effect.param3, effect.colorParam, scale);
    } else if (effect.type == QStringLiteral("turbulent_displace")) {
        turbulentDisplace(image, effect.param1, effect.param2, effect.param3, static_cast<int>(std::lround(effect.param4)), scale, timeSec);
    } else if (effect.type == QStringLiteral("wipe")) {
        linearWipe(image, effect.param1, effect.param2, effect.param3, effect.param4 >= 0.5);
    } else if (effect.type == QStringLiteral("colorize")) {
        colorizeTint(image, effect.param1, effect.param2 >= 0.5, effect.colorParam);
    }
}

void runEffectStack(QImage& image, const std::vector<LayerEffect>& effects, double scale, double timeSec) {
    const bool allowGpu = cernia::render::isGpuEffectsEnabled();
    std::vector<LayerEffect> gpuBatch;
    auto flushGpuBatch = [&]() {
        if (gpuBatch.empty()) return;
        if (!allowGpu || !cernia::render::runGpuEffectBatch(image, gpuBatch, scale, timeSec)) {
            for (const LayerEffect& fx : gpuBatch) {
                runSingleEffectCpu(image, fx, scale, timeSec);
            }
        }
        gpuBatch.clear();
    };

    for (const LayerEffect& effect : effects) {
        if (!effect.enabled) continue;
        if (allowGpu && cernia::render::isEffectGpuSupported(effect.type)) {
            gpuBatch.push_back(effect);
        } else {
            flushGpuBatch();
            runSingleEffectCpu(image, effect, scale, timeSec);
        }
    }
    flushGpuBatch();
}

}

const std::vector<EffectCategoryMeta>& allEffectCategories() {
    static const std::vector<EffectCategoryMeta> categories = {
        { QStringLiteral("color_light"), QStringLiteral("Color & Light"),
          QStringLiteral("Exposure tone and color inversion"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_color_light.svg") },
        { QStringLiteral("drawing_edge"), QStringLiteral("Drawing & Edge"),
          QStringLiteral("Edge detection and glowing contours"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_drawing_edge.svg") },
        { QStringLiteral("blur"), QStringLiteral("Blur"),
          QStringLiteral("Soft Gaussian and directional blur"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_blur.svg") },
        { QStringLiteral("distortion"), QStringLiteral("Distortion / Warp"),
          QStringLiteral("Tiles wave and radial warps"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_distortion.svg") },
        { QStringLiteral("procedural"), QStringLiteral("Procedural"),
          QStringLiteral("Generated grain and pattern noise"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_procedural.svg") },
        { QStringLiteral("3d"), QStringLiteral("3D"),
          QStringLiteral("Perspective tilt and depth warp"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_3d.svg") },
        { QStringLiteral("move_transform"), QStringLiteral("Move / Transform"),
          QStringLiteral("Shift and offset transforms"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_move_transform.svg") },
        { QStringLiteral("repeat"), QStringLiteral("Repeat"),
          QStringLiteral("Mirror and kaleidoscope repeats"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_repeat.svg") },
        { QStringLiteral("matte_mask"), QStringLiteral("Matte / Mask / Key"),
          QStringLiteral("Vignette mattes and chroma key"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_matte_mask.svg") },
        { QStringLiteral("opacity"), QStringLiteral("Opacity / Visibility"),
          QStringLiteral("Alpha fade and luma key"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_opacity.svg") },
        { QStringLiteral("text"), QStringLiteral("Text"),
          QStringLiteral("Typography outline highlight"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_text.svg") },
        { QStringLiteral("other"), QStringLiteral("Other"),
          QStringLiteral("Pixelate RGB split and posterize"), QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_other.svg") }
    };
    return categories;
}

const std::vector<EffectMeta>& allEffectCatalog() {
    const auto p = [](const QString& label,
                      double minVal,
                      double maxVal,
                      double defaultVal,
                      double stepSize = 0.0,
                      double displayMultiplier = 1.0,
                      int decimals = 0,
                      const QString& suffix = {},
                      bool centeredZero = false,
                      bool isToggle = false) {
        EffectParamMeta meta;
        meta.label = label;
        meta.minVal = minVal;
        meta.maxVal = maxVal;
        meta.defaultVal = defaultVal;
        meta.stepSize = stepSize;
        meta.displayMultiplier = displayMultiplier;
        meta.decimals = decimals;
        meta.suffix = suffix;
        meta.centeredZero = centeredZero;
        meta.isToggle = isToggle;
        return meta;
    };
    static const std::vector<EffectMeta> catalog = {
        { QStringLiteral("brightness_contrast"), QStringLiteral("Brightness / Contrast"),
          QStringLiteral("color_light"), QStringLiteral("Adjust brightness and contrast"),
          p(QStringLiteral("Brightness"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true),
          true, p(QStringLiteral("Contrast"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true) },
        { QStringLiteral("hue_saturation"), QStringLiteral("Hue / Saturation"),
          QStringLiteral("color_light"), QStringLiteral("Rotate hue and boost saturation"),
          p(QStringLiteral("Hue"), -180.0, 180.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0"), true),
          true, p(QStringLiteral("Saturation"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true) },
        { QStringLiteral("exposure_gamma"), QStringLiteral("Exposure / Gamma"),
          QStringLiteral("color_light"), QStringLiteral("Photographic exposure and gamma curve"),
          p(QStringLiteral("Exposure"), -2.0, 2.0, 0.4, 0.0, 1.0, 2, QStringLiteral(" EV"), true),
          true, p(QStringLiteral("Gamma"), 0.2, 3.0, 1.0, 0.0, 1.0, 2) },
        { QStringLiteral("invert_color"), QStringLiteral("Invert Color"),
          QStringLiteral("color_light"), QStringLiteral("Invert colors with luma preservation"),
          p(QStringLiteral("Strength"), 0.0, 1.0, 1.0, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Preserve Luma"), 0.0, 1.0, 0.0, 1.0, 100.0, 0, {}, false, true) },
        { QStringLiteral("edge_glow"), QStringLiteral("Edge Glow"),
          QStringLiteral("drawing_edge"), QStringLiteral("Detect edges and blend a bright glow"),
          p(QStringLiteral("Strength"), 0.0, 2.0, 1.0, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Threshold"), 0.0, 1.0, 0.2, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("gaussian_blur"), QStringLiteral("Gaussian Blur"),
          QStringLiteral("blur"), QStringLiteral("Soft blur with adjustable radius"),
          p(QStringLiteral("Radius"), 0.0, 40.0, 8.0, 0.0, 1.0, 0, QStringLiteral("px")),
          false, {} },
        { QStringLiteral("directional_blur"), QStringLiteral("Directional Blur"),
          QStringLiteral("blur"), QStringLiteral("Streak blur along a chosen angle"),
          p(QStringLiteral("Length"), 0.0, 40.0, 12.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Angle"), 0.0, 360.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")) },
        { QStringLiteral("motion_blur"), QStringLiteral("Motion Blur"),
          QStringLiteral("blur"), QStringLiteral("Velocity-based shutter blur from keyframe motion"),
          p(QStringLiteral("Tune"), 0.0, 4.0, 1.0, 0.05, 1.0, 2, QStringLiteral("x")),
          true, p(QStringLiteral("Samples"), 4.0, 16.0, 8.0, 2.0, 1.0, 0) },
        { QStringLiteral("tiles"), QStringLiteral("Tiles / Mirror"),
          QStringLiteral("distortion"), QStringLiteral("Tile and mirror the frame crop"),
          p(QStringLiteral("Crop"), 1.0, 4.0, 1.5, 0.0, 1.0, 2, QStringLiteral("x")),
          true, p(QStringLiteral("Mirror"), 0.0, 1.0, 1.0, 1.0, 100.0, 0, {}, false, true) },
        { QStringLiteral("wave_warp"), QStringLiteral("Wave Warp"),
          QStringLiteral("distortion"), QStringLiteral("Sinusoidal horizontal wave displacement"),
          p(QStringLiteral("Amplitude"), 0.0, 60.0, 16.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Frequency"), 1.0, 20.0, 4.0, 0.0, 1.0, 1) },
        { QStringLiteral("pinch_bulge"), QStringLiteral("Pinch / Bulge"),
          QStringLiteral("distortion"), QStringLiteral("Radial bulge or pinch warp"),
          p(QStringLiteral("Strength"), -1.0, 1.0, 0.45, 0.0, 100.0, 0, QStringLiteral("%"), true),
          true, p(QStringLiteral("Radius"), 0.1, 1.0, 0.7, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("noise_grain"), QStringLiteral("Noise Grain"),
          QStringLiteral("procedural"), QStringLiteral("Deterministic film grain noise"),
          p(QStringLiteral("Amount"), 0.0, 1.0, 0.25, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Monochrome"), 0.0, 1.0, 1.0, 1.0, 100.0, 0, {}, false, true) },
        { QStringLiteral("perspective_tilt"), QStringLiteral("Perspective Tilt"),
          QStringLiteral("3d"), QStringLiteral("Trapezoid perspective warp"),
          p(QStringLiteral("Tilt X"), -1.0, 1.0, 0.35, 0.0, 100.0, 0, QStringLiteral("%"), true),
          true, p(QStringLiteral("Tilt Y"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true) },
        { QStringLiteral("oscillate_shift"), QStringLiteral("Oscillate Shift"),
          QStringLiteral("move_transform"), QStringLiteral("Offset pixels with wrapping"),
          p(QStringLiteral("Shift X"), -200.0, 200.0, 24.0, 0.0, 1.0, 0, QStringLiteral("px"), true),
          true, p(QStringLiteral("Shift Y"), -200.0, 200.0, 0.0, 0.0, 1.0, 0, QStringLiteral("px"), true) },
        { QStringLiteral("mirror_repeat"), QStringLiteral("Mirror Repeat"),
          QStringLiteral("repeat"), QStringLiteral("Kaleidoscope half mirror repeat"),
          p(QStringLiteral("Mirror H"), 0.0, 1.0, 1.0, 1.0, 100.0, 0, {}, false, true),
          true, p(QStringLiteral("Mirror V"), 0.0, 1.0, 0.0, 1.0, 100.0, 0, {}, false, true) },
        { QStringLiteral("vignette"), QStringLiteral("Vignette"),
          QStringLiteral("matte_mask"), QStringLiteral("Darken the frame edges"),
          p(QStringLiteral("Size"), 0.1, 1.0, 0.65, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Strength"), 0.0, 1.0, 0.5, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("chroma_key"), QStringLiteral("Chroma Key"),
          QStringLiteral("matte_mask"), QStringLiteral("Key out a target hue with soft edge"),
          p(QStringLiteral("Target Hue"), 0.0, 360.0, 120.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")),
          true, p(QStringLiteral("Tolerance"), 0.05, 0.6, 0.22, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("alpha_fade"), QStringLiteral("Alpha Fade"),
          QStringLiteral("opacity"), QStringLiteral("Scale opacity and key by luminance"),
          p(QStringLiteral("Opacity"), 0.0, 1.0, 0.5, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Luma Key"), 0.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("outline_highlight"), QStringLiteral("Outline Highlight"),
          QStringLiteral("text"), QStringLiteral("Add a crisp highlight on alpha contours"),
          p(QStringLiteral("Strength"), 0.0, 1.0, 0.75, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Width"), 1.0, 10.0, 3.0, 0.0, 1.0, 0, QStringLiteral("px")) },
        { QStringLiteral("pixelate"), QStringLiteral("Pixelate"),
          QStringLiteral("other"), QStringLiteral("Average pixels into square blocks"),
          p(QStringLiteral("Block Size"), 2.0, 64.0, 12.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Mix"), 0.0, 1.0, 1.0, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("rgb_split"), QStringLiteral("RGB Split"),
          QStringLiteral("other"), QStringLiteral("Chromatic aberration channel offset"),
          p(QStringLiteral("Shift"), 0.0, 40.0, 8.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Angle"), 0.0, 360.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")) },
        { QStringLiteral("posterize"), QStringLiteral("Posterize"),
          QStringLiteral("other"), QStringLiteral("Reduce color levels for banding"),
          p(QStringLiteral("Levels"), 2.0, 16.0, 5.0, 1.0, 1.0, 0),
          true, p(QStringLiteral("Mix"), 0.0, 1.0, 1.0, 0.0, 100.0, 0, QStringLiteral("%")) },
        { QStringLiteral("oscillate"), QStringLiteral("Oscillate"),
          QStringLiteral("move_transform"), QStringLiteral("Time-driven sinusoidal motion along an angle"),
          p(QStringLiteral("Angle"), 0.0, 360.0, 45.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")),
          true, p(QStringLiteral("Frequency"), 0.1, 10.0, 2.0, 0.1, 1.0, 1, QStringLiteral(" Hz")),
          true, p(QStringLiteral("Magnitude"), 0.0, 200.0, 32.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Phase"), 0.0, 360.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")),
          false, {}, QStringLiteral("#ffffff"), true },
        { QStringLiteral("swing"), QStringLiteral("Swing"),
          QStringLiteral("move_transform"), QStringLiteral("Time-driven pendulum rotation swing"),
          p(QStringLiteral("Frequency"), 0.1, 10.0, 1.5, 0.1, 1.0, 1, QStringLiteral(" Hz")),
          true, p(QStringLiteral("Angle 1"), -90.0, 90.0, -15.0, 0.0, 1.0, 0, QStringLiteral("\u00B0"), true),
          true, p(QStringLiteral("Angle 2"), -90.0, 90.0, 15.0, 0.0, 1.0, 0, QStringLiteral("\u00B0"), true),
          true, p(QStringLiteral("Phase"), 0.0, 360.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")),
          false, {}, QStringLiteral("#ffffff"), true },
        { QStringLiteral("zoom_blur"), QStringLiteral("Zoom Blur"),
          QStringLiteral("blur"), QStringLiteral("Radial zoom streak blur from center point"),
          p(QStringLiteral("Strength"), 0.0, 1.0, 0.35, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Center X"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true),
          true, p(QStringLiteral("Center Y"), -1.0, 1.0, 0.0, 0.0, 100.0, 0, QStringLiteral("%"), true),
          true, p(QStringLiteral("Samples"), 4.0, 16.0, 10.0, 2.0, 1.0, 0),
          false, {}, QStringLiteral("#ffffff"), false },
        { QStringLiteral("glow"), QStringLiteral("Glow"),
          QStringLiteral("color_light"), QStringLiteral("Colored bright bloom outer glow"),
          p(QStringLiteral("Radius"), 1.0, 40.0, 14.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Intensity"), 0.0, 2.0, 1.0, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Threshold"), 0.0, 1.0, 0.45, 0.0, 100.0, 0, QStringLiteral("%")),
          false, {},
          true, QStringLiteral("Glow Color"), QStringLiteral("#ffffff"), false },
        { QStringLiteral("turbulent_displace"), QStringLiteral("Turbulent Displace"),
          QStringLiteral("distortion"), QStringLiteral("Animated organic turbulent noise warp"),
          p(QStringLiteral("Strength"), 0.0, 80.0, 18.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Scale"), 10.0, 200.0, 48.0, 0.0, 1.0, 0, QStringLiteral("px")),
          true, p(QStringLiteral("Evolution"), 0.0, 10.0, 1.0, 0.1, 1.0, 1),
          true, p(QStringLiteral("Octaves"), 1.0, 3.0, 2.0, 1.0, 1.0, 0),
          false, {}, QStringLiteral("#ffffff"), true },
        { QStringLiteral("wipe"), QStringLiteral("Wipe"),
          QStringLiteral("matte_mask"), QStringLiteral("Angled linear alpha wipe with soft feather"),
          p(QStringLiteral("Progress"), 0.0, 1.0, 0.5, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Angle"), 0.0, 360.0, 0.0, 0.0, 1.0, 0, QStringLiteral("\u00B0")),
          true, p(QStringLiteral("Feather"), 0.0, 0.5, 0.08, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Invert"), 0.0, 1.0, 0.0, 1.0, 100.0, 0, {}, false, true),
          false, {}, QStringLiteral("#ffffff"), false },
        { QStringLiteral("colorize"), QStringLiteral("Colorize"),
          QStringLiteral("color_light"), QStringLiteral("Tint image toward a chosen color"),
          p(QStringLiteral("Strength"), 0.0, 1.0, 0.75, 0.0, 100.0, 0, QStringLiteral("%")),
          true, p(QStringLiteral("Preserve Luma"), 0.0, 1.0, 1.0, 1.0, 100.0, 0, {}, false, true),
          false, {}, false, {},
          true, QStringLiteral("Tint Color"), QStringLiteral("#3b82f6"), false }
    };
    return catalog;
}

const EffectMeta* findEffectMeta(const QString& type) {
    for (const EffectMeta& meta : allEffectCatalog()) {
        if (meta.type == type) return &meta;
    }
    return nullptr;
}

LayerEffect makeDefaultLayerEffect(int id, const QString& type) {
    LayerEffect effect{ id, type };
    const EffectMeta* meta = findEffectMeta(type);
    if (!meta) return effect;
    effect.param1 = meta->param1.defaultVal;
    effect.param2 = meta->hasParam2 ? meta->param2.defaultVal : 0.0;
    effect.param3 = meta->hasParam3 ? meta->param3.defaultVal : 0.0;
    effect.param4 = meta->hasParam4 ? meta->param4.defaultVal : 0.0;
    effect.colorParam = meta->hasColorParam ? meta->defaultColor : QStringLiteral("#ffffff");
    return effect;
}

bool hasEnabledEffects(const std::vector<LayerEffect>& effects) {
    return std::any_of(effects.begin(), effects.end(), [](const LayerEffect& effect) {
        return effect.enabled;
    });
}

bool hasTimeDrivenEffects(const std::vector<LayerEffect>& effects) {
    return std::any_of(effects.begin(), effects.end(), [](const LayerEffect& effect) {
        if (!effect.enabled) return false;
        const EffectMeta* meta = findEffectMeta(effect.type);
        return meta && meta->timeDriven;
    });
}

QImage applyLayerEffects(const QImage& input, const std::vector<LayerEffect>& effects, bool previewDownscale, double timeSec) {
    if (input.isNull() || !hasEnabledEffects(effects)) return input;

    QImage image = input.convertToFormat(QImage::Format_RGBA8888);
    double scale = 1.0;
    const bool hasBlur = std::any_of(effects.begin(), effects.end(), [](const LayerEffect& effect) {
        return effect.enabled &&
            (effect.type == QStringLiteral("gaussian_blur") ||
             effect.type == QStringLiteral("directional_blur") ||
             effect.type == QStringLiteral("glow"));
    });
    if (previewDownscale && hasBlur && (image.width() > 960 || image.height() > 540)) {
        const int originalWidth = image.width();
        const int originalHeight = image.height();
        image = image.scaled(960, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scale = std::min(
            static_cast<double>(image.width()) / originalWidth,
            static_cast<double>(image.height()) / originalHeight);
    }

    runEffectStack(image, effects, scale, timeSec);
    return image;
}

QImage applyLayerEffectsScaled(const QImage& input, const std::vector<LayerEffect>& effects, double previewScale, double timeSec) {
    if (input.isNull() || !hasEnabledEffects(effects)) return input;

    QImage image = input.convertToFormat(QImage::Format_RGBA8888);
    double scale = 1.0;
    if (previewScale > 0.0 && previewScale < 0.99) {
        const int targetW = std::max(16, static_cast<int>(std::lround(image.width() * previewScale)));
        const int targetH = std::max(16, static_cast<int>(std::lround(image.height() * previewScale)));
        const Qt::TransformationMode mode = previewScale <= 0.3
            ? Qt::FastTransformation
            : Qt::SmoothTransformation;
        image = image.scaled(targetW, targetH, Qt::IgnoreAspectRatio, mode);
        scale = previewScale;
    }

    runEffectStack(image, effects, scale, timeSec);
    return image;
}

QImage applyMotionBlurVelocity(
    const QImage& input,
    double tune,
    int samples,
    const MotionBlurVelocity& velocity) {
    if (input.isNull()) return input;
    const double strength = std::clamp(tune, 0.0, 4.0);
    if (strength <= 0.001) return input;

    const double dx = std::clamp(velocity.dx * strength, -120.0, 120.0);
    const double dy = std::clamp(velocity.dy * strength, -120.0, 120.0);
    const double dRotRad = qDegreesToRadians(std::clamp(velocity.dRotDeg * strength, -45.0, 45.0));
    const double dScale = std::clamp(velocity.dScale * strength, -0.5, 0.5);
    const double motionMag = std::hypot(dx, dy) + std::abs(dRotRad) * std::max(input.width(), input.height()) * 0.25 +
        std::abs(dScale) * std::max(input.width(), input.height()) * 0.25;
    if (motionMag < 0.5) return input;

    const QImage src = input.convertToFormat(QImage::Format_RGBA8888);
    const int width = src.width();
    const int height = src.height();
    const int count = std::clamp(samples, 4, 16);
    if (cernia::render::isGpuEffectsEnabled()) {
        QImage gpuOut = src.copy();
        if (cernia::render::runGpuMotionBlur(gpuOut, dx, dy, dRotRad, dScale, count)) {
            return gpuOut;
        }
    }
    const double cx = (width - 1) * 0.5;
    const double cy = (height - 1) * 0.5;

    struct SampleStep {
        double cosA;
        double sinA;
        double invScale;
        double shiftX;
        double shiftY;
    };
    std::vector<SampleStep> steps;
    steps.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double u = count > 1 ? (static_cast<double>(i) / (count - 1) - 0.5) : 0.0;
        const double a = -dRotRad * u;
        const double sc = std::clamp(1.0 + dScale * u, 0.5, 2.0);
        steps.push_back(SampleStep{
            std::cos(a),
            std::sin(a),
            1.0 / sc,
            -dx * u,
            -dy * u
        });
    }

    QImage out(width, height, QImage::Format_RGBA8888);
    const uchar* srcBits = src.constBits();
    const int srcBpl = src.bytesPerLine();
    uchar* outBits = out.bits();
    const int outBpl = out.bytesPerLine();
    const double invCount = 1.0 / static_cast<double>(count);

    parallelForRows(height, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = outBits + static_cast<size_t>(y) * outBpl;
            const double ry = y - cy;
            for (int x = 0; x < width; ++x) {
                const double rx = x - cx;
                double accR = 0.0;
                double accG = 0.0;
                double accB = 0.0;
                double accA = 0.0;
                for (const auto& s : steps) {
                    const double sx = cx + (rx * s.cosA - ry * s.sinA) * s.invScale + s.shiftX;
                    const double sy = cy + (rx * s.sinA + ry * s.cosA) * s.invScale + s.shiftY;
                    const int ix = std::clamp(static_cast<int>(std::lround(sx)), 0, width - 1);
                    const int iy = std::clamp(static_cast<int>(std::lround(sy)), 0, height - 1);
                    const uchar* p = srcBits + static_cast<size_t>(iy) * srcBpl + ix * 4;
                    accR += p[0];
                    accG += p[1];
                    accB += p[2];
                    accA += p[3];
                }
                uchar* dp = dstRow + x * 4;
                dp[0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(accR * invCount)), 0, 255));
                dp[1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(accG * invCount)), 0, 255));
                dp[2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(accB * invCount)), 0, 255));
                dp[3] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(accA * invCount)), 0, 255));
            }
        }
    });
    return out;
}

namespace {

QBrush makeRasterGradient(
    const QString& type,
    const QRectF& rect,
    const QString& color1,
    const QString& color2,
    double angle) {
    const QColor c1(color1);
    const QColor c2(color2);
    if (type == QStringLiteral("radial")) {
        QRadialGradient gradient(rect.center(), std::max(rect.width(), rect.height()) * 0.5);
        gradient.setColorAt(0.0, c1);
        gradient.setColorAt(1.0, c2);
        return QBrush(gradient);
    }
    const double rad = qDegreesToRadians(angle);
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

}

bool hasActiveRasterStyle(const LayerStyleSpec& style) {
    return style.fillMode != QStringLiteral("default") ||
        (style.strokeEnabled && style.strokeWidth > 0) ||
        (style.borderEnabled && style.borderWidth > 0) ||
        style.shadowEnabled;
}

StyledImageResult applyRasterLayerStyle(const QImage& input, const LayerStyleSpec& style) {
    if (input.isNull() || !hasActiveRasterStyle(style)) {
        return { input, 1.0 };
    }

    QImage base = input.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    if (style.fillMode == QStringLiteral("none")) {
        base.fill(Qt::transparent);
    } else if (style.fillMode == QStringLiteral("solid")) {
        QPainter p(&base);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(base.rect(), QColor(style.fillColor));
    } else if (style.fillMode == QStringLiteral("gradient")) {
        QPainter p(&base);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(
            base.rect(),
            makeRasterGradient(
                style.fillGradientType,
                QRectF(base.rect()),
                style.fillColor,
                style.fillColor2,
                style.fillGradientAngle));
    }

    const int inW = base.width();
    const int inH = base.height();
    int reqPad = 0;
    if (style.strokeEnabled && style.strokeStyle == QStringLiteral("offset_square")) {
        reqPad = std::max(reqPad, std::max(6, style.strokeWidth) + style.strokeWidth + 4);
    }
    if (style.borderEnabled && style.borderAlign != QStringLiteral("inside")) {
        reqPad = std::max(reqPad, style.borderWidth + 2);
    }
    if (style.shadowEnabled) {
        const int shadowMargin =
            std::clamp(style.shadowBlur, 0, 32) +
            static_cast<int>(std::ceil(std::max(std::abs(style.shadowOffsetX), std::abs(style.shadowOffsetY)))) + 2;
        reqPad = std::max(reqPad, shadowMargin);
    }
    reqPad = std::clamp(reqPad, 0, 96);

    int outW = inW;
    int outH = inH;
    int padX = 0;
    int padY = 0;
    double scaleFactor = 1.0;
    if (reqPad > 0) {
        const double scale = 1.0 + (2.0 * reqPad) / std::max(1, std::min(inW, inH));
        outW = static_cast<int>(std::lround(inW * scale));
        outH = static_cast<int>(std::lround(inH * scale));
        padX = (outW - inW) / 2;
        padY = (outH - inH) / 2;
        scaleFactor = static_cast<double>(outW) / static_cast<double>(inW);
    }

    QImage out(outW, outH, QImage::Format_RGBA8888_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (style.shadowEnabled && style.shadowAlpha > 0.001) {
        QImage mask(base.size(), QImage::Format_RGBA8888);
        uchar* maskBits = mask.bits();
        const int maskBpl = mask.bytesPerLine();
        parallelForRows(inH, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const uchar* src = base.constScanLine(y);
                uchar* dst = maskBits + static_cast<size_t>(y) * maskBpl;
                for (int x = 0; x < inW; ++x) {
                    dst[x * 4 + 0] = 255;
                    dst[x * 4 + 1] = 255;
                    dst[x * 4 + 2] = 255;
                    dst[x * 4 + 3] = src[x * 4 + 3];
                }
            }
        });
        const int radius = std::clamp(style.shadowBlur, 0, 32);
        if (radius > 0) gaussianBlur(mask, radius);
        const QColor shadowColor(style.shadowColor);
        const int effectiveAlpha = std::clamp(
            static_cast<int>(std::lround(
                shadowColor.alphaF() * std::clamp(style.shadowAlpha, 0.0, 1.0) * 255.0)),
            0,
            255);
        QImage shadow(inW, inH, QImage::Format_RGBA8888_Premultiplied);
        shadow.fill(Qt::transparent);
        uchar* shadowBits = shadow.bits();
        const int shadowBpl = shadow.bytesPerLine();
        parallelForRows(inH, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const uchar* maskLine = mask.constScanLine(y);
                uchar* dst = shadowBits + static_cast<size_t>(y) * shadowBpl;
                for (int x = 0; x < inW; ++x) {
                    const int a = (maskLine[x * 4 + 3] * effectiveAlpha) / 255;
                    dst[x * 4 + 0] = static_cast<uchar>((shadowColor.red() * a) / 255);
                    dst[x * 4 + 1] = static_cast<uchar>((shadowColor.green() * a) / 255);
                    dst[x * 4 + 2] = static_cast<uchar>((shadowColor.blue() * a) / 255);
                    dst[x * 4 + 3] = static_cast<uchar>(a);
                }
            }
        });
        painter.drawImage(
            QPointF(padX + style.shadowOffsetX, padY + style.shadowOffsetY),
            shadow);
    }

    painter.drawImage(padX, padY, base);

    const QRectF contentRect(padX, padY, inW, inH);
    if (style.strokeEnabled && style.strokeWidth > 0) {
        const double sw = static_cast<double>(style.strokeWidth);
        QPen pen(QColor(style.strokeColor), sw);
        pen.setJoinStyle(Qt::MiterJoin);
        if (style.strokeStyle == QStringLiteral("round")) {
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            const double radius = std::clamp(std::min(inW, inH) * 0.06, 6.0, 28.0);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(contentRect.adjusted(sw * 0.5, sw * 0.5, -sw * 0.5, -sw * 0.5), radius, radius);
        } else if (style.strokeStyle == QStringLiteral("offset_square")) {
            const double gap = std::max(6.0, sw * 0.75) + sw * 0.5;
            pen.setCapStyle(Qt::SquareCap);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(contentRect.adjusted(-gap, -gap, gap, gap));
        } else {
            pen.setCapStyle(Qt::SquareCap);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(contentRect.adjusted(sw * 0.5, sw * 0.5, -sw * 0.5, -sw * 0.5));
        }
    }

    if (style.borderEnabled && style.borderWidth > 0) {
        const double bw = static_cast<double>(style.borderWidth);
        QPen pen(QColor(style.borderColor), bw, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        QRectF rect = contentRect;
        if (style.borderAlign == QStringLiteral("inside")) {
            rect = contentRect.adjusted(bw * 0.5, bw * 0.5, -bw * 0.5, -bw * 0.5);
        } else if (style.borderAlign == QStringLiteral("outside")) {
            rect = contentRect.adjusted(-bw * 0.5, -bw * 0.5, bw * 0.5, bw * 0.5);
        }
        painter.drawRect(rect);
    }

    return { out, scaleFactor };
}

}

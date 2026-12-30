#include "media/EffectCatalogInternal.h"
#include "media/ParallelRows.h"

#include <QColor>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cernia::media::detail {
namespace {

inline uchar clampU8(double v) {
    return static_cast<uchar>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
}

inline double lumaOf(const uchar* p) {
    return (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
}

inline uint32_t hash2i(int x, int y, int seed = 0) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u +
                 static_cast<uint32_t>(y) * 668265263u +
                 static_cast<uint32_t>(seed) * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline double hash01(int x, int y, int seed = 0) {
    return static_cast<double>(hash2i(x, y, seed) & 0xFFFFu) / 65535.0;
}

inline QColor safeColor(const QString& hex, const QColor& fallback) {
    QColor c(hex);
    return c.isValid() ? c : fallback;
}

void computeAlphaDistanceField(const QImage& src, int maxDist, std::vector<float>& outOutside, std::vector<float>& outInside) {
    const int w = src.width();
    const int h = src.height();
    const int total = w * h;
    const float inf = static_cast<float>(maxDist + 2);
    outOutside.assign(static_cast<size_t>(total), inf);
    outInside.assign(static_cast<size_t>(total), inf);
    const uchar* bits = src.constBits();
    const int bpl = src.bytesPerLine();
    for (int y = 0; y < h; ++y) {
        const uchar* row = bits + static_cast<size_t>(y) * bpl;
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            if (row[x * 4 + 3] >= 128) outOutside[idx] = 0.0f;
            else outInside[idx] = 0.0f;
        }
    }
    auto chamfer = [w, h](std::vector<float>& d) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                float v = d[idx];
                if (x > 0) v = std::min(v, d[idx - 1] + 1.0f);
                if (y > 0) v = std::min(v, d[idx - w] + 1.0f);
                if (x > 0 && y > 0) v = std::min(v, d[idx - w - 1] + 1.414f);
                if (x + 1 < w && y > 0) v = std::min(v, d[idx - w + 1] + 1.414f);
                d[idx] = v;
            }
        }
        for (int y = h - 1; y >= 0; --y) {
            for (int x = w - 1; x >= 0; --x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                float v = d[idx];
                if (x + 1 < w) v = std::min(v, d[idx + 1] + 1.0f);
                if (y + 1 < h) v = std::min(v, d[idx + w] + 1.0f);
                if (x + 1 < w && y + 1 < h) v = std::min(v, d[idx + w + 1] + 1.414f);
                if (x > 0 && y + 1 < h) v = std::min(v, d[idx + w - 1] + 1.414f);
                d[idx] = v;
            }
        }
    };
    chamfer(outOutside);
    chamfer(outInside);
}

void applyLongShadow(QImage& img, double lengthPx, double angleDeg, double opacity, const QString& colorHex, double scale) {
    const int steps = std::clamp(static_cast<int>(std::lround(lengthPx * scale)), 1, 90);
    const double op = std::clamp(opacity, 0.0, 1.0);
    if (op <= 0.001) return;
    const QColor sc = safeColor(colorHex, QColor(124, 58, 237));
    const double rad = qDegreesToRadians(angleDeg);
    const double dx = -std::cos(rad);
    const double dy = -std::sin(rad);
    const int w = img.width();
    const int h = img.height();
    QImage out = img.copy();
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                uchar* dp = dstRow + x * 4;
                if (dp[3] >= 250) continue;
                double hitFade = 0.0;
                for (int s = 1; s <= steps; ++s) {
                    const int sx = static_cast<int>(std::lround(x + dx * s));
                    const int sy = static_cast<int>(std::lround(y + dy * s));
                    if (sx < 0 || sx >= w || sy < 0 || sy >= h) break;
                    const uchar sa = srcBits[static_cast<size_t>(sy) * srcBpl + sx * 4 + 3];
                    if (sa > 40) {
                        hitFade = (sa / 255.0) * (1.0 - static_cast<double>(s) / (steps + 1)) * op;
                        break;
                    }
                }
                if (hitFade > 0.001) {
                    const double fa = dp[3] / 255.0;
                    const double outA = fa + hitFade * (1.0 - fa);
                    if (outA > 1e-4) {
                        dp[0] = clampU8((dp[0] * fa + sc.red() * hitFade * (1.0 - fa)) / outA);
                        dp[1] = clampU8((dp[1] * fa + sc.green() * hitFade * (1.0 - fa)) / outA);
                        dp[2] = clampU8((dp[2] * fa + sc.blue() * hitFade * (1.0 - fa)) / outA);
                        dp[3] = clampU8(outA * 255.0);
                    }
                }
            }
        }
    });
    img = std::move(out);
}

void applyRadialShadow(QImage& img, double lengthNorm, double cxNorm, double cyNorm, const QString& colorHex) {
    const double len = std::clamp(lengthNorm, 0.0, 1.0);
    if (len <= 0.001) return;
    const QColor sc = safeColor(colorHex, QColor(168, 85, 247));
    const int w = img.width();
    const int h = img.height();
    const double cx = (w - 1) * (0.5 + std::clamp(cxNorm, -1.0, 1.0) * 0.5);
    const double cy = (h - 1) * (0.5 + std::clamp(cyNorm, -1.0, 1.0) * 0.5);
    const int samples = 18;
    QImage out = img.copy();
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                uchar* dp = dstRow + x * 4;
                if (dp[3] >= 250) continue;
                double acc = 0.0;
                for (int i = 1; i <= samples; ++i) {
                    const double t = static_cast<double>(i) / samples * len * 0.65;
                    const int sx = std::clamp(static_cast<int>(std::lround(cx + (x - cx) * (1.0 - t))), 0, w - 1);
                    const int sy = std::clamp(static_cast<int>(std::lround(cy + (y - cy) * (1.0 - t))), 0, h - 1);
                    const double sa = srcBits[static_cast<size_t>(sy) * srcBpl + sx * 4 + 3] / 255.0;
                    acc = std::max(acc, sa * (1.0 - static_cast<double>(i) / (samples + 1)));
                }
                if (acc > 0.002) {
                    const double fa = dp[3] / 255.0;
                    const double outA = fa + acc * 0.85 * (1.0 - fa);
                    dp[0] = clampU8((dp[0] * fa + sc.red() * acc * 0.85 * (1.0 - fa)) / std::max(1e-4, outA));
                    dp[1] = clampU8((dp[1] * fa + sc.green() * acc * 0.85 * (1.0 - fa)) / std::max(1e-4, outA));
                    dp[2] = clampU8((dp[2] * fa + sc.blue() * acc * 0.85 * (1.0 - fa)) / std::max(1e-4, outA));
                    dp[3] = clampU8(outA * 255.0);
                }
            }
        }
    });
    img = std::move(out);
}

void applyPaletteMap(QImage& img, int preset, double strength, double shift) {
    static const std::array<std::array<std::array<int, 3>, 5>, 6> kPalettes = {{
        {{ {18, 12, 42}, {108, 36, 150}, {236, 72, 153}, {251, 146, 60}, {254, 240, 138} }},
        {{ {12, 24, 48}, {14, 116, 144}, {34, 211, 238}, {167, 243, 208}, {248, 250, 252} }},
        {{ {24, 16, 12}, {120, 53, 15}, {217, 119, 6}, {252, 211, 77}, {255, 251, 235} }},
        {{ {15, 23, 42}, {67, 56, 202}, {168, 85, 247}, {244, 114, 182}, {253, 224, 71} }},
        {{ {9, 32, 24}, {21, 128, 61}, {74, 222, 128}, {190, 242, 100}, {254, 249, 195} }},
        {{ {15, 15, 20}, {185, 28, 28}, {239, 68, 68}, {252, 165, 165}, {255, 255, 255} }}
    }};
    const auto& pal = kPalettes[static_cast<size_t>(std::clamp(preset, 0, 5))];
    const double mix = std::clamp(strength, 0.0, 1.0);
    const int w = img.width();
    const int h = img.height();
    uchar* bits = img.bits();
    const int bpl = img.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* row = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < w; ++x) {
                uchar* p = row + x * 4;
                double t = std::fmod(lumaOf(p) + shift, 1.0);
                if (t < 0.0) t += 1.0;
                const double pos = t * 4.0;
                const int i0 = std::clamp(static_cast<int>(std::floor(pos)), 0, 3);
                const double f = pos - i0;
                for (int c = 0; c < 3; ++c) {
                    const double mapped = pal[static_cast<size_t>(i0)][static_cast<size_t>(c)] * (1.0 - f) +
                                          pal[static_cast<size_t>(i0 + 1)][static_cast<size_t>(c)] * f;
                    p[c] = clampU8(p[c] * (1.0 - mix) + mapped * mix);
                }
            }
        }
    });
}

void applyGradientMap(QImage& img, double strength, double mid, bool invert, const QString& colorHex) {
    const double mix = std::clamp(strength, 0.0, 1.0);
    const double m = std::clamp(mid, 0.1, 0.9);
    const QColor hi = safeColor(colorHex, QColor(245, 158, 11));
    const QColor lo(22, 14, 18);
    const int w = img.width();
    const int h = img.height();
    uchar* bits = img.bits();
    const int bpl = img.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* row = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < w; ++x) {
                uchar* p = row + x * 4;
                double t = lumaOf(p);
                if (invert) t = 1.0 - t;
                t = std::pow(std::clamp(t, 0.0, 1.0), std::log(0.5) / std::log(m));
                const double nr = lo.red() + (hi.red() - lo.red()) * t;
                const double ng = lo.green() + (hi.green() - lo.green()) * t;
                const double nb = lo.blue() + (hi.blue() - lo.blue()) * t;
                p[0] = clampU8(p[0] * (1.0 - mix) + nr * mix);
                p[1] = clampU8(p[1] * (1.0 - mix) + ng * mix);
                p[2] = clampU8(p[2] * (1.0 - mix) + nb * mix);
            }
        }
    });
}

void applyBumpMap(QImage& img, double height, double angleDeg, double specular) {
    const double rad = qDegreesToRadians(angleDeg);
    const double lx = std::cos(rad);
    const double ly = std::sin(rad);
    const double lz = 0.65;
    const double lLen = std::sqrt(lx * lx + ly * ly + lz * lz);
    const double nlx = lx / lLen, nly = ly / lLen, nlz = lz / lLen;
    const int w = img.width();
    const int h = img.height();
    QImage out = img.copy();
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int ym = std::max(0, y - 1);
            const int yp = std::min(h - 1, y + 1);
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                const int xm = std::max(0, x - 1);
                const int xp = std::min(w - 1, x + 1);
                const double gx = (lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + xp * 4) -
                                   lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + xm * 4)) * height * 4.5;
                const double gy = (lumaOf(srcBits + static_cast<size_t>(yp) * srcBpl + x * 4) -
                                   lumaOf(srcBits + static_cast<size_t>(ym) * srcBpl + x * 4)) * height * 4.5;
                const double nx = -gx, ny = -gy, nz = 1.0;
                const double inv = 1.0 / std::sqrt(nx * nx + ny * ny + nz * nz);
                const double diff = std::max(0.25, (nx * nlx + ny * nly + nz * nlz) * inv * 1.45);
                const double spec = std::pow(std::max(0.0, (nx * nlx + ny * nly + nz * (nlz + 0.5)) * inv * 0.8), 12.0) * specular * 180.0;
                const uchar* sp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                uchar* dp = dstRow + x * 4;
                dp[0] = clampU8(sp[0] * diff + spec);
                dp[1] = clampU8(sp[1] * diff + spec);
                dp[2] = clampU8(sp[2] * diff + spec);
                dp[3] = sp[3];
            }
        }
    });
    img = std::move(out);
}

void applySpectralMap(QImage& img, double phaseDeg, double cycles, double strength) {
    const double mix = std::clamp(strength, 0.0, 1.0);
    const int w = img.width();
    const int h = img.height();
    uchar* bits = img.bits();
    const int bpl = img.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* row = bits + static_cast<size_t>(y) * bpl;
            for (int x = 0; x < w; ++x) {
                uchar* p = row + x * 4;
                const double hue = std::fmod(lumaOf(p) * 360.0 * cycles + phaseDeg, 360.0);
                double r, g, b;
                hsvToRgb(hue, 0.95, 0.95, r, g, b);
                p[0] = clampU8(p[0] * (1.0 - mix) + r * 255.0 * mix);
                p[1] = clampU8(p[1] * (1.0 - mix) + g * 255.0 * mix);
                p[2] = clampU8(p[2] * (1.0 - mix) + b * 255.0 * mix);
            }
        }
    });
}

void applyHalftoneDots(QImage& img, double dotSize, double angleDeg, double contrast, const QString& colorHex, double scale) {
    const double step = std::max(3.0, dotSize * scale);
    const double rad = qDegreesToRadians(angleDeg);
    const double ca = std::cos(rad), sa = std::sin(rad);
    const QColor ink = safeColor(colorHex, QColor(30, 41, 59));
    const int w = img.width();
    const int h = img.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                const uchar* sp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                const double rx = x * ca - y * sa;
                const double ry = x * sa + y * ca;
                const double cx = (std::floor(rx / step) + 0.5) * step;
                const double cy = (std::floor(ry / step) + 0.5) * step;
                const double dist = std::hypot(rx - cx, ry - cy) / (step * 0.62);
                const double dark = std::clamp((1.0 - lumaOf(sp) - 0.5) * contrast + 0.5, 0.0, 1.0);
                const double t = std::clamp((dark - dist) * 6.0 + 0.5, 0.0, 1.0);
                uchar* dp = dstRow + x * 4;
                dp[0] = clampU8(242.0 * (1.0 - t) + ink.red() * t);
                dp[1] = clampU8(239.0 * (1.0 - t) + ink.green() * t);
                dp[2] = clampU8(232.0 * (1.0 - t) + ink.blue() * t);
                dp[3] = sp[3];
            }
        }
    });
    img = std::move(out);
}

void applyCmykHalftone(QImage& img, double dotSize, double mix, double scale) {
    const double step = std::max(3.0, dotSize * scale);
    const double angles[4] = { 15.0, 75.0, 0.0, 45.0 };
    double cs[4], sn[4];
    for (int i = 0; i < 4; ++i) {
        cs[i] = std::cos(qDegreesToRadians(angles[i]));
        sn[i] = std::sin(qDegreesToRadians(angles[i]));
    }
    const int w = img.width();
    const int h = img.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                const uchar* sp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                const double r = sp[0] / 255.0, g = sp[1] / 255.0, b = sp[2] / 255.0;
                const double k = 1.0 - std::max({ r, g, b });
                const double denom = std::max(0.05, 1.0 - k);
                const double cmyk[4] = { (1.0 - r - k) / denom, (1.0 - g - k) / denom, (1.0 - b - k) / denom, k };
                double plate[4];
                for (int i = 0; i < 4; ++i) {
                    const double rx = x * cs[i] - y * sn[i];
                    const double ry = x * sn[i] + y * cs[i];
                    const double cx = (std::floor(rx / step) + 0.5) * step;
                    const double cy = (std::floor(ry / step) + 0.5) * step;
                    const double dist = std::hypot(rx - cx, ry - cy) / (step * 0.62);
                    plate[i] = std::clamp((std::sqrt(std::clamp(cmyk[i], 0.0, 1.0)) - dist) * 5.0 + 0.5, 0.0, 1.0);
                }
                const double nr = (1.0 - plate[0]) * (1.0 - plate[3]);
                const double ng = (1.0 - plate[1]) * (1.0 - plate[3]);
                const double nb = (1.0 - plate[2]) * (1.0 - plate[3]);
                uchar* dp = dstRow + x * 4;
                dp[0] = clampU8(sp[0] * (1.0 - mix) + nr * 255.0 * mix);
                dp[1] = clampU8(sp[1] * (1.0 - mix) + ng * 255.0 * mix);
                dp[2] = clampU8(sp[2] * (1.0 - mix) + nb * 255.0 * mix);
                dp[3] = sp[3];
            }
        }
    });
    img = std::move(out);
}

void applySpinBlur(QImage& img, double angleDeg, double cxNorm, double cyNorm, int samples, bool streakMode, double intensity) {
    const double radMax = qDegreesToRadians(std::clamp(angleDeg, 0.0, 60.0));
    if (radMax < 0.002) return;
    const int count = std::clamp(samples, 4, 16);
    const int w = img.width();
    const int h = img.height();
    const double cx = (w - 1) * (0.5 + std::clamp(cxNorm, -1.0, 1.0) * 0.5);
    const double cy = (h - 1) * (0.5 + std::clamp(cyNorm, -1.0, 1.0) * 0.5);
    QImage out(w, h, QImage::Format_RGBA8888);
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    std::vector<double> cs(static_cast<size_t>(count)), sn(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double u = (static_cast<double>(i) / std::max(1, count - 1)) - 0.5;
        cs[static_cast<size_t>(i)] = std::cos(radMax * u);
        sn[static_cast<size_t>(i)] = std::sin(radMax * u);
    }
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            const double ry = y - cy;
            for (int x = 0; x < w; ++x) {
                const double rx = x - cx;
                double acc[4] = { 0, 0, 0, 0 };
                double maxRgb[3] = { 0, 0, 0 };
                for (int i = 0; i < count; ++i) {
                    const double sx = cx + rx * cs[static_cast<size_t>(i)] - ry * sn[static_cast<size_t>(i)];
                    const double sy = cy + rx * sn[static_cast<size_t>(i)] + ry * cs[static_cast<size_t>(i)];
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    for (int c = 0; c < 4; ++c) acc[c] += sp[c];
                    for (int c = 0; c < 3; ++c) maxRgb[c] = std::max(maxRgb[c], static_cast<double>(sp[c]));
                }
                uchar* dp = dstRow + x * 4;
                if (streakMode) {
                    const uchar* base = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                    for (int c = 0; c < 3; ++c) dp[c] = clampU8(std::max<double>(base[c], maxRgb[c] * intensity * 0.9));
                    dp[3] = clampU8(std::max<double>(base[3], acc[3] / count));
                } else {
                    for (int c = 0; c < 4; ++c) dp[c] = clampU8(acc[c] / count);
                }
            }
        }
    });
    img = std::move(out);
}

}

bool runExtendedEffectA(QImage& image, const LayerEffect& effect, double scale, double timeSec) {
    const QString& t = effect.type;
    const int w = image.width();
    const int h = image.height();
    if (w <= 0 || h <= 0) return false;

    if (t == QStringLiteral("long_shadow")) {
        applyLongShadow(image, effect.param1, effect.param2, effect.param3, effect.colorParam, scale);
        return true;
    }
    if (t == QStringLiteral("radial_shadow")) {
        applyRadialShadow(image, effect.param1, effect.param2, effect.param3, effect.colorParam);
        return true;
    }
    if (t == QStringLiteral("palette_map")) {
        applyPaletteMap(image, static_cast<int>(std::lround(effect.param1)), effect.param2, effect.param3);
        return true;
    }
    if (t == QStringLiteral("gradient_map")) {
        applyGradientMap(image, effect.param1, effect.param2, effect.param3 >= 0.5, effect.colorParam);
        return true;
    }
    if (t == QStringLiteral("bump_map")) {
        applyBumpMap(image, effect.param1, effect.param2, effect.param3);
        return true;
    }
    if (t == QStringLiteral("spectral_map")) {
        applySpectralMap(image, effect.param1, effect.param2, effect.param3);
        return true;
    }
    if (t == QStringLiteral("rgb_mixer")) {
        const double rm = std::clamp(effect.param1, 0.0, 2.0);
        const double gm = std::clamp(effect.param2, 0.0, 2.0);
        const double bm = std::clamp(effect.param3, 0.0, 2.0);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] * rm);
                    p[1] = clampU8(p[1] * gm);
                    p[2] = clampU8(p[2] * bm);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("hue_shift")) {
        const double shift = effect.param1;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double hh, ss, vv, rr, gg, bb;
                    rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, hh, ss, vv);
                    hsvToRgb(hh + shift, ss, vv, rr, gg, bb);
                    p[0] = clampU8(rr * 255.0);
                    p[1] = clampU8(gg * 255.0);
                    p[2] = clampU8(bb * 255.0);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("four_color_gradient")) {
        const double mix = std::clamp(effect.param1, 0.0, 1.0);
        const double rad = qDegreesToRadians(effect.param2);
        const double sc = std::clamp(effect.param3, 0.5, 2.5);
        const QColor c0 = safeColor(effect.colorParam, QColor(99, 102, 241));
        const QColor c1(236, 72, 153);
        const QColor c2(56, 189, 248);
        const QColor c3(250, 204, 21);
        const double ca = std::cos(rad), sa = std::sin(rad);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                const double ny = static_cast<double>(y) / std::max(1, h - 1) - 0.5;
                for (int x = 0; x < w; ++x) {
                    const double nx = static_cast<double>(x) / std::max(1, w - 1) - 0.5;
                    const double u = std::clamp((nx * ca - ny * sa) * sc + 0.5, 0.0, 1.0);
                    const double v = std::clamp((nx * sa + ny * ca) * sc + 0.5, 0.0, 1.0);
                    const double r = (c0.red() * (1 - u) + c1.red() * u) * (1 - v) + (c2.red() * (1 - u) + c3.red() * u) * v;
                    const double g = (c0.green() * (1 - u) + c1.green() * u) * (1 - v) + (c2.green() * (1 - u) + c3.green() * u) * v;
                    const double b = (c0.blue() * (1 - u) + c1.blue() * u) * (1 - v) + (c2.blue() * (1 - u) + c3.blue() * u) * v;
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] * (1.0 - mix) + r * mix);
                    p[1] = clampU8(p[1] * (1.0 - mix) + g * mix);
                    p[2] = clampU8(p[2] * (1.0 - mix) + b * mix);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("color_balance")) {
        const double cr = std::clamp(effect.param1, -1.0, 1.0) * 90.0;
        const double mg = std::clamp(effect.param2, -1.0, 1.0) * 90.0;
        const double yb = std::clamp(effect.param3, -1.0, 1.0) * 90.0;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] + cr - mg * 0.3 - yb * 0.25);
                    p[1] = clampU8(p[1] + mg - cr * 0.2 - yb * 0.2);
                    p[2] = clampU8(p[2] + yb - cr * 0.25 - mg * 0.25);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("soft_glow") || t == QStringLiteral("light_glow") || t == QStringLiteral("dark_glow")) {
        const bool isDark = (t == QStringLiteral("dark_glow"));
        const int radius = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 36);
        const double gain = std::clamp(effect.param2, 0.0, 2.5);
        const double thr = std::clamp(effect.param3, 0.0, 0.98);
        const QColor tint = safeColor(effect.colorParam, isDark ? QColor(0, 0, 0) : QColor(255, 255, 255));
        QImage bloom(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* bBits = bloom.bits();
        const int bBpl = bloom.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                uchar* dr = bBits + static_cast<size_t>(y) * bBpl;
                for (int x = 0; x < w; ++x) {
                    const uchar* p = sr + x * 4;
                    const double l = lumaOf(p);
                    const double k = isDark
                        ? (l < thr ? (thr - l) / std::max(0.05, thr) : 0.0)
                        : (l > thr ? (l - thr) / std::max(0.05, 1.0 - thr) : 0.0);
                    dr[x * 4 + 0] = clampU8((isDark ? 255.0 : p[0] * tint.redF()) * k);
                    dr[x * 4 + 1] = clampU8((isDark ? 255.0 : p[1] * tint.greenF()) * k);
                    dr[x * 4 + 2] = clampU8((isDark ? 255.0 : p[2] * tint.blueF()) * k);
                    dr[x * 4 + 3] = clampU8(p[3] * k);
                }
            }
        });
        fastBoxBlur(bloom, radius);
        const uchar* gBits = bloom.constBits();
        const int gBpl = bloom.bytesPerLine();
        uchar* dstBits = image.bits();
        const int dstBpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                const uchar* gr = gBits + static_cast<size_t>(y) * gBpl;
                for (int x = 0; x < w; ++x) {
                    uchar* dp = dr + x * 4;
                    const uchar* gp = gr + x * 4;
                    if (isDark) {
                        const double f = std::clamp(1.0 - (gp[0] / 255.0) * gain * 0.75, 0.1, 1.0);
                        dp[0] = clampU8(dp[0] * f);
                        dp[1] = clampU8(dp[1] * f);
                        dp[2] = clampU8(dp[2] * f);
                    } else {
                        for (int c = 0; c < 3; ++c) {
                            const double bVal = dp[c] / 255.0;
                            const double gVal = std::min(1.0, (gp[c] / 255.0) * gain);
                            const double outVal = (t == QStringLiteral("soft_glow"))
                                ? 1.0 - (1.0 - bVal) * (1.0 - gVal)
                                : std::min(1.0, bVal + gVal);
                            dp[c] = clampU8(outVal * 255.0);
                        }
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("gradient_overlay")) {
        const double op = std::clamp(effect.param1, 0.0, 1.0);
        const double rad = qDegreesToRadians(effect.param2);
        const double spread = std::clamp(effect.param3, 0.2, 2.0);
        const QColor c1 = safeColor(effect.colorParam, QColor(168, 85, 247));
        const QColor c2(56, 189, 248);
        const double ca = std::cos(rad), sa = std::sin(rad);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                const double ny = static_cast<double>(y) / std::max(1, h - 1) - 0.5;
                for (int x = 0; x < w; ++x) {
                    const double nx = static_cast<double>(x) / std::max(1, w - 1) - 0.5;
                    const double g = std::clamp((nx * ca + ny * sa) * spread + 0.5, 0.0, 1.0);
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] * (1.0 - op) + (c1.red() * (1 - g) + c2.red() * g) * op);
                    p[1] = clampU8(p[1] * (1.0 - op) + (c1.green() * (1 - g) + c2.green() * g) * op);
                    p[2] = clampU8(p[2] * (1.0 - op) + (c1.blue() * (1 - g) + c2.blue() * g) * op);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("hot_color")) {
        const double mix = std::clamp(effect.param1, 0.0, 1.0);
        const double hueShift = effect.param2;
        const double expo = std::clamp(effect.param3, 0.5, 2.0);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double v = std::clamp(lumaOf(p) * expo, 0.0, 1.0);
                    double r = std::clamp(v * 2.4, 0.0, 1.0);
                    double g = std::clamp((v - 0.35) * 2.2, 0.0, 1.0);
                    double b = std::clamp((v - 0.72) * 3.5, 0.0, 1.0);
                    if (std::abs(hueShift) > 0.5) {
                        double hh, ss, vv;
                        rgbToHsv(r, g, b, hh, ss, vv);
                        hsvToRgb(hh + hueShift, ss, vv, r, g, b);
                    }
                    p[0] = clampU8(p[0] * (1.0 - mix) + r * 255.0 * mix);
                    p[1] = clampU8(p[1] * (1.0 - mix) + g * 255.0 * mix);
                    p[2] = clampU8(p[2] * (1.0 - mix) + b * 255.0 * mix);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("solid_color")) {
        const double mix = std::clamp(effect.param1, 0.0, 1.0);
        const QColor c = safeColor(effect.colorParam, QColor(56, 189, 248));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    if (p[3] == 0) continue;
                    p[0] = clampU8(p[0] * (1.0 - mix) + c.red() * mix);
                    p[1] = clampU8(p[1] * (1.0 - mix) + c.green() * mix);
                    p[2] = clampU8(p[2] * (1.0 - mix) + c.blue() * mix);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("spot_color")) {
        const double thr = std::clamp(effect.param1, 0.05, 0.5);
        const double fth = std::max(0.01, std::clamp(effect.param2, 0.0, 0.3));
        const bool inv = effect.param3 >= 0.5;
        const QColor target = safeColor(effect.colorParam, QColor(239, 68, 68));
        double th, ts, tv;
        rgbToHsv(target.redF(), target.greenF(), target.blueF(), th, ts, tv);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double hh, ss, vv;
                    rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, hh, ss, vv);
                    double dh = std::abs(hh - th);
                    dh = std::min(dh, 360.0 - dh) / 180.0;
                    double keep = 1.0 - std::clamp((dh - thr) / fth, 0.0, 1.0);
                    if (inv) keep = 1.0 - keep;
                    const double gray = lumaOf(p) * 255.0;
                    p[0] = clampU8(gray + (p[0] - gray) * keep);
                    p[1] = clampU8(gray + (p[1] - gray) * keep);
                    p[2] = clampU8(gray + (p[2] - gray) * keep);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("threshold")) {
        const double thr = std::clamp(effect.param1, 0.0, 1.0);
        const double fth = std::max(0.002, std::clamp(effect.param2, 0.0, 0.3));
        const bool inv = effect.param3 >= 0.5;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double v = std::clamp((lumaOf(p) - thr) / fth + 0.5, 0.0, 1.0);
                    if (inv) v = 1.0 - v;
                    const uchar b = clampU8(v * 255.0);
                    p[0] = p[1] = p[2] = b;
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("color_temperature")) {
        const double temp = std::clamp(effect.param1, -1.0, 1.0) * 65.0;
        const double tint = std::clamp(effect.param2, -1.0, 1.0) * 45.0;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] + temp + tint * 0.25);
                    p[1] = clampU8(p[1] + temp * 0.15 - tint * 0.45);
                    p[2] = clampU8(p[2] - temp + tint * 0.25);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("replace_color")) {
        double srcHue = std::fmod(effect.param1, 360.0);
        if (srcHue < 0.0) srcHue += 360.0;
        const double thr = std::clamp(effect.param2, 0.05, 0.5);
        const double fth = std::max(0.01, std::clamp(effect.param3, 0.0, 0.3));
        const QColor repl = safeColor(effect.colorParam, QColor(59, 130, 246));
        double rh, rs, rv;
        rgbToHsv(repl.redF(), repl.greenF(), repl.blueF(), rh, rs, rv);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double hh, ss, vv;
                    rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, hh, ss, vv);
                    if (ss < 0.12) continue;
                    double dh = std::abs(hh - srcHue);
                    dh = std::min(dh, 360.0 - dh) / 180.0;
                    const double k = 1.0 - std::clamp((dh - thr) / fth, 0.0, 1.0);
                    if (k <= 0.001) continue;
                    double nr, ng, nb;
                    hsvToRgb(rh, std::min(1.0, ss * 0.7 + rs * 0.3), vv, nr, ng, nb);
                    p[0] = clampU8(p[0] * (1.0 - k) + nr * 255.0 * k);
                    p[1] = clampU8(p[1] * (1.0 - k) + ng * 255.0 * k);
                    p[2] = clampU8(p[2] * (1.0 - k) + nb * 255.0 * k);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("rays")) {
        const double len = std::clamp(effect.param1, 0.0, 1.0);
        const double gain = std::clamp(effect.param2, 0.0, 2.0);
        const double cx = (w - 1) * (0.5 + std::clamp(effect.param3, -1.0, 1.0) * 0.5);
        const double cy = (h - 1) * 0.35;
        const double thr = std::clamp(effect.param4, 0.0, 0.95);
        const QColor col = safeColor(effect.colorParam, QColor(254, 240, 138));
        QImage out = image.copy();
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const int samples = 14;
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double acc = 0.0;
                    for (int i = 1; i <= samples; ++i) {
                        const double f = static_cast<double>(i) / samples * len * 0.6;
                        const int sx = std::clamp(static_cast<int>(std::lround(cx + (x - cx) * (1.0 - f))), 0, w - 1);
                        const int sy = std::clamp(static_cast<int>(std::lround(cy + (y - cy) * (1.0 - f))), 0, h - 1);
                        const double l = lumaOf(srcBits + static_cast<size_t>(sy) * srcBpl + sx * 4);
                        if (l > thr) acc += (l - thr) / std::max(0.05, 1.0 - thr) * (1.0 - f);
                    }
                    acc = (acc / samples) * gain * 1.8;
                    uchar* dp = dstRow + x * 4;
                    dp[0] = clampU8(dp[0] + col.red() * acc);
                    dp[1] = clampU8(dp[1] + col.green() * acc);
                    dp[2] = clampU8(dp[2] + col.blue() * acc);
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("highlights_shadows")) {
        const double hi = std::clamp(effect.param1, -1.0, 1.0);
        const double sh = std::clamp(effect.param2, -1.0, 1.0);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double l = lumaOf(p);
                    const double shW = (1.0 - l) * (1.0 - l);
                    const double hiW = l * l;
                    const double delta = (sh * shW * 0.45 + hi * hiW * 0.45) * 255.0;
                    p[0] = clampU8(p[0] + delta);
                    p[1] = clampU8(p[1] + delta);
                    p[2] = clampU8(p[2] + delta);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("color_tune")) {
        const double expMul = std::pow(2.0, std::clamp(effect.param1, -1.0, 1.0));
        const double cont = 1.0 + std::clamp(effect.param2, -1.0, 1.0);
        const double sat = 1.0 + std::clamp(effect.param3, -1.0, 1.0);
        const double warm = std::clamp(effect.param4, -1.0, 1.0) * 30.0;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double r = std::clamp(((p[0] / 255.0) * expMul - 0.5) * cont + 0.5, 0.0, 1.0);
                    double g = std::clamp(((p[1] / 255.0) * expMul - 0.5) * cont + 0.5, 0.0, 1.0);
                    double b = std::clamp(((p[2] / 255.0) * expMul - 0.5) * cont + 0.5, 0.0, 1.0);
                    const double l = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    p[0] = clampU8((l + (r - l) * sat) * 255.0 + warm);
                    p[1] = clampU8((l + (g - l) * sat) * 255.0);
                    p[2] = clampU8((l + (b - l) * sat) * 255.0 - warm);
                }
            }
        });
        return true;
    }

    if (t == QStringLiteral("contour_gradient") || t == QStringLiteral("stroke_color") ||
        t == QStringLiteral("contour_lines") || t == QStringLiteral("inner_glow") ||
        t == QStringLiteral("smooth_bevel") || t == QStringLiteral("electric_edges")) {
        const int maxD = std::clamp(static_cast<int>(std::lround(std::max(6.0, effect.param1 * scale * 2.0))), 6, 42);
        std::vector<float> dOut, dIn;
        computeAlphaDistanceField(image, maxD, dOut, dIn);
        const QColor col = safeColor(effect.colorParam, QColor(249, 115, 22));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        if (t == QStringLiteral("contour_gradient")) {
            const float widthPx = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double op = std::clamp(effect.param2, 0.0, 1.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const float d = dOut[static_cast<size_t>(y) * w + x];
                        if (d > 0.0f && d <= widthPx) {
                            const double u = 1.0 - d / widthPx;
                            uchar* p = row + x * 4;
                            p[0] = clampU8(255.0 * u + col.red() * (1.0 - u));
                            p[1] = clampU8(245.0 * u + col.green() * (1.0 - u));
                            p[2] = clampU8(180.0 * u + col.blue() * (1.0 - u));
                            p[3] = clampU8(std::max<double>(p[3], u * op * 255.0));
                        }
                    }
                }
            });
        } else if (t == QStringLiteral("stroke_color")) {
            const float widthPx = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double op = std::clamp(effect.param2, 0.0, 1.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const float d = dOut[static_cast<size_t>(y) * w + x];
                        if (d > 0.0f && d <= widthPx) {
                            const double aa = std::clamp<double>(widthPx - d + 0.5, 0.0, 1.0) * op;
                            uchar* p = row + x * 4;
                            p[0] = static_cast<uchar>(col.red());
                            p[1] = static_cast<uchar>(col.green());
                            p[2] = static_cast<uchar>(col.blue());
                            p[3] = clampU8(std::max<double>(p[3], aa * 255.0));
                        }
                    }
                }
            });
        } else if (t == QStringLiteral("contour_lines")) {
            const float spacing = std::max(2.0f, static_cast<float>(effect.param1 * scale));
            const float thick = std::max(1.0f, static_cast<float>(effect.param2 * scale));
            const int count = std::clamp(static_cast<int>(std::lround(effect.param3)), 1, 6);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const float d = dOut[static_cast<size_t>(y) * w + x];
                        if (d > 0.5f && d <= spacing * count + thick) {
                            const float m = std::fmod(d, spacing);
                            if (m <= thick) {
                                uchar* p = row + x * 4;
                                p[0] = static_cast<uchar>(col.red());
                                p[1] = static_cast<uchar>(col.green());
                                p[2] = static_cast<uchar>(col.blue());
                                p[3] = 255;
                            }
                        }
                    }
                }
            });
        } else if (t == QStringLiteral("inner_glow")) {
            const float radius = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double gain = std::clamp(effect.param2, 0.0, 2.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        uchar* p = row + x * 4;
                        if (p[3] < 20) continue;
                        const float d = dIn[static_cast<size_t>(y) * w + x];
                        if (d < radius) {
                            const double k = std::pow(1.0 - d / radius, 1.5) * gain;
                            p[0] = clampU8(p[0] + col.red() * k);
                            p[1] = clampU8(p[1] + col.green() * k);
                            p[2] = clampU8(p[2] + col.blue() * k);
                        }
                    }
                }
            });
        } else if (t == QStringLiteral("smooth_bevel")) {
            const float depth = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double rad = qDegreesToRadians(effect.param2);
            const double lx = std::cos(rad), ly = std::sin(rad);
            const double shine = std::clamp(effect.param3, 0.0, 1.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        uchar* p = row + x * 4;
                        if (p[3] < 20) continue;
                        const float d = dIn[static_cast<size_t>(y) * w + x];
                        if (d < depth) {
                            const int xm = std::max(0, x - 1), xp = std::min(w - 1, x + 1);
                            const int ym = std::max(0, y - 1), yp = std::min(h - 1, y + 1);
                            const double gx = dIn[static_cast<size_t>(y) * w + xp] - dIn[static_cast<size_t>(y) * w + xm];
                            const double gy = dIn[static_cast<size_t>(yp) * w + x] - dIn[static_cast<size_t>(ym) * w + x];
                            const double len = std::max(0.01, std::hypot(gx, gy));
                            const double dot = (gx / len) * lx + (gy / len) * ly;
                            const double env = 1.0 - d / depth;
                            const double delta = dot * env * (110.0 + shine * 90.0);
                            p[0] = clampU8(p[0] + delta);
                            p[1] = clampU8(p[1] + delta);
                            p[2] = clampU8(p[2] + delta);
                        }
                    }
                }
            });
        } else {
            const float dist = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double freq = 0.08 * std::clamp(effect.param2, 1.0, 10.0);
            const double phase = timeSec * effect.param3 * 3.0;
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const float d = dOut[static_cast<size_t>(y) * w + x];
                        if (d > 0.0f && d <= dist * 1.4f) {
                            const double n = smoothNoise2D(x * freq + phase, y * freq - phase) * dist;
                            const double band = std::abs(d - n);
                            if (band < 2.2) {
                                const double k = 1.0 - band / 2.2;
                                uchar* p = row + x * 4;
                                p[0] = clampU8(255.0 * k + col.red() * (1.0 - k));
                                p[1] = clampU8(255.0 * k + col.green() * (1.0 - k));
                                p[2] = clampU8(200.0 * k + col.blue() * (1.0 - k));
                                p[3] = clampU8(std::max<double>(p[3], k * 255.0));
                            }
                        }
                    }
                }
            });
        }
        return true;
    }
    if (t == QStringLiteral("halftone_dots")) {
        applyHalftoneDots(image, effect.param1, effect.param2, effect.param3, effect.colorParam, scale);
        return true;
    }
    if (t == QStringLiteral("cmyk_halftone_dots")) {
        applyCmykHalftone(image, effect.param1, std::clamp(effect.param2, 0.0, 1.0), scale);
        return true;
    }
    if (t == QStringLiteral("halftone_lines")) {
        const double sp = std::max(3.0, effect.param1 * scale);
        const double rad = qDegreesToRadians(effect.param2);
        const double ca = std::cos(rad), sa = std::sin(rad);
        const QColor ink = safeColor(effect.colorParam, QColor(30, 58, 138));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double coord = (x * ca + y * sa) / sp;
                    const double dist = std::abs((coord - std::floor(coord)) - 0.5) * 2.0;
                    const double dark = 1.0 - lumaOf(p);
                    const double k = std::clamp((dark - dist) * 6.0 + 0.5, 0.0, 1.0);
                    p[0] = clampU8(245.0 * (1.0 - k) + ink.red() * k);
                    p[1] = clampU8(245.0 * (1.0 - k) + ink.green() * k);
                    p[2] = clampU8(245.0 * (1.0 - k) + ink.blue() * k);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("roughen_edges")) {
        const double amt = std::clamp(effect.param1, 0.0, 32.0) * scale;
        const double invSc = 1.0 / std::max(4.0, effect.param2 * scale);
        const double evo = effect.param3 * (1.0 + timeSec);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (smoothNoise2D(x * invSc + evo, y * invSc + 3.1) - 0.5) * 2.0 * amt;
                    const double ny = (smoothNoise2D(x * invSc + 19.7, y * invSc - evo) - 0.5) * 2.0 * amt;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, x + nx, y + ny, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("glow_scan")) {
        const double thr = std::fmod(effect.param1 + timeSec * effect.param3 * 0.25, 1.0);
        const double width = std::max(0.02, effect.param2);
        const QColor col = safeColor(effect.colorParam, QColor(59, 130, 246));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double l = lumaOf(p);
                    const double band = std::max(0.0, 1.0 - std::abs(l - thr) / width);
                    const double glow = band * band;
                    p[0] = clampU8(p[0] * 0.25 + col.red() * glow * 1.4 + 255.0 * glow * glow * 0.6);
                    p[1] = clampU8(p[1] * 0.25 + col.green() * glow * 1.4 + 255.0 * glow * glow * 0.6);
                    p[2] = clampU8(p[2] * 0.25 + col.blue() * glow * 1.4 + 255.0 * glow * glow * 0.6);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("find_edges")) {
        const double str = std::clamp(effect.param1, 0.2, 3.0);
        const bool inv = effect.param2 >= 0.5;
        const double mix = std::clamp(effect.param3, 0.0, 1.0);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const int ym = std::max(0, y - 1), yp = std::min(h - 1, y + 1);
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const int xm = std::max(0, x - 1), xp = std::min(w - 1, x + 1);
                    const double gx = lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + xp * 4) -
                                      lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + xm * 4);
                    const double gy = lumaOf(srcBits + static_cast<size_t>(yp) * srcBpl + x * 4) -
                                      lumaOf(srcBits + static_cast<size_t>(ym) * srcBpl + x * 4);
                    double e = std::clamp(std::hypot(gx, gy) * str * 3.0, 0.0, 1.0);
                    if (inv) e = 1.0 - e;
                    const uchar* sp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                    uchar* dp = dstRow + x * 4;
                    dp[0] = clampU8(sp[0] * (1.0 - mix) + e * 255.0 * mix);
                    dp[1] = clampU8(sp[1] * (1.0 - mix) + e * 255.0 * mix);
                    dp[2] = clampU8(sp[2] * (1.0 - mix) + e * 255.0 * mix);
                    dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("drawing_progress")) {
        const double st = std::clamp(effect.param1, 0.0, 1.0);
        const double en = std::clamp(effect.param2, 0.0, 1.0);
        const double fth = std::max(0.005, effect.param3);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    const double u = static_cast<double>(x) / std::max(1, w - 1);
                    const double m1 = std::clamp((u - st) / fth, 0.0, 1.0);
                    const double m2 = std::clamp((en - u) / fth, 0.0, 1.0);
                    row[x * 4 + 3] = clampU8(row[x * 4 + 3] * m1 * m2);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("smooth_edges")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 16);
        const double tight = std::clamp(effect.param2, 0.0, 1.0);
        QImage alphaImg = image.copy();
        fastBoxBlur(alphaImg, r);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        const uchar* aBits = alphaImg.constBits();
        const int aBpl = alphaImg.bytesPerLine();
        const double slope = 1.0 + tight * 5.0;
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                const uchar* aRow = aBits + static_cast<size_t>(y) * aBpl;
                for (int x = 0; x < w; ++x) {
                    const double a = aRow[x * 4 + 3] / 255.0;
                    const double s = std::clamp((a - 0.5) * slope + 0.5, 0.0, 1.0);
                    row[x * 4 + 3] = clampU8(s * 255.0);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("stroke_taper")) {
        const double ts = std::clamp(effect.param1, 0.0, 1.0);
        const double te = std::clamp(effect.param2, 0.0, 1.0);
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const double cy = (h - 1) * 0.5;
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double u = static_cast<double>(x) / std::max(1, w - 1);
                    double thin = 1.0;
                    if (ts > 0.01 && u < ts) thin = std::min(thin, 0.25 + 0.75 * (u / ts));
                    if (te > 0.01 && (1.0 - u) < te) thin = std::min(thin, 0.25 + 0.75 * ((1.0 - u) / te));
                    const double sy = cy + (y - cy) / std::max(0.15, thin);
                    if (sy < 0 || sy >= h - 1) continue;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, x, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("streak_strips")) {
        const int strip = std::max(2, static_cast<int>(std::lround(effect.param1 * scale)));
        const int len = std::max(2, static_cast<int>(std::lround(effect.param2 * scale)));
        const bool vertical = effect.param3 >= 0.5;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double acc[4] = { 0, 0, 0, 0 };
                    const int samples = 7;
                    for (int i = 0; i < samples; ++i) {
                        const int off = static_cast<int>((static_cast<double>(i) / (samples - 1) - 0.5) * len);
                        const int sx = vertical ? ((x / strip) * strip + strip / 2) : std::clamp(x + off, 0, w - 1);
                        const int sy = vertical ? std::clamp(y + off, 0, h - 1) : ((y / strip) * strip + strip / 2);
                        const uchar* p = srcBits + static_cast<size_t>(std::clamp(sy, 0, h - 1)) * srcBpl + std::clamp(sx, 0, w - 1) * 4;
                        for (int c = 0; c < 4; ++c) acc[c] += p[c];
                    }
                    uchar* dp = dstRow + x * 4;
                    for (int c = 0; c < 4; ++c) dp[c] = clampU8(acc[c] / samples);
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("mosaic")) {
        const int block = std::max(2, static_cast<int>(std::lround(effect.param1 * scale)));
        const double mix = std::clamp(effect.param2, 0.0, 1.0);
        QImage out = image.copy();
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        for (int by = 0; by < h; by += block) {
            const int yEnd = std::min(h, by + block);
            for (int bx = 0; bx < w; bx += block) {
                const int xEnd = std::min(w, bx + block);
                int sum[4] = { 0, 0, 0, 0 };
                int cnt = 0;
                for (int y = by; y < yEnd; ++y) {
                    const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                    for (int x = bx; x < xEnd; ++x) {
                        for (int c = 0; c < 4; ++c) sum[c] += sr[x * 4 + c];
                        ++cnt;
                    }
                }
                if (cnt == 0) continue;
                const double avg[4] = {
                    sum[0] / static_cast<double>(cnt), sum[1] / static_cast<double>(cnt),
                    sum[2] / static_cast<double>(cnt), sum[3] / static_cast<double>(cnt)
                };
                for (int y = by; y < yEnd; ++y) {
                    uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                    const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                    for (int x = bx; x < xEnd; ++x) {
                        for (int c = 0; c < 4; ++c) {
                            dr[x * 4 + c] = clampU8(sr[x * 4 + c] * (1.0 - mix) + avg[c] * mix);
                        }
                    }
                }
            }
        }
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("box_blur")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 0, 40);
        if (r > 0) fastBoxBlur(image, r);
        return true;
    }
    if (t == QStringLiteral("inner_blur")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 0, 40);
        if (r > 0) {
            QImage blurred = image.copy();
            fastBoxBlur(blurred, r);
            uchar* dstBits = image.bits();
            const int dstBpl = image.bytesPerLine();
            const uchar* bBits = blurred.constBits();
            const int bBpl = blurred.bytesPerLine();
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                    const uchar* br = bBits + static_cast<size_t>(y) * bBpl;
                    for (int x = 0; x < w; ++x) {
                        dr[x * 4 + 0] = br[x * 4 + 0];
                        dr[x * 4 + 1] = br[x * 4 + 1];
                        dr[x * 4 + 2] = br[x * 4 + 2];
                    }
                }
            });
        }
        return true;
    }
    if (t == QStringLiteral("spin_blur")) {
        applySpinBlur(image, effect.param1, effect.param2, effect.param3, static_cast<int>(std::lround(effect.param4)), false, 1.0);
        return true;
    }
    if (t == QStringLiteral("spin_streaks")) {
        applySpinBlur(image, effect.param1, 0.0, 0.0, 12, true, effect.param2);
        return true;
    }
    if (t == QStringLiteral("mask_blur")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 32);
        const double focus = std::clamp(effect.param2, 0.1, 0.9);
        const bool inv = effect.param3 >= 0.5;
        QImage blurred = image.copy();
        fastBoxBlur(blurred, r);
        uchar* dstBits = image.bits();
        const int dstBpl = image.bytesPerLine();
        const uchar* bBits = blurred.constBits();
        const int bBpl = blurred.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const double ny = (static_cast<double>(y) / std::max(1, h - 1) - 0.5) * 2.0;
                uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                const uchar* br = bBits + static_cast<size_t>(y) * bBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (static_cast<double>(x) / std::max(1, w - 1) - 0.5) * 2.0;
                    const double dist = std::hypot(nx, ny);
                    double m = std::clamp((dist - focus) / 0.25, 0.0, 1.0);
                    if (inv) m = 1.0 - m;
                    for (int c = 0; c < 4; ++c) {
                        dr[x * 4 + c] = clampU8(dr[x * 4 + c] * (1.0 - m) + br[x * 4 + c] * m);
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("lens_blur")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 20);
        const double bokeh = 1.0 + std::clamp(effect.param2, 0.0, 2.0) * 1.5;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        constexpr int kTaps = 12;
        double ox[kTaps], oy[kTaps];
        for (int i = 0; i < kTaps; ++i) {
            const double ang = i * 2.39996323;
            const double rad = std::sqrt((i + 0.5) / kTaps) * r;
            ox[i] = std::cos(ang) * rad;
            oy[i] = std::sin(ang) * rad;
        }
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double acc[4] = { 0, 0, 0, 0 };
                    double wSum = 0.0;
                    for (int i = 0; i < kTaps; ++i) {
                        const int sx = std::clamp(static_cast<int>(std::lround(x + ox[i])), 0, w - 1);
                        const int sy = std::clamp(static_cast<int>(std::lround(y + oy[i])), 0, h - 1);
                        const uchar* p = srcBits + static_cast<size_t>(sy) * srcBpl + sx * 4;
                        const double wt = 1.0 + std::pow(lumaOf(p), 3.0) * bokeh;
                        for (int c = 0; c < 4; ++c) acc[c] += p[c] * wt;
                        wSum += wt;
                    }
                    uchar* dp = dstRow + x * 4;
                    for (int c = 0; c < 4; ++c) dp[c] = clampU8(acc[c] / std::max(1e-4, wSum));
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("sharpen") || t == QStringLiteral("unsharp_mask")) {
        const double amt = std::clamp(effect.param1, 0.0, 3.0);
        const int r = std::clamp(static_cast<int>(std::lround(effect.param2 * scale)), 1, 10);
        const double thr = (t == QStringLiteral("unsharp_mask")) ? std::clamp(effect.param3, 0.0, 0.3) * 255.0 : 0.0;
        QImage blurred = image.copy();
        fastBoxBlur(blurred, r);
        uchar* dstBits = image.bits();
        const int dstBpl = image.bytesPerLine();
        const uchar* bBits = blurred.constBits();
        const int bBpl = blurred.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                const uchar* br = bBits + static_cast<size_t>(y) * bBpl;
                for (int x = 0; x < w; ++x) {
                    for (int c = 0; c < 3; ++c) {
                        const double diff = static_cast<double>(dr[x * 4 + c]) - static_cast<double>(br[x * 4 + c]);
                        if (std::abs(diff) >= thr) {
                            dr[x * 4 + c] = clampU8(dr[x * 4 + c] + diff * amt);
                        }
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("warp_blur")) {
        const double str = std::clamp(effect.param1, 0.0, 32.0) * scale;
        const double freq = std::clamp(effect.param2, 1.0, 12.0) * 0.04;
        const int count = std::clamp(static_cast<int>(std::lround(effect.param3)), 4, 12);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double ang = smoothNoise2D(x * freq, y * freq) * 6.2831853;
                    const double dx = std::cos(ang) * str;
                    const double dy = std::sin(ang) * str;
                    double acc[4] = { 0, 0, 0, 0 };
                    for (int i = 0; i < count; ++i) {
                        const double u = static_cast<double>(i) / (count - 1) - 0.5;
                        uchar sp[4];
                        sampleBilinearRgba(srcBits, w, h, srcBpl, x + dx * u, y + dy * u, sp);
                        for (int c = 0; c < 4; ++c) acc[c] += sp[c];
                    }
                    uchar* dp = dstRow + x * 4;
                    for (int c = 0; c < 4; ++c) dp[c] = clampU8(acc[c] / count);
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("chromatic_zoom_blur") || t == QStringLiteral("zoom_streaks")) {
        const bool streaks = (t == QStringLiteral("zoom_streaks"));
        const double str = std::clamp(effect.param1, 0.0, 1.0);
        const double disp = streaks ? 0.0 : std::clamp(effect.param2, 0.0, 1.0);
        const double gain = streaks ? std::clamp(effect.param2, 0.0, 2.0) : 1.0;
        const int count = streaks ? 12 : std::clamp(static_cast<int>(std::lround(effect.param3)), 4, 14);
        const double cx = (w - 1) * 0.5, cy = (h - 1) * 0.5;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                const double dy = y - cy;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx;
                    double acc[4] = { 0, 0, 0, 0 };
                    double maxC[3] = { 0, 0, 0 };
                    for (int i = 0; i < count; ++i) {
                        const double u = static_cast<double>(i) / std::max(1, count - 1);
                        if (streaks) {
                            const double sc = 1.0 - str * 0.55 * u;
                            uchar sp[4];
                            sampleBilinearRgba(srcBits, w, h, srcBpl, cx + dx * sc, cy + dy * sc, sp);
                            for (int c = 0; c < 3; ++c) maxC[c] = std::max(maxC[c], static_cast<double>(sp[c]) * (1.0 - u * 0.3));
                            acc[3] += sp[3];
                        } else {
                            const double fR = 1.0 - str * 0.55 * u * (1.0 + disp * 0.45);
                            const double fG = 1.0 - str * 0.55 * u;
                            const double fB = 1.0 - str * 0.55 * u * (1.0 - disp * 0.45);
                            uchar sR[4], sG[4], sB[4];
                            sampleBilinearRgba(srcBits, w, h, srcBpl, cx + dx * fR, cy + dy * fR, sR);
                            sampleBilinearRgba(srcBits, w, h, srcBpl, cx + dx * fG, cy + dy * fG, sG);
                            sampleBilinearRgba(srcBits, w, h, srcBpl, cx + dx * fB, cy + dy * fB, sB);
                            acc[0] += sR[0]; acc[1] += sG[1]; acc[2] += sB[2]; acc[3] += sG[3];
                        }
                    }
                    uchar* dp = dstRow + x * 4;
                    if (streaks) {
                        const uchar* bp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                        for (int c = 0; c < 3; ++c) dp[c] = clampU8(std::max<double>(bp[c], maxC[c] * gain));
                        dp[3] = clampU8(std::max<double>(bp[3], acc[3] / count));
                    } else {
                        for (int c = 0; c < 4; ++c) dp[c] = clampU8(acc[c] / count);
                    }
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("linear_streaks")) {
        const double len = std::clamp(effect.param1, 0.0, 60.0) * scale;
        const double rad = qDegreesToRadians(effect.param2);
        const double gain = std::clamp(effect.param3, 0.0, 2.0);
        const double dx = std::cos(rad) * len;
        const double dy = std::sin(rad) * len;
        const int count = 12;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double maxC[3] = { 0, 0, 0 };
                    double maxA = 0.0;
                    for (int i = 0; i < count; ++i) {
                        const double u = static_cast<double>(i) / (count - 1) - 0.5;
                        uchar sp[4];
                        sampleBilinearRgba(srcBits, w, h, srcBpl, x + dx * u, y + dy * u, sp);
                        const double fall = 1.0 - std::abs(u) * 0.7;
                        for (int c = 0; c < 3; ++c) maxC[c] = std::max(maxC[c], sp[c] * fall);
                        maxA = std::max(maxA, sp[3] * fall);
                    }
                    uchar* dp = dstRow + x * 4;
                    for (int c = 0; c < 3; ++c) dp[c] = clampU8(maxC[c] * gain);
                    dp[3] = clampU8(maxA);
                }
            }
        });
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("matte_choker") || t == QStringLiteral("matte_fringe")) {
        const bool isFringe = (t == QStringLiteral("matte_fringe"));
        const int maxD = std::clamp(static_cast<int>(std::lround(std::abs(effect.param1) * scale)) + 4, 4, 24);
        std::vector<float> dOut, dIn;
        computeAlphaDistanceField(image, maxD, dOut, dIn);
        const QColor fc = safeColor(effect.colorParam, QColor(56, 189, 248));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        if (isFringe) {
            const float width = std::max(1.0f, static_cast<float>(effect.param1 * scale));
            const double str = std::clamp(effect.param2, 0.0, 1.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        uchar* p = row + x * 4;
                        if (p[3] < 10) continue;
                        const float d = dIn[static_cast<size_t>(y) * w + x];
                        if (d < width) {
                            const double k = (1.0 - d / width) * str;
                            p[0] = clampU8(p[0] * (1.0 - k) + fc.red() * k);
                            p[1] = clampU8(p[1] * (1.0 - k) + fc.green() * k);
                            p[2] = clampU8(p[2] * (1.0 - k) + fc.blue() * k);
                        }
                    }
                }
            });
        } else {
            const float choke = static_cast<float>(effect.param1 * scale);
            const float soft = std::max(0.5f, static_cast<float>(effect.param2) * 6.0f);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const size_t idx = static_cast<size_t>(y) * w + x;
                        const float sdf = dIn[idx] - dOut[idx];
                        const double a = std::clamp((sdf - choke) / soft + 0.5, 0.0, 1.0);
                        row[x * 4 + 3] = clampU8(a * 255.0);
                    }
                }
            });
        }
        return true;
    }
    if (t == QStringLiteral("advanced_chroma_key")) {
        const double thr = std::clamp(effect.param1, 0.05, 0.6);
        const double fth = std::max(0.01, std::clamp(effect.param2, 0.0, 0.3));
        const double despill = std::clamp(effect.param3, 0.0, 1.0);
        const QColor key = safeColor(effect.colorParam, QColor(34, 197, 94));
        double kh, ks, kv;
        rgbToHsv(key.redF(), key.greenF(), key.blueF(), kh, ks, kv);
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double hh, ss, vv;
                    rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, hh, ss, vv);
                    double dh = std::abs(hh - kh);
                    dh = std::min(dh, 360.0 - dh) / 180.0;
                    const double satGate = std::clamp((ss - 0.14) * 3.0, 0.0, 1.0);
                    const double keyAmt = (1.0 - std::clamp((dh - thr) / fth, 0.0, 1.0)) * satGate;
                    p[3] = clampU8(p[3] * (1.0 - keyAmt));
                    if (despill > 0.01 && p[1] > std::max(p[0], p[2])) {
                        const double avg = (p[0] + p[2]) * 0.5;
                        p[1] = clampU8(p[1] - (p[1] - avg) * despill);
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("key_spill_cleaner")) {
        const double amt = std::clamp(effect.param1, 0.0, 1.0);
        const bool blue = effect.param2 >= 0.5;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    if (blue) {
                        const double lim = (p[0] + p[1]) * 0.5;
                        if (p[2] > lim) p[2] = clampU8(p[2] - (p[2] - lim) * amt);
                    } else {
                        const double lim = (p[0] + p[2]) * 0.5;
                        if (p[1] > lim) p[1] = clampU8(p[1] - (p[1] - lim) * amt);
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("luma_stamper") || t == QStringLiteral("luma_key")) {
        const bool isKey = (t == QStringLiteral("luma_key"));
        const double p1 = std::clamp(effect.param1, 0.0, 1.0);
        const double p2 = std::clamp(effect.param2, 0.01, 1.0);
        const bool inv = effect.param3 >= 0.5;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double l = lumaOf(p);
                    double a = isKey
                        ? std::clamp((l - p1) / std::max(0.01, p2) + 0.5, 0.0, 1.0)
                        : std::clamp((l - p1) / std::max(0.05, p2 - p1), 0.0, 1.0);
                    if (inv) a = 1.0 - a;
                    p[3] = clampU8(p[3] * a);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("solid_matte")) {
        const double op = std::clamp(effect.param1, 0.0, 1.0);
        const QColor c = safeColor(effect.colorParam, QColor(168, 85, 247));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    const double fa = p[3] / 255.0;
                    const double ba = op * (1.0 - fa);
                    const double outA = fa + ba;
                    if (outA > 1e-4) {
                        p[0] = clampU8((p[0] * fa + c.red() * ba) / outA);
                        p[1] = clampU8((p[1] * fa + c.green() * ba) / outA);
                        p[2] = clampU8((p[2] * fa + c.blue() * ba) / outA);
                        p[3] = clampU8(outA * 255.0);
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("radial_wipe")) {
        const double prog = std::clamp(effect.param1, 0.0, 1.0);
        const double startRad = qDegreesToRadians(effect.param2);
        const double fth = std::max(0.005, effect.param3);
        const int sectors = std::clamp(static_cast<int>(std::lround(effect.param4)), 1, 8);
        const double cx = (w - 1) * 0.5, cy = (h - 1) * 0.5;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    double ang = std::atan2(y - cy, x - cx) - startRad;
                    ang = std::fmod(ang, 6.28318530718);
                    if (ang < 0.0) ang += 6.28318530718;
                    const double frac = std::fmod((ang / 6.28318530718) * sectors, 1.0);
                    const double m = std::clamp((prog - frac) / fth + 0.5, 0.0, 1.0);
                    row[x * 4 + 3] = clampU8(row[x * 4 + 3] * m);
                }
            }
        });
        return true;
    }

    if (t == QStringLiteral("block_dissolve") || t == QStringLiteral("dissolve")) {
        const double str = std::clamp(effect.param1, 0.0, 1.0);
        const int bs = (t == QStringLiteral("block_dissolve"))
            ? std::max(4, static_cast<int>(std::lround(effect.param2 * scale)))
            : 1;
        const int seed = static_cast<int>(std::lround((t == QStringLiteral("block_dissolve")) ? effect.param3 : effect.param2));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    const double r = hash01(x / bs, y / bs, seed);
                    if (r < str) row[x * 4 + 3] = 0;
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("feather")) {
        const int r = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 36);
        QImage alphaOnly(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* aBits = alphaOnly.bits();
        const int aBpl = alphaOnly.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                uchar* dr = aBits + static_cast<size_t>(y) * aBpl;
                const bool edgeY = (y < r || y >= h - r);
                for (int x = 0; x < w; ++x) {
                    const bool edge = edgeY || (x < r || x >= w - r);
                    const uchar a = edge ? 0 : sr[x * 4 + 3];
                    dr[x * 4 + 0] = a; dr[x * 4 + 1] = a; dr[x * 4 + 2] = a; dr[x * 4 + 3] = a;
                }
            }
        });
        fastBoxBlur(alphaOnly, r);
        uchar* dstBits = image.bits();
        const int dstBpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                const uchar* ar = aBits + static_cast<size_t>(y) * aBpl;
                for (int x = 0; x < w; ++x) {
                    dr[x * 4 + 3] = static_cast<uchar>((dr[x * 4 + 3] * ar[x * 4 + 3]) / 255);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("blink") || t == QStringLiteral("flicker") ||
        t == QStringLiteral("pulse_opacity") || t == QStringLiteral("fade_in_out")) {
        double mul = 1.0;
        if (t == QStringLiteral("blink")) {
            const double cyc = std::fmod(timeSec * std::max(0.2, effect.param1), 1.0);
            mul = (cyc < std::clamp(effect.param2, 0.1, 0.9)) ? 1.0 : 0.15;
        } else if (t == QStringLiteral("flicker")) {
            const int tick = static_cast<int>(std::floor(timeSec * std::max(1.0, effect.param1)));
            const double rnd = hash01(tick, 17, static_cast<int>(std::lround(effect.param3)));
            mul = 1.0 - std::clamp(effect.param2, 0.0, 1.0) * rnd;
        } else if (t == QStringLiteral("pulse_opacity")) {
            const double wave = 0.5 + 0.5 * std::sin(timeSec * effect.param1 * 6.2831853);
            mul = std::clamp(effect.param2, 0.0, 1.0) +
                  (std::clamp(effect.param3, 0.0, 1.0) - std::clamp(effect.param2, 0.0, 1.0)) * wave;
        } else {
            const double fadeIn = std::max(0.0, effect.param1);
            const double baseOp = std::clamp(effect.param3, 0.0, 1.0);
            mul = baseOp * (fadeIn > 0.01 ? std::clamp(timeSec / fadeIn, 0.0, 1.0) : 1.0);
        }
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) row[x * 4 + 3] = clampU8(row[x * 4 + 3] * mul);
            }
        });
        return true;
    }

    return false;
}

}

#include "media/EffectCatalogInternal.h"
#include "media/ParallelRows.h"

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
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

inline void sampleWrapRgba(const uchar* bits, int w, int h, int bpl, double fx, double fy, uchar out[4]) {
    double wx = std::fmod(fx, static_cast<double>(w));
    if (wx < 0.0) wx += w;
    double wy = std::fmod(fy, static_cast<double>(h));
    if (wy < 0.0) wy += h;
    sampleBilinearRgba(bits, w, h, bpl, wx, wy, out);
}

void hexCellCenter(double px, double py, double size, double& outCx, double& outCy, int& outIdX, int& outIdY) {
    const double q = (std::sqrt(3.0) / 3.0 * px - 1.0 / 3.0 * py) / size;
    const double r = (2.0 / 3.0 * py) / size;
    const double s = -q - r;
    int rq = static_cast<int>(std::lround(q));
    int rr = static_cast<int>(std::lround(r));
    int rs = static_cast<int>(std::lround(s));
    const double dq = std::abs(rq - q);
    const double dr = std::abs(rr - r);
    const double ds = std::abs(rs - s);
    if (dq > dr && dq > ds) rq = -rr - rs;
    else if (dr > ds) rr = -rq - rs;
    outIdX = rq;
    outIdY = rr;
    outCx = size * std::sqrt(3.0) * (rq + rr * 0.5);
    outCy = size * 1.5 * rr;
}

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

inline Vec3 rotXY(Vec3 v, double rx, double ry) {
    const double cy = std::cos(ry), sy = std::sin(ry);
    const double x1 = v.x * cy + v.z * sy;
    const double z1 = -v.x * sy + v.z * cy;
    const double cx = std::cos(rx), sx = std::sin(rx);
    const double y2 = v.y * cx - z1 * sx;
    const double z2 = v.y * sx + z1 * cx;
    return { x1, y2, z2 };
}

inline Vec3 cross3(Vec3 a, Vec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

inline double dot3(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 norm3(Vec3 v) {
    const double l = std::sqrt(dot3(v, v));
    return l > 1e-6 ? Vec3{ v.x / l, v.y / l, v.z / l } : Vec3{ 0, 0, 1 };
}

struct Tri3D {
    Vec3 a, b, c;
    double ua, va, ub, vb, uc, vc;
};

void renderTexturedMesh3D(QImage& img, const std::vector<Tri3D>& tris, double rotXDeg, double rotYDeg, double scaleMesh) {
    const int w = img.width();
    const int h = img.height();
    const int sw = w * 2;
    const int sh = h * 2;
    const double rx = qDegreesToRadians(rotXDeg);
    const double ry = qDegreesToRadians(rotYDeg);
    const double minDim = std::min(sw, sh) * 0.44 * std::clamp(scaleMesh, 0.3, 1.6);
    const double cx = sw * 0.5, cy = sh * 0.5;
    const Vec3 light = norm3({ -0.38, -0.52, 0.86 });

    std::vector<uint8_t> ssRgba(static_cast<size_t>(sw) * sh * 4, 0);
    std::vector<float> zbuf(static_cast<size_t>(sw) * sh, -1e9f);
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();

    for (const auto& t : tris) {
        const Vec3 p0 = rotXY(t.a, rx, ry);
        const Vec3 p1 = rotXY(t.b, rx, ry);
        const Vec3 p2 = rotXY(t.c, rx, ry);
        const Vec3 n = norm3(cross3({ p1.x - p0.x, p1.y - p0.y, p1.z - p0.z },
                                    { p2.x - p0.x, p2.y - p0.y, p2.z - p0.z }));
        const double ndl = std::abs(dot3(n, light));
        const double shade = 0.38 + 0.62 * ndl;
        const double spec = std::pow(ndl, 14.0) * 18.0;

        auto proj = [&](Vec3 p) {
            const double persp = 3.2 / std::max(0.8, 3.2 - p.z * 0.75);
            return Vec3{ cx + p.x * minDim * persp, cy + p.y * minDim * persp, p.z };
        };
        const Vec3 s0 = proj(p0), s1 = proj(p1), s2 = proj(p2);
        const double area = (s1.x - s0.x) * (s2.y - s0.y) - (s2.x - s0.x) * (s1.y - s0.y);
        if (std::abs(area) < 0.5) continue;
        const double invArea = 1.0 / area;

        const int x0 = std::clamp(static_cast<int>(std::floor(std::min({ s0.x, s1.x, s2.x }))), 0, sw - 1);
        const int x1 = std::clamp(static_cast<int>(std::ceil(std::max({ s0.x, s1.x, s2.x }))), 0, sw - 1);
        const int y0 = std::clamp(static_cast<int>(std::floor(std::min({ s0.y, s1.y, s2.y }))), 0, sh - 1);
        const int y1 = std::clamp(static_cast<int>(std::ceil(std::max({ s0.y, s1.y, s2.y }))), 0, sh - 1);

        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const double px = x + 0.5, py = y + 0.5;
                const double w0 = ((s1.x - px) * (s2.y - py) - (s2.x - px) * (s1.y - py)) * invArea;
                const double w1 = ((s2.x - px) * (s0.y - py) - (s0.x - px) * (s2.y - py)) * invArea;
                const double w2 = 1.0 - w0 - w1;
                if (w0 < -0.001 || w1 < -0.001 || w2 < -0.001) continue;
                const float z = static_cast<float>(w0 * s0.z + w1 * s1.z + w2 * s2.z);
                const size_t zi = static_cast<size_t>(y) * sw + x;
                if (z <= zbuf[zi]) continue;
                zbuf[zi] = z;
                const double u = std::clamp(w0 * t.ua + w1 * t.ub + w2 * t.uc, 0.0, 1.0) * (w - 1);
                const double v = std::clamp(w0 * t.va + w1 * t.vb + w2 * t.vc, 0.0, 1.0) * (h - 1);
                uchar sp[4];
                sampleBilinearRgba(srcBits, w, h, srcBpl, u, v, sp);
                uint8_t* dp = ssRgba.data() + zi * 4;
                dp[0] = clampU8(sp[0] * shade + spec);
                dp[1] = clampU8(sp[1] * shade + spec);
                dp[2] = clampU8(sp[2] * shade + spec);
                dp[3] = sp[3];
            }
        }
    }

    QImage out(w, h, QImage::Format_RGBA8888);
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    parallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < w; ++x) {
                const uint8_t* p00 = ssRgba.data() + (static_cast<size_t>(y * 2) * sw + x * 2) * 4;
                const uint8_t* p10 = p00 + 4;
                const uint8_t* p01 = p00 + static_cast<size_t>(sw) * 4;
                const uint8_t* p11 = p01 + 4;
                const int aSum = p00[3] + p10[3] + p01[3] + p11[3];
                uchar* dp = dstRow + x * 4;
                if (aSum == 0) {
                    dp[0] = dp[1] = dp[2] = dp[3] = 0;
                } else {
                    const int rSum = p00[0] * p00[3] + p10[0] * p10[3] + p01[0] * p01[3] + p11[0] * p11[3];
                    const int gSum = p00[1] * p00[3] + p10[1] * p10[3] + p01[1] * p01[3] + p11[1] * p11[3];
                    const int bSum = p00[2] * p00[3] + p10[2] * p10[3] + p01[2] * p01[3] + p11[2] * p11[3];
                    dp[0] = static_cast<uchar>(rSum / aSum);
                    dp[1] = static_cast<uchar>(gSum / aSum);
                    dp[2] = static_cast<uchar>(bSum / aSum);
                    dp[3] = static_cast<uchar>(aSum / 4);
                }
            }
        }
    });
    img = std::move(out);
}

void addQuad(std::vector<Tri3D>& out, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3) {
    out.push_back({ p0, p1, p2, 0, 0, 1, 0, 1, 1 });
    out.push_back({ p0, p2, p3, 0, 0, 1, 1, 0, 1 });
}

void addBox(std::vector<Tri3D>& out, double hx, double hy, double hz, double cx = 0, double cy = 0, double cz = 0, double explode = 0) {
    auto v = [&](double sx, double sy, double sz) { return Vec3{ cx + sx * hx, cy + sy * hy, cz + sz * hz }; };
    addQuad(out, v(-1, -1, 1 + explode), v(1, -1, 1 + explode), v(1, 1, 1 + explode), v(-1, 1, 1 + explode));
    addQuad(out, v(1, -1, -1 - explode), v(-1, -1, -1 - explode), v(-1, 1, -1 - explode), v(1, 1, -1 - explode));
    addQuad(out, v(1 + explode, -1, 1), v(1 + explode, -1, -1), v(1 + explode, 1, -1), v(1 + explode, 1, 1));
    addQuad(out, v(-1 - explode, -1, -1), v(-1 - explode, -1, 1), v(-1 - explode, 1, 1), v(-1 - explode, 1, -1));
    addQuad(out, v(-1, -1 - explode, -1), v(1, -1 - explode, -1), v(1, -1 - explode, 1), v(-1, -1 - explode, 1));
    addQuad(out, v(-1, 1 + explode, 1), v(1, 1 + explode, 1), v(1, 1 + explode, -1), v(-1, 1 + explode, -1));
}

void addPrism(std::vector<Tri3D>& out, const std::vector<std::pair<double, double>>& poly, double halfZ) {
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto [x0, y0] = poly[i];
        const auto [x1, y1] = poly[(i + 1) % n];
        out.push_back({ { 0, 0, halfZ }, { x0, y0, halfZ }, { x1, y1, halfZ }, 0.5, 0.5, x0 * 0.5 + 0.5, y0 * 0.5 + 0.5, x1 * 0.5 + 0.5, y1 * 0.5 + 0.5 });
        out.push_back({ { 0, 0, -halfZ }, { x1, y1, -halfZ }, { x0, y0, -halfZ }, 0.5, 0.5, x1 * 0.5 + 0.5, y1 * 0.5 + 0.5, x0 * 0.5 + 0.5, y0 * 0.5 + 0.5 });
        addQuad(out, { x0, y0, halfZ }, { x1, y1, halfZ }, { x1, y1, -halfZ }, { x0, y0, -halfZ });
    }
}

void applyAffineTransform(QImage& img, double offX, double offY, double scX, double scY, double angleDeg) {
    const int w = img.width(), h = img.height();
    const double cx = (w - 1) * 0.5, cy = (h - 1) * 0.5;
    const double hw = std::max(1.0, w * 0.5), hh = std::max(1.0, h * 0.5);
    const double safeSx = std::max(0.05, scX);
    const double safeSy = std::max(0.05, scY);
    const double fRad = qDegreesToRadians(angleDeg);
    const double fca = std::cos(fRad), fsa = std::sin(fRad);
    double maxAbsX = hw;
    double maxAbsY = hh;
    const double kCorners[4][2] = { {-hw, -hh}, {hw, -hh}, {-hw, hh}, {hw, hh} };
    for (const auto& c : kCorners) {
        const double sx = c[0] * safeSx;
        const double sy = c[1] * safeSy;
        const double rx = sx * fca - sy * fsa + offX;
        const double ry = sx * fsa + sy * fca + offY;
        maxAbsX = std::max(maxAbsX, std::abs(rx));
        maxAbsY = std::max(maxAbsY, std::abs(ry));
    }
    const int outW = std::clamp(static_cast<int>(std::ceil(maxAbsX * 2.0)) + 4, w, 3840);
    const int outH = std::clamp(static_cast<int>(std::ceil(maxAbsY * 2.0)) + 4, h, 3840);
    const double outCx = (outW - 1) * 0.5, outCy = (outH - 1) * 0.5;
    QImage out(outW, outH, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    const uchar* srcBits = img.constBits();
    const int srcBpl = img.bytesPerLine();
    uchar* dstBits = out.bits();
    const int dstBpl = out.bytesPerLine();
    const double rad = -fRad;
    const double ca = std::cos(rad), sa = std::sin(rad);
    const double invSx = 1.0 / safeSx;
    const double invSy = 1.0 / safeSy;
    parallelForRows(outH, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
            for (int x = 0; x < outW; ++x) {
                const double dx = x - outCx - offX;
                const double dy = y - outCy - offY;
                const double sx = cx + (dx * ca - dy * sa) * invSx;
                const double sy = cy + (dx * sa + dy * ca) * invSy;
                if (sx < -1.0 || sy < -1.0 || sx > w || sy > h) continue;
                const double ex = std::min({ sx + 1.0, static_cast<double>(w) - sx, 1.0 });
                const double ey = std::min({ sy + 1.0, static_cast<double>(h) - sy, 1.0 });
                const double edgeAa = std::clamp(std::min(ex, ey), 0.0, 1.0);
                uchar sp[4];
                sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                uchar* dp = dstRow + x * 4;
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = clampU8(sp[3] * edgeAa);
            }
        }
    });
    img = std::move(out);
}

}

bool runExtendedEffectB(QImage& image, const LayerEffect& effect, double scale, double timeSec) {
    const QString& t = effect.type;
    const int w = image.width();
    const int h = image.height();
    if (w <= 0 || h <= 0) return false;
    const double cx = (w - 1) * 0.5;
    const double cy = (h - 1) * 0.5;
    const double minDim = static_cast<double>(std::min(w, h));

    if (t == QStringLiteral("displacement_map") || t == QStringLiteral("polar_displacement_map")) {
        const bool polar = (t == QStringLiteral("polar_displacement_map"));
        const double p1 = effect.param1 * scale;
        const double p2 = polar ? qDegreesToRadians(effect.param2) : effect.param2 * scale;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double disp = lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + x * 4) - 0.5;
                    double sx, sy;
                    if (polar) {
                        const double rx = x - cx, ry = y - cy;
                        const double r = std::hypot(rx, ry) + disp * p1;
                        const double a = std::atan2(ry, rx) + disp * p2;
                        sx = cx + std::cos(a) * r;
                        sy = cy + std::sin(a) * r;
                    } else {
                        sx = x + disp * p1;
                        sy = y + disp * p2;
                    }
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("bend") || t == QStringLiteral("curl")) {
        const bool isCurl = (t == QStringLiteral("curl"));
        const double ang = qDegreesToRadians(std::clamp(effect.param1, -360.0, 360.0));
        if (std::abs(ang) < 0.01) return true;
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const double radius = isCurl ? (minDim * std::clamp(effect.param2, 0.1, 1.0) * 0.45) : (w / std::max(0.15, std::abs(ang)));
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (x - cx) / std::max(1.0, w * 0.5);
                    double sx = x, sy = y;
                    if (isCurl) {
                        const double u = std::clamp((nx - 0.1) * 1.4, 0.0, 1.0);
                        const double a = u * ang;
                        const double rx = x - cx, ry = y - cy;
                        sx = cx + rx * std::cos(a) - ry * std::sin(a) * 0.65;
                        sy = cy + rx * std::sin(a) * 0.65 + ry * std::cos(a);
                    } else {
                        const double arcY = (1.0 - std::cos(nx * ang * 0.5)) * radius * (ang >= 0 ? 1.0 : -1.0) * 0.55;
                        sx = x;
                        sy = y + arcY;
                    }
                    if (sx < 0 || sx >= w - 1 || sy < 0 || sy >= h - 1) continue;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("tile_shift") || t == QStringLiteral("tile_rotate")) {
        const bool rot = (t == QStringLiteral("tile_rotate"));
        const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 2, 12);
        const double p2 = effect.param2;
        const double rad = rot ? qDegreesToRadians(p2) : qDegreesToRadians(effect.param3);
        const double cellW = static_cast<double>(w) / cnt;
        const double cellH = static_cast<double>(h) / cnt;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const double ca = std::cos(rad), sa = std::sin(rad);
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                const int ty = static_cast<int>(y / cellH);
                for (int x = 0; x < w; ++x) {
                    const int tx = static_cast<int>(x / cellW);
                    double sx = x, sy = y;
                    if (rot) {
                        const double tcx = (tx + 0.5) * cellW, tcy = (ty + 0.5) * cellH;
                        const double dx = x - tcx, dy = y - tcy;
                        sx = tcx + dx * ca - dy * sa;
                        sy = tcy + dx * sa + dy * ca;
                    } else {
                        const double dir = ((tx + ty) % 2 == 0) ? 1.0 : -1.0;
                        sx = x + dir * ca * p2 * cellW;
                        sy = y + dir * sa * p2 * cellH;
                    }
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("hexagon_tile_shift") || t == QStringLiteral("hexagon_tiling") || t == QStringLiteral("hexagon_tile_rotate")) {
        const double size = (t == QStringLiteral("hexagon_tiling"))
            ? std::max(8.0, minDim / (std::clamp(effect.param1, 1.0, 8.0) * 2.5))
            : std::max(8.0, effect.param1 * scale);
        const double p2 = effect.param2;
        const double rad = qDegreesToRadians(p2);
        const double ca = std::cos(rad), sa = std::sin(rad);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double hcx, hcy;
                    int hx, hy;
                    hexCellCenter(x, y, size, hcx, hcy, hx, hy);
                    double sx = x, sy = y;
                    if (t == QStringLiteral("hexagon_tile_shift")) {
                        const double ox = (hash01(hx, hy, 11) - 0.5) * 2.0 * p2 * scale;
                        const double oy = (hash01(hx, hy, 29) - 0.5) * 2.0 * p2 * scale;
                        sx = x + ox; sy = y + oy;
                    } else if (t == QStringLiteral("hexagon_tile_rotate")) {
                        const double dx = x - hcx, dy = y - hcy;
                        sx = hcx + dx * ca - dy * sa;
                        sy = hcy + dx * sa + dy * ca;
                    } else {
                        const double lx = (x - hcx) / (size * 1.732) + 0.5;
                        const double ly = (y - hcy) / (size * 1.732) + 0.5;
                        sx = lx * (w - 1);
                        sy = ly * (h - 1);
                    }
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("mirror")) {
        const double rad = qDegreesToRadians(effect.param1);
        const double off = std::clamp(effect.param2, -1.0, 1.0) * minDim * 0.4;
        const double nx = std::cos(rad), ny = std::sin(rad);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double d = (x - cx) * nx + (y - cy) * ny - off;
                    const double sx = d < 0 ? (x - 2.0 * d * nx) : x;
                    const double sy = d < 0 ? (y - 2.0 * d * ny) : y;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("circular_ripple")) {
        const double str = std::clamp(effect.param1, 0.0, 40.0) * scale;
        const double freq = std::clamp(effect.param2, 1.0, 20.0) * 0.25;
        const double phase = effect.param3 + timeSec * 4.0;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx, dy = y - cy;
                    const double r = std::max(0.001, std::hypot(dx, dy));
                    const double wave = std::sin(r * freq * 0.35 - phase) * str;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, x + (dx / r) * wave, y + (dy / r) * wave, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("omino_glass") || t == QStringLiteral("inner_pinch_bulge") || t == QStringLiteral("magnify_background")) {
        const bool isMag = (t == QStringLiteral("magnify_background"));
        const bool isOmino = (t == QStringLiteral("omino_glass"));
        const double radius = std::clamp(isMag ? effect.param2 : (isOmino ? effect.param1 : effect.param2), 0.1, 0.9) * minDim * 0.5;
        const double strength = isMag ? std::clamp(effect.param1, 1.0, 4.0) : (isOmino ? effect.param2 : effect.param1);
        const double lcx = cx + (isOmino || isMag ? std::clamp(effect.param3, -1.0, 1.0) * w * 0.35 : 0.0);
        const double lcy = cy + (isOmino || isMag ? std::clamp(effect.param4, -1.0, 1.0) * h * 0.35 : 0.0);
        QImage out = image.copy();
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - lcx, dy = y - lcy;
                    const double r = std::hypot(dx, dy);
                    if (r >= radius) continue;
                    const double rn = r / std::max(1.0, radius);
                    const double factor = isMag ? (1.0 / strength) : std::pow(rn, std::clamp(1.0 - strength * 0.85, 0.25, 2.5)) / std::max(0.001, rn);
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, lcx + dx * factor, lcy + dy * factor, sp);
                    uchar* dp = dstRow + x * 4;
                    double rim = (isOmino || isMag) && rn > 0.92 ? (rn - 0.92) / 0.08 * 95.0 : 0.0;
                    if (isOmino && rn < 0.75) rim += std::max(0.0, (-dx - dy) / radius) * 35.0;
                    dp[0] = clampU8(sp[0] + rim);
                    dp[1] = clampU8(sp[1] + rim);
                    dp[2] = clampU8(sp[2] + rim);
                    dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("kaleidoscope")) {
        const int segs = std::clamp(static_cast<int>(std::lround(effect.param1)), 3, 16);
        const double rot = qDegreesToRadians(effect.param2);
        const double sc = std::clamp(effect.param3, 0.5, 2.0);
        const double sector = 6.28318530718 / segs;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx, dy = y - cy;
                    const double r = std::hypot(dx, dy) / sc;
                    double a = std::atan2(dy, dx) - rot;
                    a = std::fmod(a, 6.28318530718);
                    if (a < 0.0) a += 6.28318530718;
                    double m = std::fmod(a, sector);
                    if (m > sector * 0.5) m = sector - m;
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, cx + std::cos(m + rot) * r, cy + std::sin(m + rot) * r, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("fractal_warp") || t == QStringLiteral("glass")) {
        const bool isGlass = (t == QStringLiteral("glass"));
        const double mag = std::clamp(effect.param1, 0.0, 60.0) * scale;
        const double invSc = isGlass ? (1.0 / std::max(6.0, effect.param2 * scale)) : (0.015 * std::clamp(effect.param2, 1.0, 4.0));
        const double phase = isGlass ? 0.0 : (effect.param3 + timeSec * 1.1);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double n1 = smoothNoise2D(x * invSc + phase, y * invSc + 5.2) - 0.5;
                    const double n2 = smoothNoise2D(x * invSc * 2.1 + 17.4, y * invSc * 2.1 - phase) - 0.5;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, x + (n1 + n2 * 0.5) * mag * 2.0, y + (n2 - n1 * 0.5) * mag * 2.0, sp);
                    uchar* dp = dstRow + x * 4;
                    const double hi = isGlass ? std::max(0.0, n1) * effect.param3 * 80.0 : 0.0;
                    dp[0] = clampU8(sp[0] + hi);
                    dp[1] = clampU8(sp[1] + hi);
                    dp[2] = clampU8(sp[2] + hi);
                    dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("stretch_segment")) {
        const double st = std::clamp(effect.param1, 0.0, 0.8);
        const double rad = qDegreesToRadians(effect.param2);
        const double pos = std::clamp(effect.param3, -0.8, 0.8);
        const double ca = std::cos(rad), sa = std::sin(rad);
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (x - cx) / std::max(1.0, w * 0.5);
                    const double ny = (y - cy) / std::max(1.0, h * 0.5);
                    double u = nx * ca + ny * sa;
                    const double v = -nx * sa + ny * ca;
                    const double d = u - pos;
                    if (std::abs(d) < st) u = pos;
                    else u = pos + (d > 0 ? (d - st) : (d + st)) / std::max(0.1, 1.0 - st);
                    const double sx = cx + (u * ca - v * sa) * (w * 0.5);
                    const double sy = cy + (u * sa + v * ca) * (h * 0.5);
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("reorient_sphere_360") || t == QStringLiteral("viewer_360")) {
        const bool viewer = (t == QStringLiteral("viewer_360"));
        const double yaw = qDegreesToRadians(effect.param1);
        const double pitch = qDegreesToRadians(effect.param2);
        const double fov = viewer ? std::tan(qDegreesToRadians(std::clamp(effect.param3, 40.0, 150.0)) * 0.5) : 1.0;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    Vec3 dir;
                    if (viewer) {
                        const double nx = (static_cast<double>(x) / std::max(1, w - 1) - 0.5) * 2.0 * fov;
                        const double ny = (static_cast<double>(y) / std::max(1, h - 1) - 0.5) * 2.0 * fov * (static_cast<double>(h) / w);
                        dir = rotXY(norm3({ nx, ny, 1.0 }), pitch, yaw);
                    } else {
                        const double lon = (static_cast<double>(x) / std::max(1, w - 1) - 0.5) * 6.2831853;
                        const double lat = (static_cast<double>(y) / std::max(1, h - 1) - 0.5) * 3.14159265;
                        dir = rotXY({ std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon) }, pitch, yaw);
                    }
                    const double u = (std::atan2(dir.x, dir.z) / 6.2831853 + 0.5) * (w - 1);
                    const double v = (std::asin(std::clamp(dir.y, -1.0, 1.0)) / 3.14159265 + 0.5) * (h - 1);
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, u, v, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("polar_coordinates")) {
        const double amt = std::clamp(effect.param1, 0.0, 1.0);
        const double rot = qDegreesToRadians(effect.param2);
        const bool inv = effect.param3 >= 0.5;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    double px, py;
                    if (inv) {
                        const double a = (static_cast<double>(x) / std::max(1, w - 1)) * 6.2831853 + rot;
                        const double r = (static_cast<double>(y) / std::max(1, h - 1)) * minDim * 0.5;
                        px = cx + std::cos(a) * r;
                        py = cy + std::sin(a) * r;
                    } else {
                        const double dx = x - cx, dy = y - cy;
                        double a = std::atan2(dy, dx) - rot;
                        if (a < 0.0) a += 6.2831853;
                        px = (a / 6.2831853) * (w - 1);
                        py = std::clamp(std::hypot(dx, dy) / (minDim * 0.5), 0.0, 1.0) * (h - 1);
                    }
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, x * (1.0 - amt) + px * amt, y * (1.0 - amt) + py * amt, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("squeeze")) {
        const double str = std::clamp(effect.param1, -1.0, 1.0);
        const double rad = qDegreesToRadians(effect.param2);
        const double ca = std::cos(rad), sa = std::sin(rad);
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (x - cx) / std::max(1.0, w * 0.5);
                    const double ny = (y - cy) / std::max(1.0, h * 0.5);
                    double u = nx * ca + ny * sa;
                    const double v = -nx * sa + ny * ca;
                    const double factor = 1.0 + str * (1.0 - std::min(1.0, v * v));
                    u /= std::max(0.2, 1.0 - str * 0.55 * (1.0 - std::min(1.0, v * v)));
                    (void)factor;
                    const double sx = cx + (u * ca - v * sa) * (w * 0.5);
                    const double sy = cy + (u * sa + v * ca) * (h * 0.5);
                    if (sx < 0 || sx >= w - 1 || sy < 0 || sy >= h - 1) continue;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("swirl")) {
        const double maxA = qDegreesToRadians(std::clamp(effect.param1, -360.0, 360.0));
        const double radMax = std::clamp(effect.param2, 0.1, 1.0) * minDim * 0.55;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx, dy = y - cy;
                    const double r = std::hypot(dx, dy);
                    double sx = x, sy = y;
                    if (r < radMax) {
                        const double f = 1.0 - r / radMax;
                        const double a = maxA * f * f;
                        sx = cx + dx * std::cos(a) - dy * std::sin(a);
                        sy = cy + dx * std::sin(a) + dy * std::cos(a);
                    }
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("grunge")) {
        const double str = std::clamp(effect.param1, 0.0, 1.0);
        const double invSc = 1.0 / std::max(4.0, effect.param2 * scale);
        const double seed = effect.param3 * 7.3;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    const double n = smoothNoise2D(x * invSc + seed, y * invSc) * 0.65 +
                                     smoothNoise2D(x * invSc * 3.2, y * invSc * 3.2 + seed) * 0.35;
                    const double scratch = hash01(x / 2, static_cast<int>(seed), 13) > 0.985 ? 0.35 : 0.0;
                    const double dust = 1.0 - (1.0 - n) * str * 0.65;
                    uchar* p = row + x * 4;
                    p[0] = clampU8(p[0] * dust + scratch * 120.0 * str + 25.0 * str * n);
                    p[1] = clampU8(p[1] * dust + scratch * 105.0 * str + 16.0 * str * n);
                    p[2] = clampU8(p[2] * dust + scratch * 85.0 * str + 6.0 * str * n);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("checker") || t == QStringLiteral("grid") ||
        t == QStringLiteral("stripes") || t == QStringLiteral("radial_rays") ||
        t == QStringLiteral("dots") || t == QStringLiteral("hexagon_array")) {
        const QColor col = safeColor(effect.colorParam, QColor(59, 130, 246));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    double k = 0.0;
                    double mix = 1.0;
                    QColor bg(248, 250, 252);
                    if (t == QStringLiteral("checker")) {
                        const double step = std::max(4.0, minDim / std::clamp(effect.param1, 2.0, 24.0));
                        k = (((static_cast<int>(x / step) + static_cast<int>(y / step)) & 1) == 0) ? 1.0 : 0.0;
                        mix = std::clamp(effect.param2, 0.0, 1.0);
                    } else if (t == QStringLiteral("grid")) {
                        const double sp = std::max(8.0, effect.param1 * scale);
                        const double lw = std::max(1.0, effect.param2 * scale);
                        const double gx = std::fmod(x, sp), gy = std::fmod(y, sp);
                        k = (gx < lw || gy < lw) ? 1.0 : 0.0;
                        mix = std::clamp(effect.param3, 0.0, 1.0);
                        bg = QColor(37, 99, 235);
                    } else if (t == QStringLiteral("stripes")) {
                        const double cnt = std::clamp(effect.param1, 2.0, 32.0);
                        const double rad = qDegreesToRadians(effect.param2);
                        const double u = ((x * std::cos(rad) + y * std::sin(rad)) / minDim) * cnt;
                        const double frac = u - std::floor(u);
                        k = frac < std::clamp(effect.param3, 0.1, 0.9) ? 1.0 : 0.0;
                    } else if (t == QStringLiteral("radial_rays")) {
                        const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 3, 32);
                        const double ang = std::atan2(y - cy, x - cx) - qDegreesToRadians(effect.param2);
                        const double sec = 6.2831853 / (cnt * 2);
                        double a = std::fmod(ang, 6.2831853);
                        if (a < 0.0) a += 6.2831853;
                        k = (static_cast<int>(a / sec) & 1) == 0 ? 1.0 : 0.0;
                        mix = std::clamp(effect.param3, 0.0, 1.0);
                    } else if (t == QStringLiteral("dots")) {
                        const double sp = std::max(8.0, effect.param1 * scale);
                        const double rad = sp * std::clamp(effect.param2, 0.1, 0.6);
                        const int gx = static_cast<int>(std::floor(x / sp));
                        const int gy = static_cast<int>(std::floor(y / sp));
                        const double dx = (gx + 0.5 + (hash01(gx, gy, 3) - 0.5) * 0.4) * sp;
                        const double dy = (gy + 0.5 + (hash01(gx, gy, 7) - 0.5) * 0.4) * sp;
                        const bool hit = std::hypot(x - dx, y - dy) < rad;
                        mix = std::clamp(effect.param3, 0.0, 1.0);
                        if (hit) {
                            const double pick = hash01(gx, gy, 19);
                            const QColor dc = pick < 0.33 ? QColor(248, 250, 252) : (pick < 0.66 ? QColor(245, 158, 11) : QColor(148, 163, 184));
                            p[0] = clampU8(p[0] * (1.0 - mix) + dc.red() * mix);
                            p[1] = clampU8(p[1] * (1.0 - mix) + dc.green() * mix);
                            p[2] = clampU8(p[2] * (1.0 - mix) + dc.blue() * mix);
                            p[3] = 255;
                            continue;
                        }
                        bg = col;
                        k = 0.0;
                    } else {
                        const double sz = std::max(10.0, effect.param1 * scale);
                        double hcx, hcy;
                        int hx, hy;
                        hexCellCenter(x, y, sz, hcx, hcy, hx, hy);
                        const double shade = 0.45 + 0.55 * hash01(hx, hy, 41);
                        mix = std::clamp(effect.param2, 0.0, 1.0);
                        p[0] = clampU8(p[0] * (1.0 - mix) + (col.red() * shade + 240.0 * (1.0 - shade)) * mix);
                        p[1] = clampU8(p[1] * (1.0 - mix) + (col.green() * shade + 245.0 * (1.0 - shade)) * mix);
                        p[2] = clampU8(p[2] * (1.0 - mix) + (col.blue() * shade + 255.0 * (1.0 - shade)) * mix);
                        p[3] = 255;
                        continue;
                    }
                    const double rr = bg.red() * (1.0 - k) + col.red() * k;
                    const double gg = bg.green() * (1.0 - k) + col.green() * k;
                    const double bb = bg.blue() * (1.0 - k) + col.blue() * k;
                    p[0] = clampU8(p[0] * (1.0 - mix) + rr * mix);
                    p[1] = clampU8(p[1] * (1.0 - mix) + gg * mix);
                    p[2] = clampU8(p[2] * (1.0 - mix) + bb * mix);
                    p[3] = 255;
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("energy_beam") || t == QStringLiteral("lens_flare") || t == QStringLiteral("star_burst")) {
        const QColor col = safeColor(effect.colorParam, QColor(56, 189, 248));
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        if (t == QStringLiteral("energy_beam")) {
            const double rad = qDegreesToRadians(effect.param1);
            const double thick = std::max(1.0, effect.param2 * scale);
            const bool cross = effect.param3 >= 0.5;
            const double ca = std::cos(rad), sa = std::sin(rad);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const double dx = x - cx, dy = y - cy;
                        const double d1 = std::abs(dx * sa - dy * ca);
                        const double d2 = cross ? std::abs(dx * ca + dy * sa) : 1e6;
                        const double g1 = std::exp(-(d1 * d1) / (thick * thick * 2.5));
                        const double g2 = cross ? std::exp(-(d2 * d2) / (thick * thick * 2.5)) : 0.0;
                        const double g = std::min(1.0, g1 + g2);
                        const double core = std::min(1.0, std::exp(-d1 * d1 / (thick * thick * 0.25)) + (cross ? std::exp(-d2 * d2 / (thick * thick * 0.25)) : 0.0));
                        uchar* p = row + x * 4;
                        p[0] = clampU8(p[0] * 0.2 + col.red() * g + 255.0 * core);
                        p[1] = clampU8(p[1] * 0.2 + col.green() * g + 255.0 * core);
                        p[2] = clampU8(p[2] * 0.2 + col.blue() * g + 255.0 * core);
                        p[3] = 255;
                    }
                }
            });
        } else if (t == QStringLiteral("lens_flare")) {
            const double gain = std::clamp(effect.param1, 0.0, 2.0);
            const double fx = cx + std::clamp(effect.param2, -1.0, 1.0) * w * 0.45;
            const double fy = cy + std::clamp(effect.param3, -1.0, 1.0) * h * 0.45;
            const double gx1 = cx - (fx - cx) * 0.55, gy1 = cy - (fy - cy) * 0.55;
            const double gx2 = cx - (fx - cx) * 1.15, gy2 = cy - (fy - cy) * 1.15;
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const double d = std::hypot(x - fx, y - fy) / (minDim * 0.35);
                        const double sun = std::exp(-d * 3.2) + std::exp(-d * d * 24.0) * 1.4;
                        const double streak = std::exp(-std::abs(y - fy) * 0.25) * std::exp(-std::abs(x - fx) / (w * 0.35)) * 0.65;
                        const double ghost1 = std::max(0.0, 1.0 - std::hypot(x - gx1, y - gy1) / (minDim * 0.14)) * 0.45;
                        const double ghost2 = std::max(0.0, 1.0 - std::hypot(x - gx2, y - gy2) / (minDim * 0.09)) * 0.35;
                        const double v = (sun + streak) * gain;
                        uchar* p = row + x * 4;
                        p[0] = clampU8(p[0] + (col.red() * v + 110.0 * ghost1 + 190.0 * ghost2));
                        p[1] = clampU8(p[1] + (col.green() * v + 220.0 * ghost1 + 160.0 * ghost2));
                        p[2] = clampU8(p[2] + (col.blue() * v + 255.0 * ghost1 + 255.0 * ghost2));
                        p[3] = 255;
                    }
                }
            });
        } else {
            const int pts = std::clamp(static_cast<int>(std::lround(effect.param1)), 4, 12);
            const double sz = std::clamp(effect.param2, 0.1, 1.0) * minDim * 0.45;
            const double rot = qDegreesToRadians(effect.param3);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const double dx = x - cx, dy = y - cy;
                        const double r = std::hypot(dx, dy) / std::max(1.0, sz);
                        const double a = std::atan2(dy, dx) - rot;
                        const double ray = std::pow(std::abs(std::cos(a * pts * 0.5)), 10.0) * std::exp(-r * 1.5);
                        const double core = std::exp(-r * r * 14.0) * 1.3;
                        const double v = std::min(1.5, ray + core);
                        uchar* p = row + x * 4;
                        p[0] = clampU8(p[0] * 0.15 + col.red() * v + 255.0 * core);
                        p[1] = clampU8(p[1] * 0.15 + col.green() * v + 255.0 * core);
                        p[2] = clampU8(p[2] * 0.15 + col.blue() * v + 255.0 * core);
                        p[3] = 255;
                    }
                }
            });
        }
        return true;
    }
    if (t == QStringLiteral("starfield") || t == QStringLiteral("simple_starfield")) {
        const bool rich = (t == QStringLiteral("starfield"));
        const double density = std::clamp(effect.param1, 0.1, 1.0);
        const double drift = timeSec * effect.param2 * 18.0;
        const double bright = rich ? std::clamp(effect.param3, 0.2, 2.0) : 1.0;
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    const int sx = static_cast<int>(std::floor(x + drift));
                    const double h1 = hash01(sx, y, 101);
                    const double h2 = hash01(sx / 2, y / 2, 211);
                    double star = (h1 > 1.0 - density * 0.012) ? (h1 - (1.0 - density * 0.012)) * 120.0 : 0.0;
                    if (rich && h2 > 1.0 - density * 0.004) star += 0.9;
                    const double neb = rich ? smoothNoise2D(x * 0.018, y * 0.018) : 0.0;
                    uchar* p = row + x * 4;
                    p[0] = clampU8(neb * 28.0 + star * 230.0 * bright);
                    p[1] = clampU8(neb * 52.0 + star * 242.0 * bright);
                    p[2] = clampU8(neb * 82.0 + star * 255.0 * bright);
                    p[3] = 255;
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("block_noise") || t == QStringLiteral("clouds") ||
        t == QStringLiteral("turbulence") || t == QStringLiteral("fractal_ridges") ||
        t == QStringLiteral("iridescence") || t == QStringLiteral("voronoi_cells") ||
        t == QStringLiteral("contour_strips") || t == QStringLiteral("omino_diffusion")) {
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        if (t == QStringLiteral("block_noise")) {
            const int bs = std::max(4, static_cast<int>(std::lround(effect.param1 * scale)));
            const double mix = std::clamp(effect.param2, 0.0, 1.0);
            const int seed = static_cast<int>(std::lround(effect.param3 * 7.0 + timeSec * 8.0));
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const int bx = x / bs, by = y / bs;
                        const double r = hash01(bx, by, seed) * 255.0;
                        const double g = hash01(bx, by, seed + 17) * 255.0;
                        const double b = hash01(bx, by, seed + 37) * 255.0;
                        uchar* p = row + x * 4;
                        p[0] = clampU8(p[0] * (1.0 - mix) + r * mix);
                        p[1] = clampU8(p[1] * (1.0 - mix) + g * mix);
                        p[2] = clampU8(p[2] * (1.0 - mix) + b * mix);
                        p[3] = 255;
                    }
                }
            });
        } else if (t == QStringLiteral("voronoi_cells")) {
            const double cells = std::clamp(effect.param1, 3.0, 24.0);
            const double mix = std::clamp(effect.param2, 0.0, 1.0);
            const double jit = std::clamp(effect.param3, 0.0, 1.0);
            const double cellSz = minDim / cells;
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        const double gx = x / cellSz, gy = y / cellSz;
                        const int ix = static_cast<int>(std::floor(gx));
                        const int iy = static_cast<int>(std::floor(gy));
                        double best = 1e9, idShade = 0.5;
                        for (int oy = -1; oy <= 1; ++oy) {
                            for (int ox = -1; ox <= 1; ++ox) {
                                const double px = ix + ox + 0.5 + (hash01(ix + ox, iy + oy, 5) - 0.5) * jit;
                                const double py = iy + oy + 0.5 + (hash01(ix + ox, iy + oy, 11) - 0.5) * jit;
                                const double d = (gx - px) * (gx - px) + (gy - py) * (gy - py);
                                if (d < best) {
                                    best = d;
                                    idShade = hash01(ix + ox, iy + oy, 23);
                                }
                            }
                        }
                        const double val = (0.15 + idShade * 0.85) * 255.0;
                        uchar* p = row + x * 4;
                        p[0] = clampU8(p[0] * (1.0 - mix) + val * mix);
                        p[1] = clampU8(p[1] * (1.0 - mix) + val * mix);
                        p[2] = clampU8(p[2] * (1.0 - mix) + val * mix);
                        p[3] = 255;
                    }
                }
            });
        } else if (t == QStringLiteral("contour_strips")) {
            const int strips = std::clamp(static_cast<int>(std::lround(effect.param1)), 6, 48);
            const double depth = effect.param2 * scale;
            const QColor col = safeColor(effect.colorParam, QColor(37, 99, 235));
            QImage out(w, h, QImage::Format_RGBA8888);
            const uchar* srcBits = image.constBits();
            const int srcBpl = image.bytesPerLine();
            uchar* dstBits = out.bits();
            const int dstBpl = out.bytesPerLine();
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                    for (int x = 0; x < w; ++x) {
                        const double l = lumaOf(srcBits + static_cast<size_t>(y) * srcBpl + x * 4);
                        const double v = ((y - l * depth) / std::max(1.0, static_cast<double>(h))) * strips;
                        const double frac = v - std::floor(v);
                        const double k = frac < 0.45 ? 1.0 : 0.35;
                        uchar* dp = dstRow + x * 4;
                        dp[0] = clampU8(col.red() * k + 180.0 * (1.0 - k));
                        dp[1] = clampU8(col.green() * k + 210.0 * (1.0 - k));
                        dp[2] = clampU8(col.blue() * k + 255.0 * (1.0 - k));
                        dp[3] = 255;
                    }
                }
            });
            image = std::move(out);
        } else if (t == QStringLiteral("omino_diffusion")) {
            const double thr = std::clamp(effect.param1, 0.1, 0.9);
            const double mix = std::clamp(effect.param2, 0.0, 1.0);
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        uchar* p = row + x * 4;
                        const double bayer = (((x & 1) * 2 + (y & 1)) * 0.25 + ((x & 2) + (y & 2) * 2) * 0.0625);
                        const double d = (lumaOf(p) + (bayer - 0.5) * 0.65 > thr) ? 255.0 : 12.0;
                        p[0] = clampU8(p[0] * (1.0 - mix) + d * mix);
                        p[1] = clampU8(p[1] * (1.0 - mix) + d * mix);
                        p[2] = clampU8(p[2] * (1.0 - mix) + d * mix);
                    }
                }
            });
        } else {
            const double invSc = 1.0 / std::max(8.0, effect.param1 * scale);
            const double p2 = effect.param2;
            const double evo = effect.param3 + timeSec * 0.8;
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        double n1 = smoothNoise2D(x * invSc + evo, y * invSc);
                        double n2 = smoothNoise2D(x * invSc * 2.0 - evo, y * invSc * 2.0 + 7.1);
                        double n3 = smoothNoise2D(x * invSc * 4.0 + 13.3, y * invSc * 4.0 + evo);
                        double fbm = n1 * 0.57 + n2 * 0.29 + n3 * 0.14;
                        uchar* p = row + x * 4;
                        if (t == QStringLiteral("fractal_ridges")) {
                            const double r = std::pow(1.0 - std::abs(fbm * 2.0 - 1.0), p2);
                            const uchar v = clampU8(r * 255.0);
                            p[0] = p[1] = p[2] = v;
                            p[3] = 255;
                        } else if (t == QStringLiteral("iridescence")) {
                            double r, g, b;
                            hsvToRgb(fbm * 520.0 + evo * 45.0, 0.42, 0.96, r, g, b);
                            const double mix = std::clamp(p2, 0.0, 1.0);
                            p[0] = clampU8(p[0] * (1.0 - mix) + r * 255.0 * mix);
                            p[1] = clampU8(p[1] * (1.0 - mix) + g * 255.0 * mix);
                            p[2] = clampU8(p[2] * (1.0 - mix) + b * 255.0 * mix);
                            p[3] = 255;
                        } else {
                            if (t == QStringLiteral("turbulence")) fbm = std::abs(fbm * 2.0 - 1.0);
                            const double mix = std::clamp(p2, 0.0, 1.0);
                            const double v = fbm * 255.0;
                            p[0] = clampU8(p[0] * (1.0 - mix) + v * mix);
                            p[1] = clampU8(p[1] * (1.0 - mix) + v * mix);
                            p[2] = clampU8(p[2] * (1.0 - mix) + v * mix);
                            p[3] = 255;
                        }
                    }
                }
            });
        }
        return true;
    }
    if (t == QStringLiteral("ribbon") || t == QStringLiteral("lightning")) {
        const QColor col = safeColor(effect.colorParam, QColor(99, 102, 241));
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(QColor(8, 10, 16, 255));
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing, true);
        if (t == QStringLiteral("ribbon")) {
            const double freq = effect.param1;
            const double thick = std::max(2.0, effect.param2 * scale);
            const double phase = effect.param3 + timeSec * 2.5;
            for (int layer = 0; layer < 2; ++layer) {
                QPainterPath path;
                for (int i = 0; i <= 40; ++i) {
                    const double u = static_cast<double>(i) / 40.0;
                    const double px = u * w;
                    const double py = cy + std::sin(u * freq * 6.2831853 + phase + layer * 1.4) * h * (0.24 - layer * 0.05);
                    if (i == 0) path.moveTo(px, py);
                    else path.lineTo(px, py);
                }
                QColor c = layer == 0 ? col : col.lighter(135);
                painter.setPen(QPen(c, thick * (layer == 0 ? 1.0 : 0.45), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.drawPath(path);
            }
        } else {
            const double jag = std::clamp(effect.param1, 0.1, 1.0);
            const double thick = std::max(1.0, effect.param2 * scale);
            const int seed = static_cast<int>(std::lround(effect.param3 * 5.0 + timeSec * 8.0));
            QPainterPath bolt;
            bolt.moveTo(w * 0.25, 0);
            double px = w * 0.25;
            for (int i = 1; i <= 16; ++i) {
                const double py = (static_cast<double>(i) / 16.0) * h;
                px = std::clamp(px + (hash01(i, seed, 31) - 0.45) * w * 0.22 * jag, w * 0.08, w * 0.92);
                bolt.lineTo(px, py);
            }
            QColor glow = col;
            glow.setAlpha(90);
            painter.setPen(QPen(glow, thick * 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(bolt);
            painter.setPen(QPen(QColor(240, 249, 255), thick, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(bolt);
        }
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("spherize") || t == QStringLiteral("ellipsoid_3d") ||
        t == QStringLiteral("cylinder_3d") || t == QStringLiteral("torus_3d") ||
        t == QStringLiteral("ring_3d") || t == QStringLiteral("heart_3d")) {
        const double ry = qDegreesToRadians(effect.param1);
        const double rx = qDegreesToRadians(effect.param2);
        const double p3 = effect.param3;
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const double rad = minDim * 0.43 * (t == QStringLiteral("spherize") ? std::clamp(p3, 0.2, 1.0) : 1.0);
        const double aaStep = 2.0 / std::max(8.0, rad);
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double nx = (x - cx) / std::max(1.0, rad);
                    const double ny = (y - cy) / std::max(1.0, rad);
                    double u = 0.0, v = 0.0, shade = 1.0, aa = 0.0, spec = 0.0;
                    if (t == QStringLiteral("spherize") || t == QStringLiteral("ellipsoid_3d")) {
                        const double sx = nx, sy = ny / (t == QStringLiteral("ellipsoid_3d") ? std::clamp(p3, 0.3, 1.0) : 1.0);
                        const double r = std::hypot(sx, sy);
                        aa = std::clamp((1.0 - r) / aaStep + 0.5, 0.0, 1.0);
                        if (aa > 0.001) {
                            const double z = std::sqrt(std::max(0.0, 1.0 - std::min(1.0, r * r)));
                            const Vec3 p = rotXY({ sx, sy, z }, rx, ry);
                            u = std::atan2(p.x, p.z) / 3.14159265 + 0.5;
                            v = std::asin(std::clamp(p.y, -1.0, 1.0)) / 3.14159265 + 0.5;
                            const double ndl = std::max(0.0, -sx * 0.32 - sy * 0.42 + z * 0.85);
                            shade = 0.32 + 0.68 * ndl;
                            spec = std::pow(ndl, 16.0) * 32.0;
                        }
                    } else if (t == QStringLiteral("cylinder_3d")) {
                        const double ca = std::cos(rx), sa = std::sin(rx);
                        const double lx = nx * ca - ny * sa;
                        const double ly = nx * sa + ny * ca;
                        const double cr = std::clamp(p3, 0.15, 0.5) * 1.65;
                        const double ax = std::clamp((cr - std::abs(lx)) / aaStep + 0.5, 0.0, 1.0);
                        const double ay = std::clamp((0.92 - std::abs(ly)) / aaStep + 0.5, 0.0, 1.0);
                        aa = std::min(ax, ay);
                        if (aa > 0.001) {
                            const double lxC = std::clamp(lx / cr, -1.0, 1.0);
                            const double z = std::sqrt(std::max(0.0, 1.0 - lxC * lxC));
                            u = std::asin(lxC) / 3.14159265 + 0.5 + ry * 0.25;
                            v = (ly + 0.92) / 1.84;
                            shade = 0.30 + 0.70 * z;
                            spec = std::pow(std::max(0.0, z * 0.92 - lxC * 0.25), 14.0) * 28.0;
                        }
                    } else if (t == QStringLiteral("torus_3d") || t == QStringLiteral("ring_3d")) {
                        const double ex = (t == QStringLiteral("ring_3d")) ? nx * 1.45 : nx;
                        const double r = std::hypot(ex, ny);
                        const double major = 0.64;
                        const double minor = (t == QStringLiteral("ring_3d")) ? 0.22 : std::clamp(p3, 0.15, 0.45);
                        aa = std::clamp((minor - std::abs(r - major)) / aaStep + 0.5, 0.0, 1.0);
                        if (aa > 0.001) {
                            const double tVal = std::clamp((r - major) / minor, -1.0, 1.0);
                            const double z = std::sqrt(std::max(0.0, 1.0 - tVal * tVal));
                            u = std::atan2(ny, ex) / 6.2831853 + 0.5 + ry * 0.2;
                            v = std::acos(tVal) / 3.14159265;
                            const double ndl = std::max(0.0, z * 0.85 - ny * 0.28 - ex * 0.18);
                            shade = 0.28 + 0.72 * ndl;
                            spec = std::pow(ndl, 14.0) * 30.0;
                        }
                    } else {
                        const double hx = nx * 1.15;
                        const double hy = -ny * 1.15 + 0.12;
                        const double f = std::pow(hx * hx + hy * hy - 0.58, 3.0) - hx * hx * hy * hy * hy * 1.4;
                        aa = std::clamp((-f) / (aaStep * 1.8) + 0.5, 0.0, 1.0);
                        if (aa > 0.001) {
                            const double z = std::sqrt(std::clamp(-f * 3.5, 0.04, 1.0));
                            u = nx * 0.5 + 0.5 + ry * 0.15;
                            v = ny * 0.5 + 0.5;
                            shade = 0.35 + 0.65 * z;
                            spec = std::pow(z, 10.0) * 26.0;
                        }
                    }
                    if (aa <= 0.001) continue;
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, u * (w - 1), v * (h - 1), sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = clampU8(sp[0] * shade + spec);
                    dp[1] = clampU8(sp[1] * shade + spec);
                    dp[2] = clampU8(sp[2] * shade + spec);
                    dp[3] = clampU8(sp[3] * aa);
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("cube_3d") || t == QStringLiteral("box_3d") ||
        t == QStringLiteral("hollow_box_3d") || t == QStringLiteral("cross_3d") ||
        t == QStringLiteral("octahedron_3d") || t == QStringLiteral("pyramid_3d") ||
        t == QStringLiteral("hexagonal_prism_3d") || t == QStringLiteral("star_prism_3d") ||
        t == QStringLiteral("triangular_prism_3d") || t == QStringLiteral("star_polyhedron_3d")) {
        std::vector<Tri3D> tris;
        if (t == QStringLiteral("cube_3d")) {
            addBox(tris, 0.65, 0.65, 0.65);
        } else if (t == QStringLiteral("box_3d")) {
            addBox(tris, 0.42, 0.82, 0.42 * std::clamp(effect.param3, 0.2, 2.0));
        } else if (t == QStringLiteral("hollow_box_3d")) {
            addBox(tris, 0.5, 0.5, 0.5, 0, 0, 0, std::clamp(effect.param3, 0.1, 0.7));
        } else if (t == QStringLiteral("cross_3d")) {
            addBox(tris, 0.85, 0.22, 0.22);
            addBox(tris, 0.22, 0.85, 0.22);
            addBox(tris, 0.22, 0.22, 0.85);
        } else if (t == QStringLiteral("octahedron_3d")) {
            const Vec3 top{ 0, -0.9, 0 }, bot{ 0, 0.9, 0 };
            const Vec3 r[4] = { { 0.8, 0, 0 }, { 0, 0, 0.8 }, { -0.8, 0, 0 }, { 0, 0, -0.8 } };
            for (int i = 0; i < 4; ++i) {
                tris.push_back({ top, r[i], r[(i + 1) % 4], 0.5, 0, 0, 1, 1, 1 });
                tris.push_back({ bot, r[(i + 1) % 4], r[i], 0.5, 1, 1, 0, 0, 0 });
            }
        } else if (t == QStringLiteral("pyramid_3d")) {
            const Vec3 apex{ 0, -0.82, 0 };
            const Vec3 b[4] = { { -0.78, 0.62, 0.78 }, { 0.78, 0.62, 0.78 }, { 0.78, 0.62, -0.78 }, { -0.78, 0.62, -0.78 } };
            for (int i = 0; i < 4; ++i) tris.push_back({ apex, b[i], b[(i + 1) % 4], 0.5, 0, 0, 1, 1, 1 });
            addQuad(tris, b[0], b[3], b[2], b[1]);
        } else if (t == QStringLiteral("hexagonal_prism_3d") || t == QStringLiteral("triangular_prism_3d")) {
            const int sides = (t == QStringLiteral("hexagonal_prism_3d")) ? 6 : 3;
            std::vector<std::pair<double, double>> poly;
            for (int i = 0; i < sides; ++i) {
                const double a = (static_cast<double>(i) / sides) * 6.2831853 - 1.5708;
                poly.push_back({ std::cos(a) * 0.75, std::sin(a) * 0.75 });
            }
            addPrism(tris, poly, sides == 3 ? 0.85 : 0.42);
        } else if (t == QStringLiteral("star_prism_3d") || t == QStringLiteral("star_polyhedron_3d")) {
            std::vector<std::pair<double, double>> poly;
            for (int i = 0; i < 10; ++i) {
                const double a = (static_cast<double>(i) / 10.0) * 6.2831853 - 1.5708;
                const double rad = (i % 2 == 0) ? 0.88 : 0.38;
                poly.push_back({ std::cos(a) * rad, std::sin(a) * rad });
            }
            if (t == QStringLiteral("star_polyhedron_3d")) {
                for (size_t i = 0; i < poly.size(); ++i) {
                    const auto [x0, y0] = poly[i];
                    const auto [x1, y1] = poly[(i + 1) % poly.size()];
                    tris.push_back({ { 0, 0, 0.48 }, { x0, y0, 0 }, { x1, y1, 0 }, 0.5, 0.5, x0 * 0.5 + 0.5, y0 * 0.5 + 0.5, x1 * 0.5 + 0.5, y1 * 0.5 + 0.5 });
                    tris.push_back({ { 0, 0, -0.48 }, { x1, y1, 0 }, { x0, y0, 0 }, 0.5, 0.5, x1 * 0.5 + 0.5, y1 * 0.5 + 0.5, x0 * 0.5 + 0.5, y0 * 0.5 + 0.5 });
                }
            } else {
                addPrism(tris, poly, std::clamp(effect.param2, 0.1, 0.8) * 0.65);
            }
        }
        const double sc = (t == QStringLiteral("cube_3d") || t == QStringLiteral("cross_3d")) ? effect.param3 : 0.92;
        const double rx = (t == QStringLiteral("star_prism_3d")) ? 14.0 : effect.param2;
        renderTexturedMesh3D(image, tris, rx, effect.param1, sc);
        return true;
    }
    if (t == QStringLiteral("page_curl")) {
        const double prog = std::clamp(effect.param1, 0.0, 1.0);
        const double rad = qDegreesToRadians(effect.param2);
        const double curlR = std::max(0.05, effect.param3) * minDim;
        const double nx = std::cos(rad), ny = std::sin(rad);
        const double axisPos = (1.0 - prog * 1.4) * minDim * 0.5;
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double d = (x - cx) * nx + (y - cy) * ny - axisPos;
                    uchar* dp = dstRow + x * 4;
                    if (d < 0.0) {
                        const uchar* sp = srcBits + static_cast<size_t>(y) * srcBpl + x * 4;
                        const double sh = (d > -curlR * 0.45) ? (0.65 + 0.35 * (-d / (curlR * 0.45))) : 1.0;
                        dp[0] = clampU8(sp[0] * sh);
                        dp[1] = clampU8(sp[1] * sh);
                        dp[2] = clampU8(sp[2] * sh);
                        dp[3] = sp[3];
                    } else if (d < curlR) {
                        const double arc = std::asin(std::clamp(d / curlR, 0.0, 1.0)) * curlR;
                        const double sx = x - (d + arc) * nx;
                        const double sy = y - (d + arc) * ny;
                        if (sx >= 0 && sx < w - 1 && sy >= 0 && sy < h - 1) {
                            uchar sp[4];
                            sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                            const double hi = 0.55 + 0.55 * std::cos((d / curlR) * 1.5708);
                            dp[0] = clampU8(sp[0] * hi + 35.0 * (1.0 - d / curlR));
                            dp[1] = clampU8(sp[1] * hi + 35.0 * (1.0 - d / curlR));
                            dp[2] = clampU8(sp[2] * hi + 35.0 * (1.0 - d / curlR));
                            dp[3] = sp[3];
                        }
                    }
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("flip_layer")) {
        const double ang = qDegreesToRadians(effect.param1);
        const double axis = qDegreesToRadians(effect.param2);
        const double persp = std::clamp(effect.param3, 0.0, 1.0);
        const double ca = std::cos(axis), sa = std::sin(axis);
        const double cosF = std::cos(ang), sinF = std::sin(ang);
        const double sgn = (cosF >= 0.0) ? 1.0 : -1.0;
        const double hw = std::max(1.0, w * 0.5);
        const double hh = std::max(1.0, h * 0.5);
        double maxAbsX = hw;
        double maxAbsY = hh;
        const double kCorners[4][2] = { {-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0} };
        for (const auto& c : kCorners) {
            const double su = c[0];
            const double sv = c[1];
            const double denomU = std::max(0.2, 1.0 - su * sgn * sinF * persp * 0.45);
            const double u = std::clamp((su * sgn * std::abs(cosF)) / denomU, -3.5, 3.5);
            const double v = sv * std::max(0.35, 1.0 - u * sinF * persp * 0.35);
            const double px = (u * ca - v * sa) * hw;
            const double py = (u * sa + v * ca) * hh;
            maxAbsX = std::max(maxAbsX, std::abs(px));
            maxAbsY = std::max(maxAbsY, std::abs(py));
        }
        const bool expanded = (maxAbsX > hw + 0.5) || (maxAbsY > hh + 0.5);
        const int outW = expanded ? std::clamp(static_cast<int>(std::ceil(maxAbsX * 2.0)) + 8, w, 3840) : w;
        const int outH = expanded ? std::clamp(static_cast<int>(std::ceil(maxAbsY * 2.0)) + 8, h, 3840) : h;
        const double outCx = (outW - 1) * 0.5;
        const double outCy = (outH - 1) * 0.5;
        QImage out(outW, outH, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        const double shade = 0.45 + 0.55 * std::abs(cosF);
        parallelForRows(outH, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < outW; ++x) {
                    const double dx = (x - outCx) / hw;
                    const double dy = (y - outCy) / hh;
                    const double u = dx * ca + dy * sa;
                    const double v = -dx * sa + dy * ca;
                    const double denom = std::max(0.15, std::abs(cosF) + u * sinF * persp * 0.45);
                    const double su = u / (cosF >= 0 ? denom : -denom);
                    const double sv = v / std::max(0.35, 1.0 - u * sinF * persp * 0.35);
                    const double sx = cx + su * hw;
                    const double sy = cy + sv * hh;
                    if (sx < -1.0 || sy < -1.0 || sx > w || sy > h) continue;
                    const double ex = std::min({ sx + 1.0, static_cast<double>(w) - sx, 1.0 });
                    const double ey = std::min({ sy + 1.0, static_cast<double>(h) - sy, 1.0 });
                    const double edgeAa = std::clamp(std::min(ex, ey), 0.0, 1.0);
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = clampU8(sp[0] * shade);
                    dp[1] = clampU8(sp[1] * shade);
                    dp[2] = clampU8(sp[2] * shade);
                    dp[3] = clampU8(sp[3] * edgeAa);
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("raster_extrude")) {
        const int depth = std::clamp(static_cast<int>(std::lround(effect.param1 * scale)), 1, 120);
        const double rad = qDegreesToRadians(effect.param2);
        const double shadeAmt = std::clamp(effect.param3, 0.0, 1.0);
        const double dx = std::cos(rad), dy = std::sin(rad);
        const int padX = std::abs(static_cast<int>(std::ceil(dx * depth))) + 2;
        const int padY = std::abs(static_cast<int>(std::ceil(dy * depth))) + 2;
        const int outW = std::min(3840, w + padX * 2);
        const int outH = std::min(3840, h + padY * 2);
        const int shiftX = (outW - w) / 2;
        const int shiftY = (outH - h) / 2;
        QImage out(outW, outH, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        for (int s = depth; s >= 0; --s) {
            const double sh = 1.0 - (static_cast<double>(s) / std::max(1, depth)) * shadeAmt * 0.65;
            const int ox = static_cast<int>(std::lround(dx * s));
            const int oy = static_cast<int>(std::lround(dy * s));
            for (int y = 0; y < h; ++y) {
                const int ty = y + shiftY + oy;
                if (ty < 0 || ty >= outH) continue;
                const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                uchar* dr = dstBits + static_cast<size_t>(ty) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const int tx = x + shiftX + ox;
                    if (tx < 0 || tx >= outW) continue;
                    const uchar* sp = sr + x * 4;
                    if (sp[3] < 40) continue;
                    uchar* dp = dr + tx * 4;
                    dp[0] = clampU8(sp[0] * sh);
                    dp[1] = clampU8(sp[1] * sh);
                    dp[2] = clampU8(sp[2] * sh);
                    dp[3] = sp[3];
                }
            }
        }
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("tunnel_3d")) {
        const double depth = std::clamp(effect.param1, 0.5, 4.0);
        const double twist = qDegreesToRadians(effect.param2);
        const double scroll = timeSec * effect.param3 * 0.45;
        QImage out(w, h, QImage::Format_RGBA8888);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx, dy = y - cy;
                    const double r = std::max(2.0, std::hypot(dx, dy));
                    const double invR = (minDim * 0.35 * depth) / r;
                    const double ang = std::atan2(dy, dx) + twist * (invR * 0.2);
                    const double u = (ang / 6.2831853 + 0.5) * (w - 1);
                    const double v = (invR + scroll) * (h - 1) * 0.25;
                    uchar sp[4];
                    sampleWrapRgba(srcBits, w, h, srcBpl, u, v, sp);
                    const double fog = std::clamp(r / (minDim * 0.22), 0.0, 1.0);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = clampU8(sp[0] * fog + 255.0 * (1.0 - fog));
                    dp[1] = clampU8(sp[1] * fog + 255.0 * (1.0 - fog));
                    dp[2] = clampU8(sp[2] * fog + 255.0 * (1.0 - fog));
                    dp[3] = 255;
                }
            }
        });
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("raster_transform")) {
        applyAffineTransform(image, effect.param1 * scale, effect.param2 * scale, effect.param3, effect.param3, effect.param4);
        return true;
    }
    if (t == QStringLiteral("random_jitter")) {
        const int tick = static_cast<int>(std::floor(timeSec * std::max(1.0, effect.param2)));
        const int seed = static_cast<int>(std::lround(effect.param3));
        const double ox = (hash01(tick, 1, seed) - 0.5) * 2.0 * effect.param1 * scale;
        const double oy = (hash01(tick, 2, seed) - 0.5) * 2.0 * effect.param1 * scale;
        applyAffineTransform(image, ox, oy, 1.0, 1.0, 0.0);
        return true;
    }
    if (t == QStringLiteral("move_along_path")) {
        const double u = (effect.param1 + timeSec * 0.35) * 6.2831853;
        const double r = effect.param2 * scale;
        const double ox = std::sin(u) * r;
        const double oy = std::sin(u * 2.0) * r * 0.5;
        const double ang = effect.param3 >= 0.5 ? qRadiansToDegrees(std::atan2(std::cos(u * 2.0), std::cos(u))) * 0.35 : 0.0;
        applyAffineTransform(image, ox, oy, 1.0, 1.0, ang);
        return true;
    }
    if (t == QStringLiteral("random_displacement")) {
        const double sp = timeSec * effect.param2 + effect.param3;
        const double ox = (smoothNoise2D(sp, 3.7) - 0.5) * 2.0 * effect.param1 * scale;
        const double oy = (smoothNoise2D(19.3, sp) - 0.5) * 2.0 * effect.param1 * scale;
        applyAffineTransform(image, ox, oy, 1.0, 1.0, 0.0);
        return true;
    }
    if (t == QStringLiteral("pulse_size")) {
        const double wave = std::sin(timeSec * effect.param1 * 6.2831853);
        const double sc = wave >= 0 ? (1.0 + wave * effect.param2) : (1.0 + wave * effect.param3);
        applyAffineTransform(image, 0, 0, sc, sc, 0.0);
        return true;
    }
    if (t == QStringLiteral("scale_assist")) {
        applyAffineTransform(image, 0, 0, effect.param1, effect.param2, 0.0);
        return true;
    }
    if (t == QStringLiteral("stretch_axis")) {
        const double sc = std::clamp(effect.param1, 0.3, 2.5);
        const double rad = qDegreesToRadians(effect.param2);
        const double ca = std::cos(rad), sa = std::sin(rad);
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const double dx = x - cx, dy = y - cy;
                    const double u = (dx * ca + dy * sa) / sc;
                    const double v = (-dx * sa + dy * ca) * std::sqrt(sc);
                    const double sx = cx + u * ca - v * sa;
                    const double sy = cy + u * sa + v * ca;
                    if (sx < 0 || sx >= w - 1 || sy < 0 || sy >= h - 1) continue;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("auto_shake")) {
        const double ph = timeSec * effect.param2 * 4.0 + 1.3;
        const double ox = (smoothNoise2D(ph, 2.1) - 0.5) * 2.0 * effect.param1 * scale;
        const double oy = (smoothNoise2D(8.7, ph) - 0.5) * 2.0 * effect.param1 * scale;
        const double rot = (smoothNoise2D(ph * 0.7, 14.2) - 0.5) * 2.0 * effect.param3;
        applyAffineTransform(image, ox, oy, 1.0, 1.0, rot);
        return true;
    }
    if (t == QStringLiteral("spin_motion")) {
        const double ang = timeSec * effect.param1 * 360.0 + 32.0;
        applyAffineTransform(image, 0, 0, 1.0, 1.0, ang);
        return true;
    }

    if (t == QStringLiteral("repeat_grid") || t == QStringLiteral("grid_repeat") ||
        t == QStringLiteral("linear_repeat") || t == QStringLiteral("radial_repeat") ||
        t == QStringLiteral("repeat_along_path") || t == QStringLiteral("scatter_repeat") ||
        t == QStringLiteral("scatter_field")) {
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (t == QStringLiteral("repeat_grid") || t == QStringLiteral("grid_repeat")) {
            const int cols = std::clamp(static_cast<int>(std::lround(effect.param1)), 2, 8);
            const int rows = (t == QStringLiteral("grid_repeat")) ? std::clamp(static_cast<int>(std::lround(effect.param2)), 2, 8) : cols;
            const double pad = (t == QStringLiteral("grid_repeat")) ? std::clamp(effect.param3, 0.0, 0.4) : 0.1;
            const double fade = (t == QStringLiteral("repeat_grid")) ? std::clamp(effect.param2, 0.0, 1.0) : 0.0;
            const double cw = static_cast<double>(w) / cols, ch = static_cast<double>(h) / rows;
            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < cols; ++c) {
                    const double op = 1.0 - fade * (static_cast<double>(c) / std::max(1, cols - 1)) * 0.7;
                    painter.setOpacity(op);
                    painter.drawImage(QRectF(c * cw + cw * pad * 0.5, r * ch + ch * pad * 0.5, cw * (1 - pad), ch * (1 - pad)), image);
                }
            }
        } else if (t == QStringLiteral("linear_repeat")) {
            const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 2, 12);
            const double rad = qDegreesToRadians(effect.param2);
            const double sc = std::clamp(effect.param3, 0.15, 0.8);
            const double iw = w * sc, ih = h * sc;
            for (int i = 0; i < cnt; ++i) {
                const double u = static_cast<double>(i) / (cnt - 1) - 0.5;
                const double px = cx + std::cos(rad) * u * (w - iw);
                const double py = cy + std::sin(rad) * u * (h - ih);
                painter.drawImage(QRectF(px - iw * 0.5, py - ih * 0.5, iw, ih), image);
            }
        } else if (t == QStringLiteral("radial_repeat")) {
            const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 3, 18);
            const double rad = std::clamp(effect.param2, 0.1, 0.5) * minDim;
            const double baseA = qDegreesToRadians(effect.param3);
            const double iw = w * 0.24, ih = h * 0.24;
            for (int i = 0; i < cnt; ++i) {
                const double a = baseA + (static_cast<double>(i) / cnt) * 6.2831853;
                painter.drawImage(QRectF(cx + std::cos(a) * rad - iw * 0.5, cy + std::sin(a) * rad - ih * 0.5, iw, ih), image);
            }
        } else if (t == QStringLiteral("repeat_along_path")) {
            const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 4, 24);
            const double sc = std::clamp(effect.param2, 0.1, 0.5);
            const double iw = w * sc, ih = h * sc;
            for (int i = 0; i < cnt; ++i) {
                const double u = (static_cast<double>(i) / cnt + effect.param3) * 6.2831853;
                const double hx = 16.0 * std::pow(std::sin(u), 3.0) / 18.0;
                const double hy = -(13.0 * std::cos(u) - 5.0 * std::cos(2 * u) - 2.0 * std::cos(3 * u) - std::cos(4 * u)) / 18.0;
                painter.drawImage(QRectF(cx + hx * minDim * 0.42 - iw * 0.5, cy + hy * minDim * 0.42 - ih * 0.5, iw, ih), image);
            }
        } else if (t == QStringLiteral("scatter_repeat")) {
            const int cnt = std::clamp(static_cast<int>(std::lround(effect.param1)), 3, 20);
            const double sc = std::clamp(effect.param2, 0.1, 0.6);
            const int seed = static_cast<int>(std::lround(effect.param3));
            for (int i = 0; i < cnt; ++i) {
                const double s = sc * (0.6 + 0.7 * hash01(i, 3, seed));
                const double iw = w * s, ih = h * s;
                const double px = hash01(i, 1, seed) * (w - iw);
                const double py = hash01(i, 2, seed) * (h - ih);
                painter.setOpacity(0.55 + 0.45 * hash01(i, 4, seed));
                painter.drawImage(QRectF(px, py, iw, ih), image);
            }
        } else {
            const int n = std::clamp(static_cast<int>(std::lround(effect.param1)), 2, 8);
            const double csc = std::clamp(effect.param2, 0.3, 0.85);
            const double cw = static_cast<double>(w) / n, ch = static_cast<double>(h) / n;
            painter.setOpacity(0.55);
            for (int r = 0; r < n; ++r) {
                for (int c = 0; c < n; ++c) {
                    painter.drawImage(QRectF(c * cw + 2, r * ch + 2, cw - 4, ch - 4), image);
                }
            }
            painter.setOpacity(1.0);
            const double mw = w * csc, mh = h * csc;
            painter.drawImage(QRectF(cx - mw * 0.5, cy - mh * 0.5, mw, mh), image);
        }
        image = std::move(out);
        return true;
    }

    if (t == QStringLiteral("text_transform") || t == QStringLiteral("text_spacing") ||
        t == QStringLiteral("text_progress") || t == QStringLiteral("text_randomizer") ||
        t == QStringLiteral("timecode_overlay") || t == QStringLiteral("count_up_down")) {
        if (t == QStringLiteral("timecode_overlay") || t == QStringLiteral("count_up_down")) {
            QImage out = image.copy();
            QPainter painter(&out);
            painter.setRenderHint(QPainter::Antialiasing, true);
            const QColor tc = safeColor(effect.colorParam, QColor(34, 211, 238));
            QString label;
            int pxSize;
            if (t == QStringLiteral("timecode_overlay")) {
                const int totalSec = std::max(0, static_cast<int>(std::floor(effect.param1 + timeSec)));
                const int mm = (totalSec / 60) % 60;
                const int ss = totalSec % 60;
                const int ff = static_cast<int>(std::fmod(timeSec * 30.0, 30.0));
                label = QStringLiteral("%1:%2:%3").arg(mm, 2, 10, QLatin1Char('0')).arg(ss, 2, 10, QLatin1Char('0')).arg(ff, 2, 10, QLatin1Char('0'));
                pxSize = std::max(12, static_cast<int>(minDim * 0.24 * std::clamp(effect.param2, 0.2, 1.0)));
            } else {
                const double val = effect.param1 + (effect.param2 - effect.param1) * std::clamp(effect.param3, 0.0, 1.0);
                label = QString::number(static_cast<int>(std::lround(val)));
                pxSize = std::max(16, static_cast<int>(minDim * 0.55));
            }
            QFont f(QStringLiteral("Segoe UI"), pxSize, QFont::Bold);
            painter.setFont(f);
            painter.setPen(tc);
            painter.drawText(out.rect(), Qt::AlignCenter, label);
            image = std::move(out);
        } else if (t == QStringLiteral("text_progress")) {
            const double st = std::clamp(effect.param2, 0.0, 1.0);
            const double en = std::clamp(effect.param1, 0.0, 1.0);
            const int x0 = static_cast<int>(st * w);
            const int x1 = static_cast<int>(en * w);
            uchar* bits = image.bits();
            const int bpl = image.bytesPerLine();
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* row = bits + static_cast<size_t>(y) * bpl;
                    for (int x = 0; x < w; ++x) {
                        if (x < x0 || x > x1) row[x * 4 + 3] = 0;
                    }
                }
            });
            if (effect.param3 >= 0.5 && x1 > 2 && x1 < w - 2) {
                QPainter painter(&image);
                painter.fillRect(x1, static_cast<int>(h * 0.22), std::max(2, w / 48), static_cast<int>(h * 0.56), safeColor(effect.colorParam, QColor(56, 189, 248)));
            }
        } else if (t == QStringLiteral("text_transform")) {
            const double phase = effect.param1;
            const double offY = effect.param2 * scale;
            const double overlap = std::clamp(effect.param4, 0.1, 1.0);
            QImage out(w, h, QImage::Format_RGBA8888);
            out.fill(Qt::transparent);
            const uchar* srcBits = image.constBits();
            const int srcBpl = image.bytesPerLine();
            uchar* dstBits = out.bits();
            const int dstBpl = out.bytesPerLine();
            parallelForRows(h, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                    for (int x = 0; x < w; ++x) {
                        const double u = static_cast<double>(x) / std::max(1, w - 1);
                        const double wave = std::exp(-std::pow((u - phase) / overlap, 2.0));
                        const double sy = y - wave * offY;
                        if (sy < 0 || sy >= h - 1) continue;
                        uchar sp[4];
                        sampleBilinearRgba(srcBits, w, h, srcBpl, x, sy, sp);
                        uchar* dp = dstRow + x * 4;
                        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                    }
                }
            });
            image = std::move(out);
        } else if (t == QStringLiteral("text_spacing")) {
            applyAffineTransform(image, 0, 0, 1.0 + effect.param1, 1.0 + effect.param2, 0.0);
        } else {
            const double prog = std::clamp(effect.param1, 0.0, 1.0);
            const int tick = static_cast<int>(std::floor(timeSec * effect.param2)) + 3;
            const int cols = 8;
            const int cw = std::max(4, w / cols);
            QImage out(w, h, QImage::Format_RGBA8888);
            const uchar* srcBits = image.constBits();
            const int srcBpl = image.bytesPerLine();
            uchar* dstBits = out.bits();
            const int dstBpl = out.bytesPerLine();
            for (int c = 0; c < cols; ++c) {
                const bool scramble = hash01(c, tick, 71) > prog;
                const int srcCol = scramble ? (static_cast<int>(hash2i(c, tick, 97)) % cols) : c;
                for (int y = 0; y < h; ++y) {
                    const uchar* sr = srcBits + static_cast<size_t>(y) * srcBpl;
                    uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                    for (int lx = 0; lx < cw && c * cw + lx < w; ++lx) {
                        const int sx = std::clamp(srcCol * cw + lx, 0, w - 1);
                        const int dx = c * cw + lx;
                        for (int k = 0; k < 4; ++k) dr[dx * 4 + k] = sr[sx * 4 + k];
                    }
                }
            }
            image = std::move(out);
        }
        return true;
    }

    if (t == QStringLiteral("parenting_helper")) {
        applyAffineTransform(image, effect.param1 * w * 0.2, effect.param2 * h * 0.2, effect.param3, effect.param3, 0.0);
        return true;
    }
    if (t == QStringLiteral("echo_keyframes")) {
        const int copies = std::clamp(static_cast<int>(std::lround(effect.param1)), 2, 12);
        const double ox = effect.param2 * scale;
        const double oy = effect.param3 * scale;
        const double decay = std::clamp(effect.param4, 0.2, 0.95);
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        for (int i = copies - 1; i >= 0; --i) {
            painter.setOpacity(std::pow(decay, i));
            painter.drawImage(QPointF(ox * i, oy * i), image);
        }
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("vr_combined")) {
        const double k = std::clamp(effect.param1, 0.0, 1.0);
        const double sep = std::clamp(effect.param2, 0.0, 0.2);
        QImage out(w, h, QImage::Format_RGBA8888);
        out.fill(QColor(8, 10, 14, 255));
        const uchar* srcBits = image.constBits();
        const int srcBpl = image.bytesPerLine();
        uchar* dstBits = out.bits();
        const int dstBpl = out.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dstRow = dstBits + static_cast<size_t>(y) * dstBpl;
                for (int x = 0; x < w; ++x) {
                    const bool rightEye = (x >= w / 2);
                    const double ex = ((rightEye ? (x - w * 0.75) : (x - w * 0.25)) / (w * 0.25));
                    const double ey = (y - cy) / (h * 0.5);
                    const double r2 = ex * ex + ey * ey;
                    if (r2 > 1.15) continue;
                    const double dist = 1.0 + k * r2 * 0.45;
                    const double sx = cx + (ex * dist + (rightEye ? -sep : sep)) * (w * 0.5);
                    const double sy = cy + ey * dist * (h * 0.5);
                    if (sx < 0 || sx >= w - 1 || sy < 0 || sy >= h - 1) continue;
                    uchar sp[4];
                    sampleBilinearRgba(srcBits, w, h, srcBpl, sx, sy, sp);
                    uchar* dp = dstRow + x * 4;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            }
        });
        image = std::move(out);
        return true;
    }
    if (t == QStringLiteral("time_quantization")) {
        const double fps = std::clamp(effect.param1, 1.0, 30.0);
        const int step = static_cast<int>(std::floor(timeSec * fps));
        const double j = effect.param2 * scale;
        applyAffineTransform(image, (hash01(step, 1, 88) - 0.5) * j, (hash01(step, 2, 88) - 0.5) * j, 1.0, 1.0, 0.0);
        return true;
    }
    if (t == QStringLiteral("channel_remap_rgb") || t == QStringLiteral("channel_remap_hsv")) {
        const int preset = std::clamp(static_cast<int>(std::lround(effect.param1)), 0, 5);
        const double mix = std::clamp(effect.param2, 0.0, 1.0);
        static const int perm[6][3] = {
            { 0, 1, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 }, { 0, 2, 1 }, { 1, 0, 2 }
        };
        uchar* bits = image.bits();
        const int bpl = image.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* row = bits + static_cast<size_t>(y) * bpl;
                for (int x = 0; x < w; ++x) {
                    uchar* p = row + x * 4;
                    if (t == QStringLiteral("channel_remap_rgb")) {
                        const uchar src[3] = { p[0], p[1], p[2] };
                        for (int c = 0; c < 3; ++c) {
                            p[c] = clampU8(src[c] * (1.0 - mix) + src[perm[preset][c]] * mix);
                        }
                    } else {
                        double hh, ss, vv, rr, gg, bb;
                        rgbToHsv(p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, hh, ss, vv);
                        const double vals[3] = { hh / 360.0, ss, vv };
                        hsvToRgb(vals[perm[preset][0]] * 360.0, vals[perm[preset][1]], vals[perm[preset][2]], rr, gg, bb);
                        p[0] = clampU8(p[0] * (1.0 - mix) + rr * 255.0 * mix);
                        p[1] = clampU8(p[1] * (1.0 - mix) + gg * 255.0 * mix);
                        p[2] = clampU8(p[2] * (1.0 - mix) + bb * 255.0 * mix);
                    }
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("copy_background")) {
        const double str = std::clamp(effect.param1, 0.0, 1.0);
        const int r = std::clamp(static_cast<int>(std::lround(effect.param2 * scale)), 0, 20);
        QImage bg = image.copy();
        if (r > 0) fastBoxBlur(bg, r);
        uchar* dstBits = image.bits();
        const int dstBpl = image.bytesPerLine();
        const uchar* bBits = bg.constBits();
        const int bBpl = bg.bytesPerLine();
        parallelForRows(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar* dr = dstBits + static_cast<size_t>(y) * dstBpl;
                const uchar* br = bBits + static_cast<size_t>(y) * bBpl;
                for (int x = 0; x < w; ++x) {
                    const double sheen = std::max(0.0, 1.0 - std::abs((static_cast<double>(x) / w + static_cast<double>(y) / h) - 0.85) * 4.0) * 45.0 * str;
                    dr[x * 4 + 0] = clampU8(dr[x * 4 + 0] * (1.0 - str * 0.5) + br[x * 4 + 0] * (str * 0.5) + sheen);
                    dr[x * 4 + 1] = clampU8(dr[x * 4 + 1] * (1.0 - str * 0.5) + br[x * 4 + 1] * (str * 0.5) + sheen);
                    dr[x * 4 + 2] = clampU8(dr[x * 4 + 2] * (1.0 - str * 0.5) + br[x * 4 + 2] * (str * 0.5) + sheen);
                }
            }
        });
        return true;
    }
    if (t == QStringLiteral("fill_behind")) {
        const double inset = std::clamp(effect.param1, 0.05, 0.4);
        const int r = std::clamp(static_cast<int>(std::lround(effect.param2 * scale)), 2, 32);
        QImage out = image.copy();
        fastBoxBlur(out, r);
        QPainter painter(&out);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const double padX = w * inset;
        const double padY = h * inset;
        painter.fillRect(QRectF(padX - 2, padY - 2, w - 2 * padX + 4, h - 2 * padY + 4), QColor(0, 0, 0, 110));
        painter.drawImage(QRectF(padX, padY, w - 2 * padX, h - 2 * padY), image);
        image = std::move(out);
        return true;
    }

    return false;
}

}

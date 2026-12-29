#include "render/GpuEffectEngine.h"

#include <QColor>
#include <QtMath>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

namespace cernia::render {
namespace {

using Microsoft::WRL::ComPtr;

std::atomic<bool> gGpuEffectsEnabled{true};

struct alignas(16) EffectParamsCB {
    int width;
    int height;
    int mode;
    int intParam;
    float p0;
    float p1;
    float p2;
    float p3;
    float c0;
    float c1;
    float c2;
    float c3;
};

static_assert(sizeof(EffectParamsCB) == 48, "EffectParamsCB must be 16-byte aligned");

const char* const kHlslSource = R"HLSL(
Texture2D<float4> SrcTex : register(t0);
Texture2D<float4> AuxTex : register(t1);
RWTexture2D<float4> DstTex : register(u0);

cbuffer Params : register(b0) {
    int gWidth;
    int gHeight;
    int gMode;
    int gIntParam;
    float gP0;
    float gP1;
    float gP2;
    float gP3;
    float gC0;
    float gC1;
    float gC2;
    float gC3;
};

float4 loadClamped(int x, int y) {
    x = clamp(x, 0, gWidth - 1);
    y = clamp(y, 0, gHeight - 1);
    return SrcTex.Load(int3(x, y, 0));
}

float4 sampleBilinear(float fx, float fy) {
    float x = clamp(fx, 0.0, (float)(gWidth - 1));
    float y = clamp(fy, 0.0, (float)(gHeight - 1));
    int x0 = (int)floor(x);
    int y0 = (int)floor(y);
    int x1 = min(x0 + 1, gWidth - 1);
    int y1 = min(y0 + 1, gHeight - 1);
    float tx = x - (float)x0;
    float ty = y - (float)y0;
    float4 c00 = SrcTex.Load(int3(x0, y0, 0));
    float4 c10 = SrcTex.Load(int3(x1, y0, 0));
    float4 c01 = SrcTex.Load(int3(x0, y1, 0));
    float4 c11 = SrcTex.Load(int3(x1, y1, 0));
    return lerp(lerp(c00, c10, tx), lerp(c01, c11, tx), ty);
}

float3 rgb2hsv(float3 c) {
    float maxV = max(c.r, max(c.g, c.b));
    float minV = min(c.r, min(c.g, c.b));
    float d = maxV - minV;
    float s = maxV > 1e-6 ? d / maxV : 0.0;
    float h = 0.0;
    if (d > 1e-6) {
        if (maxV == c.r) h = 60.0 * fmod(((c.g - c.b) / d) + 6.0, 6.0);
        else if (maxV == c.g) h = 60.0 * (((c.b - c.r) / d) + 2.0);
        else h = 60.0 * (((c.r - c.g) / d) + 4.0);
    }
    return float3(h, s, maxV);
}

float3 hsv2rgb(float3 hsv) {
    float h = fmod(fmod(hsv.x, 360.0) + 360.0, 360.0);
    float s = saturate(hsv.y);
    float v = saturate(hsv.z);
    float c = v * s;
    float x = c * (1.0 - abs(fmod(h / 60.0, 2.0) - 1.0));
    float m = v - c;
    float3 rgb = float3(0.0, 0.0, 0.0);
    if (h < 60.0) rgb = float3(c, x, 0.0);
    else if (h < 120.0) rgb = float3(x, c, 0.0);
    else if (h < 180.0) rgb = float3(0.0, c, x);
    else if (h < 240.0) rgb = float3(0.0, x, c);
    else if (h < 300.0) rgb = float3(x, 0.0, c);
    else rgb = float3(c, 0.0, x);
    return saturate(rgb + m);
}

float hash2(int ix, int iy) {
    uint h = (uint)ix * 374761393u + (uint)iy * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return (float)(h & 0xFFFFu) / 65535.0;
}

float valueNoise(float x, float y) {
    int ix = (int)floor(x);
    int iy = (int)floor(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    float ux = fx * fx * (3.0 - 2.0 * fx);
    float uy = fy * fy * (3.0 - 2.0 * fy);
    float a = hash2(ix, iy);
    float b = hash2(ix + 1, iy);
    float c = hash2(ix, iy + 1);
    float d = hash2(ix + 1, iy + 1);
    return lerp(lerp(a, b, ux), lerp(c, d, ux), uy) * 2.0 - 1.0;
}

[numthreads(16, 16, 1)]
void CS_ColorOps(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    float4 px = SrcTex.Load(int3(x, y, 0));

    if (gMode == 0) {
        // brightness_contrast: p0=brightness, p1=contrastFactor
        px.rgb = saturate((px.rgb - 0.5) * gP1 + 0.5 + gP0);
    } else if (gMode == 1) {
        // exposure_gamma: p0=expMult, p1=invGamma
        px.rgb = pow(saturate(px.rgb * gP0), gP1);
    } else if (gMode == 2) {
        // hue_saturation: p0=hueDeg, p1=satDelta
        float3 hsv = rgb2hsv(px.rgb);
        hsv.x += gP0;
        hsv.y = saturate(hsv.y + gP1);
        px.rgb = hsv2rgb(hsv);
    } else if (gMode == 3) {
        // invert_color: p0=amount, intParam=keepLuma
        float3 inv = 1.0 - px.rgb;
        if (gIntParam != 0) {
            float lOrig = dot(px.rgb, float3(0.299, 0.587, 0.114));
            float lInv = max(0.001, dot(inv, float3(0.299, 0.587, 0.114)));
            inv = saturate(inv * (lOrig / lInv));
        }
        px.rgb = lerp(px.rgb, inv, gP0);
    } else if (gMode == 4) {
        // vignette: p0=size, p1=strength
        float nx = (((float)x + 0.5) / (float)gWidth - 0.5) * 2.0;
        float ny = (((float)y + 0.5) / (float)gHeight - 0.5) * 2.0;
        float dist = sqrt(nx * nx + ny * ny);
        float denom = max(0.05, 1.41421356 - gP0);
        float t = saturate((dist - gP0) / denom);
        float darken = 1.0 - gP1 * t * t;
        px.rgb *= darken;
    } else if (gMode == 5) {
        // colorize: p0=amount, intParam=keepLuma, c0..c2=tintRGB
        float luma = dot(px.rgb, float3(0.299, 0.587, 0.114));
        float3 tint = float3(gC0, gC1, gC2);
        float3 target = gIntParam != 0 ? saturate(tint * (luma * 1.45 + 0.05)) : tint;
        px.rgb = lerp(px.rgb, target, gP0);
    } else if (gMode == 6) {
        // chroma_key: p0=keyHueDeg, p1=tolerance
        float3 hsv = rgb2hsv(px.rgb);
        float dh = abs(hsv.x - gP0);
        dh = min(dh, 360.0 - dh) / 180.0;
        float satGate = saturate((hsv.y - 0.15) * 3.0);
        float valGate = saturate((hsv.z - 0.10) * 3.0);
        float match = (1.0 - smoothstep(gP1 * 0.5, gP1, dh)) * satGate * valGate;
        px.a *= (1.0 - match);
    } else if (gMode == 7) {
        // wipe: p0=progress(0..1), p1=cosA, p2=sinA, p3=feather, intParam=invert
        float nx = ((float)x + 0.5) / (float)gWidth - 0.5;
        float ny = ((float)y + 0.5) / (float)gHeight - 0.5;
        float proj = nx * gP1 + ny * gP2 + 0.5;
        float edge = gP0;
        float alphaMul = gP3 > 0.001
            ? smoothstep(edge - gP3, edge + gP3, proj)
            : (proj >= edge ? 1.0 : 0.0);
        if (gIntParam != 0) alphaMul = 1.0 - alphaMul;
        px.a *= alphaMul;
    } else if (gMode == 8) {
        // posterize: p0=levels, p1=mix
        float levels = max(2.0, gP0);
        float3 q = floor(px.rgb * (levels - 1.0) + 0.5) / (levels - 1.0);
        px.rgb = lerp(px.rgb, q, gP1);
    }

    DstTex[int2(x, y)] = px;
}

[numthreads(16, 16, 1)]
void CS_Blur1D(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    int radius = clamp(gIntParam, 1, 48);
    int dx = (int)round(gP0);
    int dy = (int)round(gP1);
    float4 acc = float4(0.0, 0.0, 0.0, 0.0);
    float wSum = 0.0;
    float sigma = max(1.0, (float)radius * 0.55);
    float inv2s2 = 1.0 / (2.0 * sigma * sigma);
    for (int i = -radius; i <= radius; ++i) {
        float w = exp(-(float)(i * i) * inv2s2);
        acc += loadClamped(x + dx * i, y + dy * i) * w;
        wSum += w;
    }
    DstTex[int2(x, y)] = acc / max(1e-5, wSum);
}

[numthreads(16, 16, 1)]
void CS_GlowExtract(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    float4 px = SrcTex.Load(int3(x, y, 0));
    float luma = dot(px.rgb, float3(0.2126, 0.7152, 0.0722));
    float th = gP0;
    float m = luma > th ? saturate((luma - th) / max(0.01, 1.0 - th)) : 0.0;
    float af = px.a * m;
    DstTex[int2(x, y)] = float4(px.rgb * af, af);
}

[numthreads(16, 16, 1)]
void CS_GlowComposite(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    float4 basePx = AuxTex.Load(int3(x, y, 0));
    float4 bloomPx = SrcTex.Load(int3(x, y, 0));
    float3 glowCol = float3(gC0, gC1, gC2);
    float intensity = gP0;
    float3 added = bloomPx.rgb * glowCol * intensity;
    float3 outRgb = saturate(basePx.rgb + added);
    float outA = saturate(basePx.a + bloomPx.a * intensity * 0.6);
    DstTex[int2(x, y)] = float4(outRgb, outA);
}

[numthreads(16, 16, 1)]
void CS_SpatialFx(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    if (gMode == 0) {
        // directional_blur: p0=stepX, p1=stepY, intParam=samples
        int count = clamp(gIntParam, 2, 24);
        float4 acc = float4(0.0, 0.0, 0.0, 0.0);
        for (int i = 0; i < count; ++i) {
            float u = ((float)i / (float)(count - 1)) - 0.5;
            acc += sampleBilinear((float)x + gP0 * u, (float)y + gP1 * u);
        }
        DstTex[int2(x, y)] = acc / (float)count;
    } else if (gMode == 1) {
        // zoom_blur: p0=strength, p1=centerX(0..1), p2=centerY(0..1), intParam=samples
        int count = clamp(gIntParam, 4, 24);
        float cx = gP1 * (float)(gWidth - 1);
        float cy = gP2 * (float)(gHeight - 1);
        float vx = (float)x - cx;
        float vy = (float)y - cy;
        float4 acc = float4(0.0, 0.0, 0.0, 0.0);
        for (int i = 0; i < count; ++i) {
            float t = ((float)i / (float)(count - 1)) * gP0 * 0.5;
            float sc = 1.0 - t;
            acc += sampleBilinear(cx + vx * sc, cy + vy * sc);
        }
        DstTex[int2(x, y)] = acc / (float)count;
    } else if (gMode == 2) {
        // rgb_split: p0=dx, p1=dy
        float4 cR = sampleBilinear((float)x + gP0, (float)y + gP1);
        float4 cG = SrcTex.Load(int3(x, y, 0));
        float4 cB = sampleBilinear((float)x - gP0, (float)y - gP1);
        DstTex[int2(x, y)] = float4(cR.r, cG.g, cB.b, max(cG.a, max(cR.a, cB.a)));
    } else if (gMode == 3) {
        // pixelate: p0=blockSize, p1=mix
        float b = max(2.0, gP0);
        int bx = min(gWidth - 1, (int)(floor((float)x / b) * b + b * 0.5));
        int by = min(gHeight - 1, (int)(floor((float)y / b) * b + b * 0.5));
        float4 orig = SrcTex.Load(int3(x, y, 0));
        float4 pix = SrcTex.Load(int3(bx, by, 0));
        DstTex[int2(x, y)] = lerp(orig, pix, gP1);
    } else if (gMode == 4) {
        // turbulent_displace: p0=strengthPx, p1=invScale, p2=phase, intParam=octaves
        int octaves = clamp(gIntParam, 1, 4);
        float nx = 0.0;
        float ny = 0.0;
        float amp = 1.0;
        float freq = gP1;
        float ampSum = 0.0;
        for (int o = 0; o < octaves; ++o) {
            nx += valueNoise((float)x * freq + gP2, (float)y * freq + 17.3) * amp;
            ny += valueNoise((float)x * freq + 41.7, (float)y * freq - gP2) * amp;
            ampSum += amp;
            amp *= 0.5;
            freq *= 2.0;
        }
        float invA = 1.0 / max(1e-4, ampSum);
        DstTex[int2(x, y)] = sampleBilinear((float)x + nx * invA * gP0, (float)y + ny * invA * gP0);
    } else {
        DstTex[int2(x, y)] = SrcTex.Load(int3(x, y, 0));
    }
}

[numthreads(16, 16, 1)]
void CS_MotionBlur(uint3 tid : SV_DispatchThreadID) {
    int x = (int)tid.x;
    int y = (int)tid.y;
    if (x >= gWidth || y >= gHeight) return;

    int count = clamp(gIntParam, 4, 16);
    float cx = ((float)gWidth - 1.0) * 0.5;
    float cy = ((float)gHeight - 1.0) * 0.5;
    float rx = (float)x - cx;
    float ry = (float)y - cy;
    float4 acc = float4(0.0, 0.0, 0.0, 0.0);
    for (int i = 0; i < count; ++i) {
        float u = ((float)i / (float)(count - 1)) - 0.5;
        float a = -gP2 * u;
        float ca = cos(a);
        float sa = sin(a);
        float invSc = 1.0 / clamp(1.0 + gP3 * u, 0.5, 2.0);
        float sx = cx + (rx * ca - ry * sa) * invSc - gP0 * u;
        float sy = cy + (rx * sa + ry * ca) * invSc - gP1 * u;
        acc += sampleBilinear(sx, sy);
    }
    DstTex[int2(x, y)] = acc / (float)count;
}
)HLSL";

class D3D11GpuEffects {
public:
    static D3D11GpuEffects& instance() {
        static D3D11GpuEffects engine;
        return engine;
    }

    bool ensureInit() {
        std::lock_guard<std::mutex> lock(mutex_);
        return initLocked();
    }

    std::string deviceName() {
        std::lock_guard<std::mutex> lock(mutex_);
        initLocked();
        return adapterName_;
    }

    void shutdown() {
        std::lock_guard<std::mutex> lock(mutex_);
        releaseTargetsLocked();
        csColorOps_.Reset();
        csBlur1D_.Reset();
        csGlowExtract_.Reset();
        csGlowComposite_.Reset();
        csSpatialFx_.Reset();
        csMotionBlur_.Reset();
        cb_.Reset();
        context_.Reset();
        device_.Reset();
        initialized_ = false;
        initAttempted_ = false;
    }

    bool runBatch(
        QImage& rgbaImage,
        const std::vector<cernia::media::LayerEffect>& batch,
        double scale,
        double timeSec) {
        if (rgbaImage.isNull() || batch.empty()) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initLocked()) return false;

        const int w = rgbaImage.width();
        const int h = rgbaImage.height();
        if (w <= 0 || h <= 0 || w > 7680 || h > 4320) return false;
        if (!ensureTargetsLocked(w, h)) return false;

        // Upload RGBA8888 once into ping-pong texture A (idx 0)
        context_->UpdateSubresource(
            tex_[0].Get(), 0, nullptr,
            rgbaImage.constBits(),
            static_cast<UINT>(rgbaImage.bytesPerLine()),
            0);

        int cur = 0;
        auto swapPingPong = [&cur]() { cur = 1 - cur; };

        for (const auto& fx : batch) {
            if (!fx.enabled) continue;
            const QString& t = fx.type;

            if (t == QStringLiteral("brightness_contrast")) {
                const double b = std::clamp(fx.param1, -1.0, 1.0);
                const double c = std::clamp(fx.param2, -1.0, 1.0);
                const double factor = (1.0 + c) / std::max(0.05, 1.0 - c * 0.95);
                dispatchColorOp(cur, 1 - cur, 0, 0, static_cast<float>(b), static_cast<float>(factor), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("exposure_gamma")) {
                const double expMult = std::pow(2.0, std::clamp(fx.param1, -2.0, 2.0));
                const double invGamma = 1.0 / std::clamp(fx.param2, 0.2, 3.0);
                dispatchColorOp(cur, 1 - cur, 1, 0, static_cast<float>(expMult), static_cast<float>(invGamma), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("hue_saturation")) {
                dispatchColorOp(cur, 1 - cur, 2, 0,
                    static_cast<float>(std::clamp(fx.param1, -180.0, 180.0)),
                    static_cast<float>(std::clamp(fx.param2, -1.0, 1.0)), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("invert_color")) {
                dispatchColorOp(cur, 1 - cur, 3, fx.param2 >= 0.5 ? 1 : 0,
                    static_cast<float>(std::clamp(fx.param1, 0.0, 1.0)), 0, 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("vignette")) {
                dispatchColorOp(cur, 1 - cur, 4, 0,
                    static_cast<float>(std::clamp(fx.param1, 0.1, 1.0)),
                    static_cast<float>(std::clamp(fx.param2, 0.0, 1.0)), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("colorize")) {
                const QColor col(fx.colorParam.isEmpty() ? QStringLiteral("#3b82f6") : fx.colorParam);
                dispatchColorOp(cur, 1 - cur, 5, fx.param2 >= 0.5 ? 1 : 0,
                    static_cast<float>(std::clamp(fx.param1, 0.0, 1.0)), 0, 0, 0,
                    static_cast<float>(col.redF()), static_cast<float>(col.greenF()), static_cast<float>(col.blueF()));
                swapPingPong();
            } else if (t == QStringLiteral("chroma_key")) {
                double keyHue = std::fmod(fx.param1, 360.0);
                if (keyHue < 0.0) keyHue += 360.0;
                dispatchColorOp(cur, 1 - cur, 6, 0,
                    static_cast<float>(keyHue),
                    static_cast<float>(std::clamp(fx.param2, 0.05, 0.6)), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("wipe")) {
                const double rad = qDegreesToRadians(fx.param2);
                dispatchColorOp(cur, 1 - cur, 7, fx.param4 >= 0.5 ? 1 : 0,
                    static_cast<float>(std::clamp(fx.param1, 0.0, 1.0)),
                    static_cast<float>(std::cos(rad)),
                    static_cast<float>(std::sin(rad)),
                    static_cast<float>(std::clamp(fx.param3, 0.0, 0.5)));
                swapPingPong();
            } else if (t == QStringLiteral("posterize")) {
                dispatchColorOp(cur, 1 - cur, 8, 0,
                    static_cast<float>(std::clamp(fx.param1, 2.0, 32.0)),
                    static_cast<float>(std::clamp(fx.param2, 0.0, 1.0)), 0, 0);
                swapPingPong();
            } else if (t == QStringLiteral("gaussian_blur")) {
                const int radius = std::clamp(static_cast<int>(std::lround(fx.param1 * scale)), 0, 48);
                if (radius > 0) {
                    dispatchBlur1D(cur, 1 - cur, radius, 1.0f, 0.0f);
                    swapPingPong();
                    dispatchBlur1D(cur, 1 - cur, radius, 0.0f, 1.0f);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("glow")) {
                const int radius = std::clamp(static_cast<int>(std::lround(fx.param1 * scale)), 1, 48);
                const float intensity = static_cast<float>(std::clamp(fx.param2, 0.0, 3.0));
                const float threshold = static_cast<float>(std::clamp(fx.param3, 0.0, 0.98));
                if (intensity > 0.001f) {
                    const QColor col(fx.colorParam.isEmpty() ? QStringLiteral("#ffffff") : fx.colorParam);
                    // Preserve original image in texBase_
                    context_->CopyResource(texBase_.Get(), tex_[cur].Get());
                    // Extract bright regions into 1-cur
                    EffectParamsCB cb{w, h, 0, 0, threshold, 0, 0, 0, 0, 0, 0, 0};
                    dispatchShader(csGlowExtract_.Get(), srv_[cur].Get(), nullptr, uav_[1 - cur].Get(), cb);
                    swapPingPong();
                    // Separable Gaussian bloom blur
                    dispatchBlur1D(cur, 1 - cur, radius, 1.0f, 0.0f);
                    swapPingPong();
                    dispatchBlur1D(cur, 1 - cur, radius, 0.0f, 1.0f);
                    swapPingPong();
                    // Composite bloom over texBase_
                    EffectParamsCB compCb{w, h, 0, 0, intensity, 0, 0, 0,
                        static_cast<float>(col.redF()), static_cast<float>(col.greenF()), static_cast<float>(col.blueF()), 1.0f};
                    dispatchShader(csGlowComposite_.Get(), srv_[cur].Get(), srvBase_.Get(), uav_[1 - cur].Get(), compCb);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("directional_blur")) {
                const double dist = std::clamp(fx.param1, 0.0, 40.0) * scale;
                if (dist > 0.25) {
                    const double rad = qDegreesToRadians(fx.param2);
                    const int samples = std::clamp(static_cast<int>(std::ceil(dist)), 4, 24);
                    dispatchSpatial(cur, 1 - cur, 0, samples,
                        static_cast<float>(std::cos(rad) * dist),
                        static_cast<float>(std::sin(rad) * dist), 0, 0);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("zoom_blur")) {
                const float strength = static_cast<float>(std::clamp(fx.param1, 0.0, 1.0));
                if (strength > 0.002f) {
                    const float cx = static_cast<float>(0.5 + std::clamp(fx.param2, -1.0, 1.0) * 0.5);
                    const float cy = static_cast<float>(0.5 + std::clamp(fx.param3, -1.0, 1.0) * 0.5);
                    const int samples = std::clamp(static_cast<int>(std::lround(fx.param4)), 4, 16);
                    dispatchSpatial(cur, 1 - cur, 1, samples, strength, cx, cy, 0);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("rgb_split")) {
                const double dist = std::clamp(fx.param1, 0.0, 40.0) * scale;
                if (dist > 0.1) {
                    const double rad = qDegreesToRadians(fx.param2);
                    dispatchSpatial(cur, 1 - cur, 2, 0,
                        static_cast<float>(std::cos(rad) * dist),
                        static_cast<float>(std::sin(rad) * dist), 0, 0);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("pixelate")) {
                const float block = static_cast<float>(std::max(2.0, std::clamp(fx.param1, 2.0, 64.0) * scale));
                const float mixAmt = static_cast<float>(std::clamp(fx.param2, 0.0, 1.0));
                if (mixAmt > 0.001f) {
                    dispatchSpatial(cur, 1 - cur, 3, 0, block, mixAmt, 0, 0);
                    swapPingPong();
                }
            } else if (t == QStringLiteral("turbulent_displace")) {
                const float strengthPx = static_cast<float>(std::clamp(fx.param1, 0.0, 120.0) * scale);
                const float noiseScale = static_cast<float>(std::max(4.0, std::clamp(fx.param2, 10.0, 200.0) * scale));
                const float phase = static_cast<float>(std::clamp(fx.param3, 0.0, 10.0) * (1.0 + timeSec * 1.2));
                const int octaves = std::clamp(static_cast<int>(std::lround(fx.param4)), 1, 3);
                if (strengthPx > 0.1f) {
                    dispatchSpatial(cur, 1 - cur, 4, octaves, strengthPx, 1.0f / noiseScale, phase, 0);
                    swapPingPong();
                }
            }
        }

        return readbackLocked(tex_[cur].Get(), rgbaImage);
    }

    bool runMotionBlur(QImage& rgbaImage, double dx, double dy, double dRotRad, double dScale, int samples) {
        if (rgbaImage.isNull()) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initLocked()) return false;
        const int w = rgbaImage.width();
        const int h = rgbaImage.height();
        if (w <= 0 || h <= 0 || w > 7680 || h > 4320) return false;
        if (!ensureTargetsLocked(w, h)) return false;

        context_->UpdateSubresource(
            tex_[0].Get(), 0, nullptr,
            rgbaImage.constBits(),
            static_cast<UINT>(rgbaImage.bytesPerLine()),
            0);

        EffectParamsCB cb{w, h, 0, std::clamp(samples, 4, 16),
            static_cast<float>(dx), static_cast<float>(dy),
            static_cast<float>(dRotRad), static_cast<float>(dScale), 0, 0, 0, 0};
        dispatchShader(csMotionBlur_.Get(), srv_[0].Get(), nullptr, uav_[1].Get(), cb);
        return readbackLocked(tex_[1].Get(), rgbaImage);
    }

private:
    bool compileCompute(const char* entry, ComPtr<ID3D11ComputeShader>& outCs) {
        ComPtr<ID3DBlob> blob;
        ComPtr<ID3DBlob> errs;
        const HRESULT hr = D3DCompile(
            kHlslSource, std::strlen(kHlslSource), "CerniaEffects.hlsl",
            nullptr, nullptr, entry, "cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errs);
        if (FAILED(hr) || !blob) return false;
        return SUCCEEDED(device_->CreateComputeShader(
            blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &outCs));
    }

    bool initLocked() {
        if (initialized_) return true;
        if (initAttempted_) return false;
        initAttempted_ = true;

        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_11_0;
        const HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_SINGLETHREADED,
            levels, 2, D3D11_SDK_VERSION,
            &device_, &obtained, &context_);
        if (FAILED(hr) || !device_ || !context_) return false;

        ComPtr<IDXGIDevice> dxgiDev;
        if (SUCCEEDED(device_.As(&dxgiDev))) {
            ComPtr<IDXGIAdapter> adapter;
            if (SUCCEEDED(dxgiDev->GetAdapter(&adapter))) {
                DXGI_ADAPTER_DESC desc{};
                if (SUCCEEDED(adapter->GetDesc(&desc))) {
                    adapterName_ = QString::fromWCharArray(desc.Description).toStdString();
                }
            }
        }

        D3D11_BUFFER_DESC cbd{};
        cbd.ByteWidth = sizeof(EffectParamsCB);
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateBuffer(&cbd, nullptr, &cb_))) return false;

        if (!compileCompute("CS_ColorOps", csColorOps_) ||
            !compileCompute("CS_Blur1D", csBlur1D_) ||
            !compileCompute("CS_GlowExtract", csGlowExtract_) ||
            !compileCompute("CS_GlowComposite", csGlowComposite_) ||
            !compileCompute("CS_SpatialFx", csSpatialFx_) ||
            !compileCompute("CS_MotionBlur", csMotionBlur_)) {
            return false;
        }

        initialized_ = true;
        return true;
    }

    void releaseTargetsLocked() {
        for (int i = 0; i < 2; ++i) {
            srv_[i].Reset();
            uav_[i].Reset();
            tex_[i].Reset();
        }
        srvBase_.Reset();
        texBase_.Reset();
        staging_.Reset();
        cachedW_ = 0;
        cachedH_ = 0;
    }

    bool ensureTargetsLocked(int w, int h) {
        if (cachedW_ == w && cachedH_ == h && tex_[0] && tex_[1] && texBase_ && staging_) {
            return true;
        }
        releaseTargetsLocked();

        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(w);
        td.Height = static_cast<UINT>(h);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

        for (int i = 0; i < 2; ++i) {
            if (FAILED(device_->CreateTexture2D(&td, nullptr, &tex_[i]))) return false;
            if (FAILED(device_->CreateShaderResourceView(tex_[i].Get(), nullptr, &srv_[i]))) return false;
            if (FAILED(device_->CreateUnorderedAccessView(tex_[i].Get(), nullptr, &uav_[i]))) return false;
        }

        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device_->CreateTexture2D(&td, nullptr, &texBase_))) return false;
        if (FAILED(device_->CreateShaderResourceView(texBase_.Get(), nullptr, &srvBase_))) return false;

        D3D11_TEXTURE2D_DESC sd = td;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.BindFlags = 0;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device_->CreateTexture2D(&sd, nullptr, &staging_))) return false;

        cachedW_ = w;
        cachedH_ = h;
        return true;
    }

    void dispatchShader(
        ID3D11ComputeShader* cs,
        ID3D11ShaderResourceView* srv0,
        ID3D11ShaderResourceView* srv1,
        ID3D11UnorderedAccessView* uav0,
        const EffectParamsCB& params) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context_->Map(cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, &params, sizeof(EffectParamsCB));
            context_->Unmap(cb_.Get(), 0);
        }
        ID3D11ShaderResourceView* srvs[2] = { srv0, srv1 };
        ID3D11UnorderedAccessView* uavs[1] = { uav0 };
        ID3D11Buffer* cbs[1] = { cb_.Get() };
        context_->CSSetShader(cs, nullptr, 0);
        context_->CSSetConstantBuffers(0, 1, cbs);
        context_->CSSetShaderResources(0, 2, srvs);
        context_->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
        context_->Dispatch(
            static_cast<UINT>((params.width + 15) / 16),
            static_cast<UINT>((params.height + 15) / 16),
            1);
        ID3D11ShaderResourceView* nullSrvs[2] = { nullptr, nullptr };
        ID3D11UnorderedAccessView* nullUavs[1] = { nullptr };
        context_->CSSetShaderResources(0, 2, nullSrvs);
        context_->CSSetUnorderedAccessViews(0, 1, nullUavs, nullptr);
    }

    void dispatchColorOp(int srcIdx, int dstIdx, int mode, int intParam, float p0, float p1, float p2, float p3,
                         float c0 = 0.0f, float c1 = 0.0f, float c2 = 0.0f) {
        EffectParamsCB cb{cachedW_, cachedH_, mode, intParam, p0, p1, p2, p3, c0, c1, c2, 1.0f};
        dispatchShader(csColorOps_.Get(), srv_[srcIdx].Get(), nullptr, uav_[dstIdx].Get(), cb);
    }

    void dispatchBlur1D(int srcIdx, int dstIdx, int radius, float dirX, float dirY) {
        EffectParamsCB cb{cachedW_, cachedH_, 0, radius, dirX, dirY, 0, 0, 0, 0, 0, 0};
        dispatchShader(csBlur1D_.Get(), srv_[srcIdx].Get(), nullptr, uav_[dstIdx].Get(), cb);
    }

    void dispatchSpatial(int srcIdx, int dstIdx, int mode, int intParam, float p0, float p1, float p2, float p3) {
        EffectParamsCB cb{cachedW_, cachedH_, mode, intParam, p0, p1, p2, p3, 0, 0, 0, 0};
        dispatchShader(csSpatialFx_.Get(), srv_[srcIdx].Get(), nullptr, uav_[dstIdx].Get(), cb);
    }

    bool readbackLocked(ID3D11Texture2D* srcTex, QImage& dstImage) {
        context_->CopyResource(staging_.Get(), srcTex);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
            return false;
        }
        const int h = dstImage.height();
        const int rowBytes = dstImage.width() * 4;
        const uchar* src = static_cast<const uchar*>(mapped.pData);
        uchar* dst = dstImage.bits();
        const int dstBpl = dstImage.bytesPerLine();
        for (int y = 0; y < h; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * dstBpl,
                        src + static_cast<size_t>(y) * mapped.RowPitch,
                        static_cast<size_t>(rowBytes));
        }
        context_->Unmap(staging_.Get(), 0);
        return true;
    }

    std::mutex mutex_;
    bool initialized_ = false;
    bool initAttempted_ = false;
    std::string adapterName_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID3D11Buffer> cb_;
    ComPtr<ID3D11ComputeShader> csColorOps_;
    ComPtr<ID3D11ComputeShader> csBlur1D_;
    ComPtr<ID3D11ComputeShader> csGlowExtract_;
    ComPtr<ID3D11ComputeShader> csGlowComposite_;
    ComPtr<ID3D11ComputeShader> csSpatialFx_;
    ComPtr<ID3D11ComputeShader> csMotionBlur_;
    ComPtr<ID3D11Texture2D> tex_[2];
    ComPtr<ID3D11ShaderResourceView> srv_[2];
    ComPtr<ID3D11UnorderedAccessView> uav_[2];
    ComPtr<ID3D11Texture2D> texBase_;
    ComPtr<ID3D11ShaderResourceView> srvBase_;
    ComPtr<ID3D11Texture2D> staging_;
    int cachedW_ = 0;
    int cachedH_ = 0;
};

}

bool isGpuEffectsAvailable() {
    return D3D11GpuEffects::instance().ensureInit();
}

void setGpuEffectsEnabled(bool enabled) {
    gGpuEffectsEnabled.store(enabled, std::memory_order_relaxed);
}

bool isGpuEffectsEnabled() {
    return gGpuEffectsEnabled.load(std::memory_order_relaxed);
}

std::string gpuEffectsDeviceName() {
    return D3D11GpuEffects::instance().deviceName();
}

bool isEffectGpuSupported(const QString& type) {
    return type == QLatin1String("gaussian_blur") ||
           type == QLatin1String("glow") ||
           type == QLatin1String("zoom_blur") ||
           type == QLatin1String("directional_blur") ||
           type == QLatin1String("turbulent_displace") ||
           type == QLatin1String("chroma_key") ||
           type == QLatin1String("brightness_contrast") ||
           type == QLatin1String("exposure_gamma") ||
           type == QLatin1String("hue_saturation") ||
           type == QLatin1String("invert_color") ||
           type == QLatin1String("vignette") ||
           type == QLatin1String("colorize") ||
           type == QLatin1String("rgb_split") ||
           type == QLatin1String("pixelate") ||
           type == QLatin1String("wipe") ||
           type == QLatin1String("posterize");
}

bool runGpuEffectBatch(
    QImage& rgbaImage,
    const std::vector<cernia::media::LayerEffect>& batch,
    double scale,
    double timeSec) {
    if (!isGpuEffectsEnabled()) return false;
    return D3D11GpuEffects::instance().runBatch(rgbaImage, batch, scale, timeSec);
}

bool runGpuMotionBlur(
    QImage& rgbaImage,
    double dx,
    double dy,
    double dRotRad,
    double dScale,
    int samples) {
    if (!isGpuEffectsEnabled()) return false;
    return D3D11GpuEffects::instance().runMotionBlur(rgbaImage, dx, dy, dRotRad, dScale, samples);
}

void shutdownGpuEffects() {
    D3D11GpuEffects::instance().shutdown();
}

}

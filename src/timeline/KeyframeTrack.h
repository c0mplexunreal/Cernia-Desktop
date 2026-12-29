#pragma once

#include <QColor>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace cernia::timeline {

struct Keyframe {
    qint64 timeMs = 0;
    double value = 0.0;
    QString colorValue;
    double easeX1 = 0.0;
    double easeY1 = 0.0;
    double easeX2 = 1.0;
    double easeY2 = 1.0;
    QString easeType = QStringLiteral("bezier");
    double easeParam1 = 3.0;
    double easeParam2 = 0.5;
    bool easeReversed = false;
    bool operator==(const Keyframe&) const = default;
};

constexpr double kPi = 3.14159265358979323846;

inline bool isColorKeyframeProp(const std::string& prop) {
    return prop == "textColor" || prop == "outlineColor" || prop == "shadowColor" ||
           prop == "fillColor2" || prop == "borderColor" ||
           (prop.size() > 6 && prop.rfind("fx:", 0) == 0 && prop.compare(prop.size() - 6, 6, ":color") == 0);
}

inline bool isVectorStyleKeyframeProp(const std::string& prop) {
    return prop == "outlineWidth" || prop == "shadowBlur" || prop == "shadowOffsetX" ||
        prop == "shadowOffsetY" || prop == "shapeWidth" || prop == "shapeHeight" ||
        prop == "cornerRadius" || prop == "trimStart" || prop == "trimEnd" || prop == "trimOffset" ||
        prop == "fontSize" || prop == "letterSpacing" ||
        prop == "lineHeight" || prop == "fillGradientAngle" || prop == "borderWidth" ||
        prop == "shadowAlpha" || isColorKeyframeProp(prop);
}

inline double evalCubicBezierY(double x, double x1, double y1, double x2, double y2) {
    if (!std::isfinite(x)) return 0.0;
    x = std::clamp(x, 0.0, 1.0);
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    x1 = std::clamp(x1, 0.0, 1.0);
    x2 = std::clamp(x2, 0.0, 1.0);
    y1 = std::clamp(y1, -2.0, 3.0);
    y2 = std::clamp(y2, -2.0, 3.0);

    const auto sample = [](double a1, double a2, double u) {
        const double m = 1.0 - u;
        return 3.0 * m * m * u * a1 + 3.0 * m * u * u * a2 + u * u * u;
    };

    double lo = 0.0;
    double hi = 1.0;
    double u = x;
    for (int i = 0; i < 6; ++i) {
        const double bx = sample(x1, x2, u);
        const double err = bx - x;
        if (std::abs(err) < 1e-6) break;
        if (err < 0.0) lo = u;
        else hi = u;
        const double m = 1.0 - u;
        const double slope = 3.0 * m * m * x1 + 6.0 * m * u * (x2 - x1) + 3.0 * u * u * (1.0 - x2);
        const double next = std::abs(slope) > 1e-6 ? u - err / slope : (lo + hi) * 0.5;
        u = (next >= lo && next <= hi) ? next : (lo + hi) * 0.5;
    }
    return sample(y1, y2, u);
}

inline double hashRandom01(int index, int seed) {
    quint32 u = static_cast<quint32>(index) * 0x9e3779b1u + static_cast<quint32>(seed) * 0x85ebca6bu;
    u = (u ^ (u >> 16)) * 0x45d9f3bu;
    u = (u ^ (u >> 16)) * 0x45d9f3bu;
    u ^= u >> 16;
    return static_cast<double>(u) / 4294967295.0;
}

inline double evalKeyframeEasingCore(double t, const Keyframe& kf) {
    if (kf.easeType == QLatin1String("bounce")) {
        const double n = std::clamp(std::round(kf.easeParam1), 1.0, 8.0);
        const double b = std::clamp(kf.easeParam2, 0.1, 1.0);
        return 1.0 - std::abs(std::cos(t * kPi * (n + 0.5))) *
                         std::pow(1.0 - t, 1.0 + (1.0 - b) * 2.5);
    }
    if (kf.easeType == QLatin1String("elastic")) {
        const double freq = std::clamp(kf.easeParam1, 1.0, 10.0);
        const double decay = std::clamp(kf.easeParam2, 1.0, 8.0);
        return 1.0 - std::exp(-decay * t) * std::cos(t * freq * 2.0 * kPi);
    }
    if (kf.easeType == QLatin1String("cycle")) {
        const double cycles = std::clamp(kf.easeParam1, 1.0, 12.0);
        const double phase = std::clamp(kf.easeParam2, 0.0, 1.0);
        return 0.5 - 0.5 * std::cos((t * cycles + phase) * 2.0 * kPi);
    }
    if (kf.easeType == QLatin1String("random")) {
        const int segs = static_cast<int>(std::clamp(std::round(kf.easeParam1), 2.0, 24.0));
        const int seed = static_cast<int>(std::clamp(std::round(kf.easeParam2), 1.0, 99.0));
        const double x = t * segs;
        const int idx = std::clamp(static_cast<int>(std::floor(x)), 0, segs - 1);
        const double frac = x - idx;
        const auto knot = [seed, segs](int i) {
            if (i <= 0) return 0.0;
            if (i >= segs) return 1.0;
            return hashRandom01(i, seed);
        };
        const double a = knot(idx);
        const double b = knot(idx + 1);
        return a + (b - a) * (frac * frac * (3.0 - 2.0 * frac));
    }
    if (kf.easeType == QLatin1String("steps")) {
        const double steps = std::clamp(std::round(kf.easeParam1), 2.0, 20.0);
        return std::clamp(std::floor(t * steps) / (steps - 1.0), 0.0, 1.0);
    }
    if (kf.easeType == QLatin1String("steps_elastic")) {
        const int steps = static_cast<int>(std::clamp(std::round(kf.easeParam1), 2.0, 16.0));
        const double el = std::clamp(kf.easeParam2, 0.1, 1.0);
        const int k = std::min(steps - 1, static_cast<int>(std::floor(t * steps)));
        const double lt = t * steps - k;
        const double spring =
            1.0 - std::exp(-5.0 * lt) * std::cos(lt * 2.5 * kPi) * (0.5 + 0.5 * el);
        return (k + spring) / static_cast<double>(steps);
    }
    return evalCubicBezierY(t, kf.easeX1, kf.easeY1, kf.easeX2, kf.easeY2);
}

inline double evalKeyframeEasing(double t, const Keyframe& kf) {
    if (!std::isfinite(t)) return 0.0;
    t = std::clamp(t, 0.0, 1.0);
    if (kf.easeType != QLatin1String("cycle")) {
        if (t <= 0.0) return 0.0;
        if (t >= 1.0) return 1.0;
    }
    if (kf.easeReversed) return 1.0 - evalKeyframeEasingCore(1.0 - t, kf);
    return evalKeyframeEasingCore(t, kf);
}

inline double evaluateNumericTrack(
    const std::vector<Keyframe>& kfs,
    qint64 relMs,
    double fallback) {
    if (kfs.empty()) return fallback;
    if (relMs <= kfs.front().timeMs) return kfs.front().value;
    if (relMs >= kfs.back().timeMs) return kfs.back().value;

    size_t i = 1;
    while (i < kfs.size() && kfs[i].timeMs < relMs) ++i;
    const Keyframe& a = kfs[i - 1];
    const Keyframe& b = kfs[i];
    if (b.timeMs <= a.timeMs) return b.value;
    const double t = static_cast<double>(relMs - a.timeMs) / static_cast<double>(b.timeMs - a.timeMs);
    const double e = evalKeyframeEasing(t, a);
    return a.value + (b.value - a.value) * e;
}

inline QString evaluateColorTrack(
    const std::vector<Keyframe>& kfs,
    qint64 relMs,
    const QString& fallback) {
    if (kfs.empty()) return fallback;
    const auto colorAt = [&fallback](const Keyframe& kf) {
        return kf.colorValue.isEmpty() ? fallback : kf.colorValue;
    };
    if (relMs <= kfs.front().timeMs) return colorAt(kfs.front());
    if (relMs >= kfs.back().timeMs) return colorAt(kfs.back());

    size_t i = 1;
    while (i < kfs.size() && kfs[i].timeMs < relMs) ++i;
    const Keyframe& a = kfs[i - 1];
    const Keyframe& b = kfs[i];
    QColor ca(colorAt(a));
    QColor cb(colorAt(b));
    if (!ca.isValid()) return fallback;
    if (!cb.isValid()) return fallback;
    double e = 1.0;
    if (b.timeMs > a.timeMs) {
        const double t = static_cast<double>(relMs - a.timeMs) / static_cast<double>(b.timeMs - a.timeMs);
        e = std::clamp(evalKeyframeEasing(t, a), 0.0, 1.0);
    }
    const auto mix = [e](int from, int to) {
        return std::clamp(static_cast<int>(std::llround(from + (to - from) * e)), 0, 255);
    };
    const QColor mixed(
        mix(ca.red(), cb.red()),
        mix(ca.green(), cb.green()),
        mix(ca.blue(), cb.blue()),
        mix(ca.alpha(), cb.alpha()));
    return mixed.name(mixed.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb);
}

inline void upsertKeyframe(
    std::vector<Keyframe>& kfs,
    qint64 timeMs,
    double value,
    const QString& colorValue,
    qint64 toleranceMs = 15) {
    for (Keyframe& kf : kfs) {
        const qint64 diff = kf.timeMs - timeMs;
        if (diff >= -toleranceMs && diff <= toleranceMs) {
            kf.value = value;
            kf.colorValue = colorValue;
            return;
        }
    }
    Keyframe kf;
    kf.timeMs = timeMs;
    kf.value = value;
    kf.colorValue = colorValue;
    kfs.push_back(kf);
    std::sort(kfs.begin(), kfs.end(), [](const Keyframe& a, const Keyframe& b) {
        return a.timeMs < b.timeMs;
    });
}

}

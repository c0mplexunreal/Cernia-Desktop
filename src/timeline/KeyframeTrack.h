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
    bool operator==(const Keyframe&) const = default;
};

inline bool isColorKeyframeProp(const std::string& prop) {
    return prop == "textColor" || prop == "outlineColor" || prop == "shadowColor";
}

inline bool isVectorStyleKeyframeProp(const std::string& prop) {
    return prop == "outlineWidth" || prop == "shadowBlur" || prop == "shadowOffsetX" ||
        prop == "shadowOffsetY" || prop == "shapeWidth" || prop == "shapeHeight" ||
        prop == "cornerRadius" || prop == "fontSize" || isColorKeyframeProp(prop);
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
    const double e = evalCubicBezierY(t, a.easeX1, a.easeY1, a.easeX2, a.easeY2);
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
        e = std::clamp(evalCubicBezierY(t, a.easeX1, a.easeY1, a.easeX2, a.easeY2), 0.0, 1.0);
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

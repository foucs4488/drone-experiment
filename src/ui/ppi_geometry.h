#pragma once

#include <QPointF>
#include <QtGlobal>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <optional>

namespace radar::ui {

// 纯几何换算，不依赖 QWidget，便于单元测试。
// 约定：方位角 0 度指向正北（屏幕向上），顺时针为正。
struct PpiGeometry {
    // 协议保留斜距和俯仰，PPI 只显示水平投影。
    static std::optional<float> horizontalRange(float slantM, float elevationDeg) {
        if (!std::isfinite(slantM) || slantM < 0.0f ||
            !std::isfinite(elevationDeg) || std::abs(elevationDeg) > 90.0f) {
            return std::nullopt;
        }
        if (std::abs(elevationDeg) == 90.0f) {
            return 0.0f;
        }
        return static_cast<float>(slantM * std::cos(qDegreesToRadians(double(elevationDeg))));
    }

    static float normalizedAzimuth(float azimuthDeg) {
        float value = std::fmod(azimuthDeg, 360.0f);
        if (value < 0.0f) {
            value += 360.0f;
        }
        return value;
    }

    static QPointF toScreen(float distanceM, float azimuthDeg, const QPointF &center,
                            qreal radiusPx, float maxRangeM) {
        if (maxRangeM <= 0.0f || radiusPx <= 0.0) {
            return center;
        }
        const double ratio =
            std::clamp(static_cast<double>(distanceM) / maxRangeM, 0.0, 1.0);
        const qreal r = radiusPx * ratio;
        return center + planarOffset(r, azimuthDeg);
    }

    static QPointF planarOffset(qreal radius, float azimuthDeg) {
        const double rad = qDegreesToRadians(static_cast<double>(normalizedAzimuth(azimuthDeg)));
        return {radius * std::sin(rad), -radius * std::cos(rad)};
    }

    static float azimuthFromScreen(const QPointF &point, const QPointF &center) {
        const double dx = point.x() - center.x();
        const double dy = point.y() - center.y();
        if (std::abs(dx) < 1e-9 && std::abs(dy) < 1e-9) {
            return 0.0f;
        }
        double deg = qRadiansToDegrees(std::atan2(dx, -dy));
        if (deg < 0.0) {
            deg += 360.0;
        }
        return static_cast<float>(deg);
    }

    static float distanceFromScreen(const QPointF &point, const QPointF &center,
                                    qreal radiusPx, float maxRangeM) {
        if (radiusPx <= 0.0 || maxRangeM <= 0.0f) {
            return 0.0f;
        }
        const double r = std::hypot(point.x() - center.x(), point.y() - center.y());
        return static_cast<float>(std::clamp(r / radiusPx, 0.0, 1.0) * maxRangeM);
    }

    // 等距距离环的"整齐"步长：1/2/5 × 10^n，保证环数接近 targetRings。
    static float niceStep(float maxRangeM, int targetRings) {
        if (maxRangeM <= 0.0f || targetRings <= 0) {
            return 0.0f;
        }
        const double raw = maxRangeM / targetRings;
        const double base = std::pow(10.0, std::floor(std::log10(raw)));
        for (double multiplier : {1.0, 2.0, 5.0, 10.0}) {
            if (base * multiplier >= raw) {
                return static_cast<float>(base * multiplier);
            }
        }
        return static_cast<float>(base * 10.0);
    }
};

} // namespace radar::ui

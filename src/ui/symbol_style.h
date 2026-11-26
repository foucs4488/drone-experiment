#pragma once

#include "view_types.h"

#include <QColor>
#include <QVector>
#include <QtGlobal>

#include <algorithm>
#include <chrono>

namespace radar::ui {

// S3：目标符号层的纯逻辑与视觉常量（不依赖 QWidget，便于单元测试）。
//
// 视觉规范第一版（2026-11-26，D 拟定，待与 C/E 及验收要求对齐）：
//   类型图标：未知△ / 旋翼● / 固定翼▷ / 直升机□ / 民航◇ / 车▭
//   实心空心：跟踪态实心；搜索/检测点/外推点空心
//   配色：按目标类型（未知琥珀 / 旋翼青 / 固定翼绿 / 直升机橙 / 民航蓝 / 车灰）
//   质量弧：绕符号一圈，跨度 = quality × 3.6°（100 分 = 整圈）；绿>70 / 琥珀 40~70 / 红<40
//   丢失渐隐：3 s 无更新开始渐隐，再 10 s 内淡出（13 s 完全消失）
//   尾迹：每目标最多 12 点，单点最长保留 3 s
//   选中：白色双圈 + 白色批号（视图层实现）
namespace SymbolStyle {

constexpr quint64 kStaleMs = 3000;       // 3 s 无更新开始渐隐（阈值待 C/D/E 确认）
constexpr quint64 kFadeMs = 10000;       // 渐隐时长：3 s + 10 s = 13 s 后完全消失
constexpr int kTrailMaxPoints = 12;      // 尾迹最多保留点数
constexpr quint64 kTrailMaxAgeMs = 3000; // 单个尾迹点最长保留 3 s

enum class Shape { Triangle, Circle, Dart, Square, Diamond, Rect };

inline Shape shapeForType(quint8 targetType) {
    switch (targetType) {
    case 1: return Shape::Circle;    // 旋翼
    case 2: return Shape::Dart;      // 固定翼
    case 3: return Shape::Square;    // 直升机
    case 4: return Shape::Diamond;   // 民航
    case 5: return Shape::Rect;      // 车
    default: return Shape::Triangle; // 未知
    }
}

// 符号半径（px）：0小 1中 2大 3特大；非法值按"中"处理
inline float symbolRadiusPx(quint8 targetSize) {
    switch (targetSize) {
    case 0: return 4.5f;
    case 2: return 8.0f;
    case 3: return 10.5f;
    default: return 6.0f;
    }
}

inline QColor colorForType(quint8 targetType) {
    switch (targetType) {
    case 1: return QColor(96, 216, 232);   // 旋翼 青
    case 2: return QColor(126, 218, 142);  // 固定翼 绿
    case 3: return QColor(242, 158, 92);   // 直升机 橙
    case 4: return QColor(128, 172, 240);  // 民航 蓝
    case 5: return QColor(178, 190, 198);  // 车 灰
    default: return QColor(240, 210, 110); // 未知 琥珀
    }
}

// 实心填充：跟踪态且是检测点（非外推）；其余空心
inline bool isFilled(quint8 trackType, quint8 pointType) {
    return trackType == 2 && pointType == 0;
}

// 质量弧跨度：quality 0~100 映射到 0~360°，越界夹取
inline float qualityArcSpanDeg(quint8 quality) {
    return static_cast<float>(std::clamp<int>(quality, 0, 100)) * 3.6f;
}

inline QColor qualityColor(quint8 quality) {
    if (quality >= 70) {
        return QColor(120, 220, 140);
    }
    if (quality >= 40) {
        return QColor(240, 190, 90);
    }
    return QColor(238, 100, 96);
}

// 渐隐因子：age<stale 时为 1；stale..stale+fade 线性降到 0；之后为 0（视图层不再画）
inline float fadeFactor(quint64 ageMs, quint64 staleMs, quint64 fadeMs) {
    if (ageMs <= staleMs) {
        return 1.0f;
    }
    if (fadeMs == 0) {
        return 0.0f;
    }
    const quint64 over = ageMs - staleMs;
    if (over >= fadeMs) {
        return 0.0f;
    }
    return 1.0f - static_cast<float>(over) / static_cast<float>(fadeMs);
}

// 单调时钟毫秒（与 B 的 monotonicNowMs 同源：steady_clock），用于帧龄/渐隐/尾迹
inline quint64 monotonicNowMs() {
    using namespace std::chrono;
    return static_cast<quint64>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct TrailPoint {
    float distanceM = 0.0f;
    float azimuthDeg = 0.0f;
    quint64 atMs = 0;
};

// 每目标一个：追加最新位置并截断到 kTrailMaxPoints；
// points(now) 返回未超龄的点（按时间升序，越早越淡）
struct TrailBuffer {
    void add(float distanceM, float azimuthDeg, quint64 atMs) {
        points_.append(TrailPoint{distanceM, azimuthDeg, atMs});
        while (points_.size() > kTrailMaxPoints) {
            points_.removeFirst();
        }
    }

    QVector<TrailPoint> points(quint64 nowMs, quint64 maxAgeMs = kTrailMaxAgeMs) const {
        QVector<TrailPoint> live;
        live.reserve(points_.size());
        for (const TrailPoint &p : points_) {
            if (p.atMs <= nowMs && nowMs - p.atMs <= maxAgeMs) {
                live.append(p);
            }
        }
        return live;
    }

    void clear() { points_.clear(); }
    bool empty() const { return points_.isEmpty(); }
    const TrailPoint &last() const { return points_.last(); }

private:
    QVector<TrailPoint> points_;
};

} // namespace SymbolStyle

} // namespace radar::ui

// 目标运动模型
//
// 用解析式描述单个目标随时间的运动：匀速直线、爬升/下降、恒定转弯率。
// 不做逐帧积分，任意时刻的位置都从初值直接算出，避免长时间运行的浮点漂移。
//
// 约定（与 0x3001 航迹字段一致）：
//  - 航向 headingDeg：相对正北，顺时针，[0,360)
//  - 水平速度 horizontalSpeedMps：m/s，>= 0
//  - 垂直速度 verticalSpeedMps：m/s，向上为正
//  - 转弯率 turnRateDegPerSec：度/秒，> 0 为右转（顺时针），< 0 为左转
//  - 时间 tSeconds：秒，< 0 视为 0
//
// 纯 C++17，无 Qt 依赖。

#pragma once

#include "models/target_track.h"
#include "simulation/coordinates.h"

#include <cstdint>

namespace drone {

// 一个目标的运动参数。第一版只支持恒定速度和恒定转弯率。
struct TargetSpec {
    std::uint16_t trackId = 0;          // 航迹批号（uint16，见 P-07）
    GeoPoint start{};                   // t = 0 时的位置
    double headingDeg = 0.0;            // 初始航向，度，[0,360)
    double horizontalSpeedMps = 0.0;    // 水平速度，m/s
    double verticalSpeedMps = 0.0;      // 垂直速度，m/s，向上为正
    double turnRateDegPerSec = 0.0;     // 转弯率，度/秒，>0 右转
    TargetType type = TargetType::Unknown;
    TargetSize size = TargetSize::Small;
};

// 基本校验：位置合法、数值有限、水平速度非负
bool isValidSpec(const TargetSpec& spec);

// t 秒后的位置。输入非法时返回 spec.start；t <= 0 或 NaN 时返回 spec.start。
GeoPoint positionAt(const TargetSpec& spec, double tSeconds);

// t 秒后的航向，已归一化到 [0,360)。输入非法时返回 0。
double headingAt(const TargetSpec& spec, double tSeconds);

// t 秒后的三维速率（水平与垂直的合成），m/s。输入非法时返回 0。
double speedAt(const TargetSpec& spec, double tSeconds);

}  // namespace drone

// 仿真场景定义与固定种子生成
//
// 一个场景 = 雷达位置 + 探测范围 + 目标运动参数 + 时长/采样周期 + 随机种子。
// 同一个 seed 生成的场景逐字段一致，便于复现实验和演示。
//
// 说明：
//  - 雷达坐标是课程演示坐标（30°N, 120°E, 50 m），不是真实部署位置。
//  - 随机数使用 std::mt19937 + 手工映射到 [0,1)，不依赖 uniform_real_distribution
//    的实现差异，保证同一构建、同一平台下逐位可复现。
//  - 纯 C++17，无 Qt 依赖。

#pragma once

#include "simulation/target_motion.h"

#include <cstdint>
#include <string>
#include <vector>

namespace drone {

enum class ScenarioKind {
    StraightLine,  // 目标从不同方位匀速直线飞行
    Crossing,      // 目标两两相向，航路在雷达附近交叉
    InOutRange,    // 目标从探测范围外飞入，穿过雷达后飞出
};

struct ScenarioConfig {
    ScenarioKind kind = ScenarioKind::StraightLine;
    std::uint32_t seed = 1;
    GeoPoint radar{30.0, 120.0, 50.0};  // 演示坐标
    double detectionRangeM = 50000.0;   // 50 km
    double durationSeconds = 300.0;
    double samplePeriodSeconds = 0.02;  // 50 Hz
    int targetCount = 5;
};

struct Scenario {
    ScenarioKind kind = ScenarioKind::StraightLine;
    std::uint32_t seed = 0;
    std::string name;
    GeoPoint radar{};
    double detectionRangeM = 0.0;
    double durationSeconds = 0.0;
    double samplePeriodSeconds = 0.0;
    std::vector<TargetSpec> targets;
};

// 基本校验：雷达坐标合法、范围/时长/采样周期为正、目标数 1~1000
bool isValidScenarioConfig(const ScenarioConfig& config);

// 非法配置返回空 targets 的场景，不抛异常。
Scenario makeScenario(const ScenarioConfig& config);

// 名称与枚举的稳定映射（用于日志和文件名）
const char* toString(ScenarioKind kind);

}  // namespace drone

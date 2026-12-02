// 模拟目标分组
//
// 输入：带威胁评分的目标（由上层把 A 的 ThreatAssessmentResult.ranked 转换而来）。
// 输出：组号、目标列表、约束检查、分配依据、算法版本。
//
// 本模块只做课程仿真数据的分组展示，不接真实设备，不执行真实打击。
//
// 第一版约束（全部可配，默认值属团队假设，待老师确认）：
//  - 组数上限 maxGroups
//  - 每组容量 maxTargetsPerGroup
//  - 第一版不支持一个目标进多个组（allowDuplicateAssignment 必须为 false）
//  - 可选用威胁等级分层：等级高的先入组，同等级按分数降序
//  - 同分按 trackId 升序，保证结果可复现
//
// 纯 C++17，无 Qt 依赖。

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace drone {

enum class ThreatLevel : std::uint8_t {
    Unknown = 0,
    Low = 1,
    Medium = 2,
    High = 3,
    VeryHigh = 4,
};

struct GroupingTarget {
    std::uint16_t trackId = 0;
    double riskScore = 0.0;                 // [0,100]
    ThreatLevel level = ThreatLevel::Unknown;
    bool dataComplete = true;               // false：不参与分组
};

struct GroupingConfig {
    int maxGroups = 3;
    int maxTargetsPerGroup = 3;
    bool allowDuplicateAssignment = false;  // 第一版必须为 false
    bool groupByLevel = true;
    std::string algorithmVersion = "C-grouping-v1";
};

struct GroupAssignment {
    int groupId = 0;
    std::vector<std::uint16_t> targetIds;
    double minRiskScore = 0.0;
    double maxRiskScore = 0.0;
    std::string basis;  // 可解释依据
};

struct GroupingResult {
    std::vector<GroupAssignment> groups;
    std::vector<std::uint16_t> unassigned;   // 数据不足、重复批号、超出容量
    std::vector<std::string> checks;         // 约束检查说明
    std::string algorithmVersion;
    bool validConfig = true;
};

bool isValidGroupingConfig(const GroupingConfig& config);

// 非法配置返回空 groups，全部目标进入 unassigned，validConfig=false。
GroupingResult groupTargets(const std::vector<GroupingTarget>& targets,
                            const GroupingConfig& config);

}  // namespace drone

#include "decision/target_grouper.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace drone {
namespace {

const char* levelName(ThreatLevel level) {
    switch (level) {
    case ThreatLevel::VeryHigh:
        return "VeryHigh";
    case ThreatLevel::High:
        return "High";
    case ThreatLevel::Medium:
        return "Medium";
    case ThreatLevel::Low:
        return "Low";
    case ThreatLevel::Unknown:
        return "Unknown";
    }
    return "Unknown";
}

bool isValidTarget(const GroupingTarget& target) {
    return std::isfinite(target.riskScore) && target.riskScore >= 0.0 &&
           target.riskScore <= 100.0;
}

}  // namespace

bool isValidGroupingConfig(const GroupingConfig& config) {
    return config.maxGroups >= 1 && config.maxTargetsPerGroup >= 1 &&
           !config.allowDuplicateAssignment;
}

GroupingResult groupTargets(const std::vector<GroupingTarget>& targets,
                            const GroupingConfig& config) {
    GroupingResult result;
    result.algorithmVersion = config.algorithmVersion;

    if (!isValidGroupingConfig(config)) {
        result.validConfig = false;
        result.checks.push_back("invalid config: maxGroups/capacity must be >= 1, "
                                "duplicate assignment is not supported");
        for (const GroupingTarget& target : targets) {
            result.unassigned.push_back(target.trackId);
        }
        return result;
    }

    // 1. 过滤：数据不完整、分数非法、重复批号
    std::vector<GroupingTarget> candidates;
    candidates.reserve(targets.size());
    std::set<std::uint16_t> seen;

    for (const GroupingTarget& target : targets) {
        if (!target.dataComplete || !isValidTarget(target)) {
            result.unassigned.push_back(target.trackId);
            continue;
        }
        if (!seen.insert(target.trackId).second) {
            result.unassigned.push_back(target.trackId);
            continue;
        }
        candidates.push_back(target);
    }

    // 2. 排序：等级优先（可选），再按分数降序，同分按批号升序
    std::sort(candidates.begin(), candidates.end(),
              [&config](const GroupingTarget& left, const GroupingTarget& right) {
                  if (config.groupByLevel && left.level != right.level) {
                      return static_cast<int>(left.level) > static_cast<int>(right.level);
                  }
                  if (left.riskScore != right.riskScore) {
                      return left.riskScore > right.riskScore;
                  }
                  return left.trackId < right.trackId;
              });

    // 3. 贪心填充：组满开新组，达到组数上限后剩余进入 unassigned
    std::size_t index = 0;
    while (index < candidates.size() && static_cast<int>(result.groups.size()) < config.maxGroups) {
        GroupAssignment group;
        group.groupId = static_cast<int>(result.groups.size()) + 1;

        const std::size_t end = std::min(candidates.size(),
                                         index + static_cast<std::size_t>(
                                                     config.maxTargetsPerGroup));
        for (std::size_t i = index; i < end; ++i) {
            group.targetIds.push_back(candidates[i].trackId);
            if (group.targetIds.size() == 1) {
                group.minRiskScore = candidates[i].riskScore;
                group.maxRiskScore = candidates[i].riskScore;
            } else {
                group.minRiskScore = std::min(group.minRiskScore, candidates[i].riskScore);
                group.maxRiskScore = std::max(group.maxRiskScore, candidates[i].riskScore);
            }
        }

        group.basis = std::string("sorted by ") +
                      (config.groupByLevel ? "level desc, " : "") +
                      "risk desc, trackId asc; capacity=" +
                      std::to_string(config.maxTargetsPerGroup);

        result.groups.push_back(std::move(group));
        index = end;
    }

    for (; index < candidates.size(); ++index) {
        result.unassigned.push_back(candidates[index].trackId);
    }

    // 4. 约束检查
    result.checks.push_back("groups=" + std::to_string(result.groups.size()) +
                            " <= maxGroups=" + std::to_string(config.maxGroups));
    for (const GroupAssignment& group : result.groups) {
        result.checks.push_back("group " + std::to_string(group.groupId) + " size=" +
                                std::to_string(group.targetIds.size()) +
                                " <= capacity=" +
                                std::to_string(config.maxTargetsPerGroup));
    }
    result.checks.push_back("assigned=" +
                            std::to_string(targets.size() - result.unassigned.size()) +
                            ", unassigned=" + std::to_string(result.unassigned.size()) +
                            ", input=" + std::to_string(targets.size()));

    return result;
}

}  // namespace drone

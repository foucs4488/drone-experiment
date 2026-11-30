// target_grouper 单元测试（零依赖，待 B 统一测试框架后迁移）

#include "decision/target_grouper.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using drone::GroupingConfig;
using drone::GroupingResult;
using drone::GroupingTarget;
using drone::ThreatLevel;

int g_checks = 0;
int g_failures = 0;

void checkTrue(const char* name, bool condition) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    } else {
        std::printf("ok   %s\n", name);
    }
}

GroupingTarget target(std::uint16_t id, double score, ThreatLevel level,
                      bool complete = true) {
    GroupingTarget value;
    value.trackId = id;
    value.riskScore = score;
    value.level = level;
    value.dataComplete = complete;
    return value;
}

bool idsEqual(const std::vector<std::uint16_t>& actual,
              const std::vector<std::uint16_t>& expected) {
    return actual == expected;
}

GroupingConfig baseConfig() {
    GroupingConfig config;
    config.maxGroups = 3;
    config.maxTargetsPerGroup = 3;
    config.allowDuplicateAssignment = false;
    config.groupByLevel = true;
    return config;
}

}  // namespace

int main() {
    // 1. 空集
    {
        const GroupingResult result = drone::groupTargets({}, baseConfig());
        checkTrue("empty: no groups", result.groups.empty());
        checkTrue("empty: no unassigned", result.unassigned.empty());
        checkTrue("empty: checks recorded", !result.checks.empty());
        checkTrue("empty: valid config", result.validConfig);
    }

    // 2. 单目标
    {
        const GroupingResult result =
            drone::groupTargets({target(1, 80.0, ThreatLevel::VeryHigh)}, baseConfig());
        checkTrue("single: one group", result.groups.size() == 1);
        checkTrue("single: one target", result.groups[0].targetIds ==
                                             std::vector<std::uint16_t>{1});
        checkTrue("single: basis", !result.groups[0].basis.empty());
    }

    // 3. 恰好容量
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, 90.0, ThreatLevel::VeryHigh), target(2, 80.0, ThreatLevel::High),
             target(3, 70.0, ThreatLevel::Medium)},
            baseConfig());
        checkTrue("capacity: one group", result.groups.size() == 1);
        checkTrue("capacity: three targets", result.groups[0].targetIds.size() == 3);
        checkTrue("capacity: no unassigned", result.unassigned.empty());
    }

    // 4. 超出容量开新组
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, 90.0, ThreatLevel::VeryHigh), target(2, 80.0, ThreatLevel::High),
             target(3, 70.0, ThreatLevel::Medium), target(4, 60.0, ThreatLevel::High)},
            baseConfig());
        checkTrue("overflow: two groups", result.groups.size() == 2);
        checkTrue("overflow: first group 3", result.groups[0].targetIds.size() == 3);
        checkTrue("overflow: second group 1", result.groups[1].targetIds.size() == 1);
    }

    // 5. 组数上限
    {
        GroupingConfig config = baseConfig();
        config.maxGroups = 2;
        config.maxTargetsPerGroup = 3;
        std::vector<GroupingTarget> targets;
        for (std::uint16_t i = 1; i <= 7; ++i) {
            targets.push_back(target(i, 90.0 - i, ThreatLevel::High));
        }
        const GroupingResult result = drone::groupTargets(targets, config);
        checkTrue("max groups: two", result.groups.size() == 2);
        checkTrue("max groups: six assigned",
                  result.groups[0].targetIds.size() + result.groups[1].targetIds.size() == 6);
        checkTrue("max groups: one unassigned", result.unassigned.size() == 1);
    }

    // 6. 同分按批号升序
    {
        const GroupingResult result = drone::groupTargets(
            {target(3, 50.0, ThreatLevel::Medium), target(1, 50.0, ThreatLevel::Medium),
             target(2, 50.0, ThreatLevel::Medium)},
            baseConfig());
        checkTrue("tie: id ascending", idsEqual(result.groups[0].targetIds, {1, 2, 3}));
    }

    // 7. 数据不完整
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, 90.0, ThreatLevel::VeryHigh), target(2, 80.0, ThreatLevel::High, false)},
            baseConfig());
        checkTrue("incomplete: one assigned", result.groups[0].targetIds.size() == 1);
        checkTrue("incomplete: one unassigned",
                  result.unassigned == std::vector<std::uint16_t>{2});
    }

    // 8. 重复批号
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, 90.0, ThreatLevel::VeryHigh), target(1, 80.0, ThreatLevel::High)},
            baseConfig());
        checkTrue("duplicate: one assigned", result.groups[0].targetIds.size() == 1);
        checkTrue("duplicate: second unassigned",
                  result.unassigned == std::vector<std::uint16_t>{1});
    }

    // 9. 非法分数
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, -1.0, ThreatLevel::High), target(2, 101.0, ThreatLevel::High),
             target(3, std::nan(""), ThreatLevel::High)},
            baseConfig());
        checkTrue("invalid score: no groups", result.groups.empty());
        checkTrue("invalid score: all unassigned", result.unassigned.size() == 3);
    }

    // 10. 非法配置
    {
        GroupingConfig config = baseConfig();
        config.maxGroups = 0;
        const GroupingResult result =
            drone::groupTargets({target(1, 90.0, ThreatLevel::High)}, config);
        checkTrue("invalid config: flagged", !result.validConfig);
        checkTrue("invalid config: no groups", result.groups.empty());
        checkTrue("invalid config: unassigned", result.unassigned.size() == 1);

        GroupingConfig duplicate = baseConfig();
        duplicate.allowDuplicateAssignment = true;
        const GroupingResult duplicateResult =
            drone::groupTargets({target(1, 90.0, ThreatLevel::High)}, duplicate);
        checkTrue("duplicate config rejected", !duplicateResult.validConfig);
    }

    // 11. 等级优先
    {
        const GroupingResult result = drone::groupTargets(
            {target(1, 20.0, ThreatLevel::Low), target(2, 90.0, ThreatLevel::VeryHigh)},
            baseConfig());
        checkTrue("level first: very-high first",
                  result.groups[0].targetIds == std::vector<std::uint16_t>{2, 1});
    }

    // 12. 关闭等级分层后按分数
    {
        GroupingConfig config = baseConfig();
        config.groupByLevel = false;
        const GroupingResult result = drone::groupTargets(
            {target(1, 20.0, ThreatLevel::Low), target(2, 90.0, ThreatLevel::VeryHigh)},
            config);
        checkTrue("score only: high score first",
                  result.groups[0].targetIds == std::vector<std::uint16_t>{2, 1});
    }

    // 13. 确定性
    {
        const std::vector<GroupingTarget> targets = {
            target(1, 70.0, ThreatLevel::High), target(2, 70.0, ThreatLevel::High),
            target(3, 80.0, ThreatLevel::VeryHigh), target(4, 60.0, ThreatLevel::Medium)};
        const GroupingResult first = drone::groupTargets(targets, baseConfig());
        const GroupingResult second = drone::groupTargets(targets, baseConfig());
        checkTrue("deterministic: group count", first.groups.size() == second.groups.size());
        for (std::size_t i = 0; i < first.groups.size(); ++i) {
            checkTrue("deterministic: group ids",
                      first.groups[i].targetIds == second.groups[i].targetIds);
        }
    }

    // 14. 总数守恒
    {
        std::vector<GroupingTarget> targets;
        for (std::uint16_t i = 1; i <= 9; ++i) {
            targets.push_back(target(i, 50.0 + i, ThreatLevel::Medium, i % 3 != 0));
        }
        const GroupingResult result = drone::groupTargets(targets, baseConfig());
        std::size_t assigned = 0;
        for (const auto& group : result.groups) {
            assigned += group.targetIds.size();
        }
        checkTrue("conservation: assigned + unassigned = input",
                  assigned + result.unassigned.size() == targets.size());
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// scenario 单元测试（零依赖，待 B 统一测试框架后迁移）
//
// 运行：编译 coordinates.cpp、target_motion.cpp、scenario.cpp 与本文件。
// 返回码 0 表示全部通过。

#include "simulation/scenario.h"

#include <cmath>
#include <cstdio>

namespace {

using drone::Scenario;
using drone::ScenarioConfig;
using drone::ScenarioKind;
using drone::TargetSpec;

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

void checkNear(const char* name, double actual, double expected, double tol) {
    ++g_checks;
    const double diff = std::fabs(actual - expected);
    if (!(diff <= tol)) {
        ++g_failures;
        std::printf("FAIL %-36s actual=%.6f expected=%.6f\n", name, actual, expected);
    } else {
        std::printf("ok   %-36s %.6f\n", name, actual);
    }
}

bool sameSpec(const TargetSpec& a, const TargetSpec& b) {
    return a.trackId == b.trackId && a.start.latitudeDeg == b.start.latitudeDeg &&
           a.start.longitudeDeg == b.start.longitudeDeg && a.start.altitudeM == b.start.altitudeM &&
           a.headingDeg == b.headingDeg &&
           a.horizontalSpeedMps == b.horizontalSpeedMps &&
           a.verticalSpeedMps == b.verticalSpeedMps &&
           a.turnRateDegPerSec == b.turnRateDegPerSec && a.type == b.type && a.size == b.size;
}

bool sameScenario(const Scenario& a, const Scenario& b) {
    if (a.kind != b.kind || a.seed != b.seed || a.name != b.name ||
        a.radar.latitudeDeg != b.radar.latitudeDeg ||
        a.radar.longitudeDeg != b.radar.longitudeDeg ||
        a.radar.altitudeM != b.radar.altitudeM ||
        a.detectionRangeM != b.detectionRangeM ||
        a.durationSeconds != b.durationSeconds ||
        a.samplePeriodSeconds != b.samplePeriodSeconds ||
        a.targets.size() != b.targets.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.targets.size(); ++i) {
        if (!sameSpec(a.targets[i], b.targets[i])) {
            return false;
        }
    }
    return true;
}

ScenarioConfig configOf(ScenarioKind kind, std::uint32_t seed, int count = 5) {
    ScenarioConfig config;
    config.kind = kind;
    config.seed = seed;
    config.targetCount = count;
    return config;
}

}  // namespace

int main() {
    using namespace drone;

    // 1. 三种场景的基本结构
    {
        const ScenarioKind kinds[] = {ScenarioKind::StraightLine, ScenarioKind::Crossing,
                                      ScenarioKind::InOutRange};
        for (ScenarioKind kind : kinds) {
            const ScenarioConfig config = configOf(kind, 42, 6);
            checkTrue("config valid", isValidScenarioConfig(config));
            const Scenario scenario = makeScenario(config);
            checkTrue("target count", scenario.targets.size() == 6);
            checkTrue("name matches", scenario.name == toString(kind));
            checkNear("range preserved", scenario.detectionRangeM, 50000.0, 0.0);
            checkNear("period preserved", scenario.samplePeriodSeconds, 0.02, 0.0);

            bool idsUnique = true;
            bool specsValid = true;
            for (std::size_t i = 0; i < scenario.targets.size(); ++i) {
                if (scenario.targets[i].trackId != i + 1) {
                    idsUnique = false;
                }
                if (!isValidSpec(scenario.targets[i])) {
                    specsValid = false;
                }
            }
            checkTrue("ids are 1..N", idsUnique);
            checkTrue("all specs valid", specsValid);
        }
    }

    // 2. 同一 seed 逐字段可复现
    {
        const ScenarioKind kinds[] = {ScenarioKind::StraightLine, ScenarioKind::Crossing,
                                      ScenarioKind::InOutRange};
        for (ScenarioKind kind : kinds) {
            const ScenarioConfig config = configOf(kind, 2026, 8);
            const Scenario first = makeScenario(config);
            const Scenario second = makeScenario(config);
            checkTrue("same seed is identical", sameScenario(first, second));
        }
    }

    // 3. 不同 seed 产生不同目标
    {
        const Scenario a = makeScenario(configOf(ScenarioKind::StraightLine, 1, 5));
        const Scenario b = makeScenario(configOf(ScenarioKind::StraightLine, 2, 5));
        bool differs = false;
        for (std::size_t i = 0; i < a.targets.size(); ++i) {
            if (!sameSpec(a.targets[i], b.targets[i])) {
                differs = true;
                break;
            }
        }
        checkTrue("different seed differs", differs);
    }

    // 4. 非法配置
    {
        ScenarioConfig config = configOf(ScenarioKind::StraightLine, 1);
        config.targetCount = 0;
        checkTrue("reject zero targets", !isValidScenarioConfig(config));
        checkTrue("zero targets gives empty scenario", makeScenario(config).targets.empty());

        config = configOf(ScenarioKind::StraightLine, 1);
        config.durationSeconds = 0.0;
        checkTrue("reject zero duration", !isValidScenarioConfig(config));

        config = configOf(ScenarioKind::StraightLine, 1);
        config.samplePeriodSeconds = -0.01;
        checkTrue("reject negative period", !isValidScenarioConfig(config));

        config = configOf(ScenarioKind::StraightLine, 1);
        config.detectionRangeM = 0.0;
        checkTrue("reject zero range", !isValidScenarioConfig(config));

        config = configOf(ScenarioKind::StraightLine, 1);
        config.radar.latitudeDeg = 91.0;
        checkTrue("reject invalid radar", !isValidScenarioConfig(config));

        config = configOf(ScenarioKind::StraightLine, 1);
        config.targetCount = 1001;
        checkTrue("reject too many targets", !isValidScenarioConfig(config));
    }

    // 5. InOutRange：起点在外、中点穿过、终点再次在外
    {
        const ScenarioConfig config = configOf(ScenarioKind::InOutRange, 7, 4);
        const Scenario scenario = makeScenario(config);
        const double range = scenario.detectionRangeM;
        const double half = scenario.durationSeconds / 2.0;

        for (const TargetSpec& spec : scenario.targets) {
            const double startDistance =
                geodeticToPolar(scenario.radar, positionAt(spec, 0.0)).distanceM;
            const double midDistance =
                geodeticToPolar(scenario.radar, positionAt(spec, half)).distanceM;
            const double endDistance =
                geodeticToPolar(scenario.radar, positionAt(spec, scenario.durationSeconds))
                    .distanceM;
            checkNear("in-out: start outside", startDistance, range * 1.5, range * 0.01);
            checkTrue("in-out: middle inside", midDistance < range * 0.1);
            checkTrue("in-out: end outside", endDistance > range);
        }
    }

    // 6. Crossing：成对目标航向相反
    {
        const Scenario scenario = makeScenario(configOf(ScenarioKind::Crossing, 11, 6));
        checkTrue("crossing has at least a pair", scenario.targets.size() >= 2);
        const double diff = std::fabs(normalizeAzimuthDeg(
            scenario.targets[0].headingDeg - scenario.targets[1].headingDeg));
        checkNear("crossing pair is opposite", diff, 180.0, 1e-9);
    }

    // 7. StraightLine：航向合法、速度为正
    {
        const Scenario scenario = makeScenario(configOf(ScenarioKind::StraightLine, 5, 10));
        bool allOk = true;
        for (const TargetSpec& spec : scenario.targets) {
            if (!(spec.headingDeg >= 0.0 && spec.headingDeg < 360.0) ||
                !(spec.horizontalSpeedMps > 0.0)) {
                allOk = false;
            }
        }
        checkTrue("straight-line headings/speeds valid", allOk);
    }

    // 8. 名称映射稳定
    {
        checkTrue("name straight-line", std::string(toString(ScenarioKind::StraightLine)) ==
                                             "straight-line");
        checkTrue("name crossing",
                  std::string(toString(ScenarioKind::Crossing)) == "crossing");
        checkTrue("name in-out-range",
                  std::string(toString(ScenarioKind::InOutRange)) == "in-out-range");
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

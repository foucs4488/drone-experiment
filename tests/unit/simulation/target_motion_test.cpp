// target_motion 单元测试（零依赖，待 B 统一测试框架后迁移）
//
// 运行：编译 coordinates.cpp、target_motion.cpp 与本文件，执行生成的 exe。
// 返回码 0 表示全部通过。

#include "simulation/target_motion.h"

#include <cmath>
#include <cstdio>

namespace {

int g_checks = 0;
int g_failures = 0;

void checkNear(const char* name, double actual, double expected, double tol) {
    ++g_checks;
    const double diff = std::fabs(actual - expected);
    if (!(diff <= tol)) {
        ++g_failures;
        std::printf("FAIL %-40s actual=%.9f expected=%.9f diff=%.3e\n", name, actual,
                    expected, diff);
    } else {
        std::printf("ok   %-40s %.9f\n", name, actual);
    }
}

void checkTrue(const char* name, bool condition) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    } else {
        std::printf("ok   %s\n", name);
    }
}

drone::TargetSpec baseSpec() {
    drone::TargetSpec spec;
    spec.trackId = 7;
    spec.start = drone::GeoPoint{30.0, 120.0, 100.0};
    spec.headingDeg = 0.0;
    spec.horizontalSpeedMps = 10.0;
    return spec;
}

// 把解析位置换算回 ENU，便于与真值比较
drone::EnuPoint enuOf(const drone::TargetSpec& spec, double t) {
    return drone::geodeticToEnu(spec.start, drone::positionAt(spec, t));
}

}  // namespace

int main() {
    using namespace drone;
    const TargetSpec base = baseSpec();

    // 1. t = 0 回到起点
    {
        const EnuPoint enu = enuOf(base, 0.0);
        checkNear("t=0 east", enu.eastM, 0.0, 1e-6);
        checkNear("t=0 north", enu.northM, 0.0, 1e-6);
        checkNear("t=0 up", enu.upM, 0.0, 1e-6);
    }

    // 2. 正北 10 m/s × 60 s
    {
        const EnuPoint enu = enuOf(base, 60.0);
        checkNear("north east", enu.eastM, 0.0, 1e-3);
        checkNear("north north", enu.northM, 600.0, 1e-3);
    }

    // 3. 正东 10 m/s × 60 s
    {
        TargetSpec spec = base;
        spec.headingDeg = 90.0;
        const EnuPoint enu = enuOf(spec, 60.0);
        checkNear("east east", enu.eastM, 600.0, 1e-3);
        checkNear("east north", enu.northM, 0.0, 1e-3);
    }

    // 4. 45° 航向
    {
        TargetSpec spec = base;
        spec.headingDeg = 45.0;
        const EnuPoint enu = enuOf(spec, 60.0);
        checkNear("45 east", enu.eastM, 424.264068712, 1e-3);
        checkNear("45 north", enu.northM, 424.264068712, 1e-3);
    }

    // 5. 爬升 5 m/s
    {
        TargetSpec spec = base;
        spec.verticalSpeedMps = 5.0;
        const EnuPoint enu = enuOf(spec, 60.0);
        checkNear("climb north", enu.northM, 600.0, 1e-3);
        checkNear("climb up", enu.upM, 300.0, 1e-3);
        checkNear("climb speed", speedAt(spec, 60.0), std::sqrt(125.0), 1e-9);
    }

    // 6. 右转 1°/s，持续 90 s，航向从 0° 到 90°
    {
        TargetSpec spec = base;
        spec.turnRateDegPerSec = 1.0;
        const double radius = 10.0 / (3.14159265358979323846 / 180.0);
        const EnuPoint enu = enuOf(spec, 90.0);
        checkNear("right turn east", enu.eastM, radius, 1e-2);
        checkNear("right turn north", enu.northM, radius, 1e-2);
        checkNear("right turn heading", headingAt(spec, 90.0), 90.0, 1e-9);
        // 弧长 = R × (π/2) = 900 m
        checkNear("right turn arc", radius * 3.14159265358979323846 / 2.0, 900.0, 1e-9);
    }

    // 7. 左转 -1°/s
    {
        TargetSpec spec = base;
        spec.turnRateDegPerSec = -1.0;
        const EnuPoint enu = enuOf(spec, 90.0);
        checkNear("left turn east", enu.eastM, -572.957795131, 1e-2);
        checkNear("left turn north", enu.northM, 572.957795131, 1e-2);
        checkNear("left turn heading", headingAt(spec, 90.0), 270.0, 1e-9);
    }

    // 8. 长时间运行不漂移：3600 s 正北应恰好 36 km
    {
        const EnuPoint enu = enuOf(base, 3600.0);
        checkNear("long run north", enu.northM, 36000.0, 1e-2);
        checkNear("long run east", enu.eastM, 0.0, 1e-2);
    }

    // 9. 航向归一化：350° + 10°/s × 6 s = 410° → 50°
    {
        TargetSpec spec = base;
        spec.headingDeg = 350.0;
        spec.turnRateDegPerSec = 10.0;
        checkNear("heading wrap", headingAt(spec, 6.0), 50.0, 1e-9);
    }

    // 10. 速度为 0 时原地转弯：位置不变，航向改变
    {
        TargetSpec spec = base;
        spec.horizontalSpeedMps = 0.0;
        spec.turnRateDegPerSec = 1.0;
        const EnuPoint enu = enuOf(spec, 30.0);
        checkNear("hover east", enu.eastM, 0.0, 1e-6);
        checkNear("hover north", enu.northM, 0.0, 1e-6);
        checkNear("hover heading", headingAt(spec, 30.0), 30.0, 1e-9);
    }

    // 11. 非法输入：NaN 航向、负速度
    {
        TargetSpec bad = base;
        bad.headingDeg = std::nan("");
        checkTrue("nan heading invalid", !isValidSpec(bad));
        const GeoPoint pos = positionAt(bad, 60.0);
        checkTrue("invalid returns start", pos.latitudeDeg == bad.start.latitudeDeg &&
                                            pos.longitudeDeg == bad.start.longitudeDeg);

        TargetSpec negative = base;
        negative.horizontalSpeedMps = -1.0;
        checkTrue("negative speed invalid", !isValidSpec(negative));
    }

    // 12. 负时间按 0 处理
    {
        const EnuPoint enu = enuOf(base, -10.0);
        checkNear("negative t east", enu.eastM, 0.0, 1e-6);
        checkNear("negative t north", enu.northM, 0.0, 1e-6);
    }

    // 13. 确定性：同输入两次调用逐位相同
    {
        const GeoPoint a = positionAt(base, 123.456);
        const GeoPoint b = positionAt(base, 123.456);
        checkTrue("deterministic", a.latitudeDeg == b.latitudeDeg &&
                                       a.longitudeDeg == b.longitudeDeg &&
                                       a.altitudeM == b.altitudeM);
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

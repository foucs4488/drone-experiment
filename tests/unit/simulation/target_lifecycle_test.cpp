// target_lifecycle 单元测试（零依赖，待 B 统一测试框架后迁移）

#include "simulation/target_lifecycle.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using drone::GeoPoint;
using drone::LifecycleConfig;
using drone::LifecycleUpdate;
using drone::TargetLifecycle;
using drone::TargetSpec;
using drone::TrackEvent;
using drone::TrackEventKind;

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
        std::printf("FAIL %-38s actual=%.6f expected=%.6f\n", name, actual, expected);
    } else {
        std::printf("ok   %-38s %.6f\n", name, actual);
    }
}

const GeoPoint kRadar{30.0, 120.0, 50.0};

TargetSpec specNorthOf(std::uint16_t id, double northM) {
    TargetSpec spec;
    spec.trackId = id;
    spec.start = drone::enuToGeodetic(kRadar, drone::EnuPoint{0.0, northM, 0.0});
    spec.headingDeg = 0.0;
    spec.horizontalSpeedMps = 0.0;
    spec.type = drone::TargetType::RotaryWingUav;
    spec.size = drone::TargetSize::Small;
    return spec;
}

std::vector<TrackEventKind> kindsOf(const LifecycleUpdate& update) {
    std::vector<TrackEventKind> kinds;
    for (const TrackEvent& event : update.events) {
        kinds.push_back(event.kind);
    }
    return kinds;
}

LifecycleConfig baseConfig() {
    LifecycleConfig config;
    config.detectionRangeM = 50000.0;
    config.lostThreshold = 3;
    config.removeAfterExpiredFrames = 2;
    config.initialQuality = 100;
    config.qualityDecayPerLost = 20;
    config.qualityRecoverPerHit = 10;
    config.missProbability = 0.0;
    config.seed = 7;
    return config;
}

}  // namespace

int main() {
    // 1. 空输入
    {
        TargetLifecycle lifecycle(baseConfig());
        const LifecycleUpdate update = lifecycle.update({}, kRadar, 0.0);
        checkTrue("empty: no tracks", update.tracks.empty());
        checkTrue("empty: no events", update.events.empty());
    }

    // 2. 目标进入范围
    {
        TargetLifecycle lifecycle(baseConfig());
        const LifecycleUpdate update =
            lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        checkTrue("enter: one added", kindsOf(update) == std::vector<TrackEventKind>{
                                                       TrackEventKind::Added});
        checkTrue("enter: one track", update.tracks.size() == 1);
        checkNear("enter: distance", update.tracks[0].distance, 1000.0, 1e-3);
        checkNear("enter: azimuth", update.tracks[0].azimuth, 0.0, 1e-6);
        checkTrue("enter: quality", update.tracks[0].quality == 100);
        checkTrue("enter: track type search",
                  update.tracks[0].trackType == drone::TrackType::Search);
        checkTrue("enter: point detected",
                  update.tracks[0].trackPointType == drone::TrackPointType::Detected);
    }

    // 3. 第二帧更新
    {
        TargetLifecycle lifecycle(baseConfig());
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        const LifecycleUpdate update =
            lifecycle.update({specNorthOf(1, 1200.0)}, kRadar, 1.0);
        checkTrue("update: one updated", kindsOf(update) == std::vector<TrackEventKind>{
                                                          TrackEventKind::Updated});
        checkNear("update: distance", update.tracks[0].distance, 1200.0, 1e-3);
        checkTrue("update: lost count reset", update.tracks[0].lostCount == 0);
    }

    // 4. 超出范围的新目标不建航迹
    {
        TargetLifecycle lifecycle(baseConfig());
        const LifecycleUpdate update =
            lifecycle.update({specNorthOf(9, 60000.0)}, kRadar, 0.0);
        checkTrue("out of range: no tracks", update.tracks.empty());
        checkTrue("out of range: no events", update.events.empty());
    }

    // 5. 已有目标飞出范围 -> Lost
    {
        TargetLifecycle lifecycle(baseConfig());
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        const LifecycleUpdate update =
            lifecycle.update({specNorthOf(1, 60000.0)}, kRadar, 1.0);
        checkTrue("lost: event", kindsOf(update) == std::vector<TrackEventKind>{
                                             TrackEventKind::Lost});
        checkTrue("lost: count", update.tracks[0].lostCount == 1);
        checkTrue("lost: quality", update.tracks[0].quality == 80);
        checkTrue("lost: extrapolated",
                  update.tracks[0].trackPointType == drone::TrackPointType::Extrapolated);
    }

    // 6. 连续丢失 -> Expired -> Removed
    {
        TargetLifecycle lifecycle(baseConfig());
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);

        const LifecycleUpdate lost1 = lifecycle.update({}, kRadar, 1.0);
        const LifecycleUpdate lost2 = lifecycle.update({}, kRadar, 2.0);
        const LifecycleUpdate expired = lifecycle.update({}, kRadar, 3.0);
        checkTrue("expire: first lost", kindsOf(lost1) ==
                                             std::vector<TrackEventKind>{TrackEventKind::Lost});
        checkTrue("expire: second lost", kindsOf(lost2) ==
                                              std::vector<TrackEventKind>{TrackEventKind::Lost});
        checkTrue("expire: third expired", kindsOf(expired) ==
                                                std::vector<TrackEventKind>{TrackEventKind::Expired});
        checkTrue("expire: quality floor", expired.tracks[0].quality == 40);

        // removeAfterExpiredFrames = 2：第 1、2 帧无事件，第 3 帧 Removed
        const LifecycleUpdate wait1 = lifecycle.update({}, kRadar, 4.0);
        const LifecycleUpdate wait2 = lifecycle.update({}, kRadar, 5.0);
        const LifecycleUpdate removed = lifecycle.update({}, kRadar, 6.0);
        checkTrue("remove: wait1 no event", wait1.events.empty());
        checkTrue("remove: wait2 no event", wait2.events.empty());
        checkTrue("remove: event", kindsOf(removed) ==
                                        std::vector<TrackEventKind>{TrackEventKind::Removed});
        checkTrue("remove: snapshot empty", removed.tracks.empty());
    }

    // 7. Expired 未移除时重新出现 -> Updated
    {
        TargetLifecycle lifecycle(baseConfig());
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        lifecycle.update({}, kRadar, 1.0);
        lifecycle.update({}, kRadar, 2.0);
        lifecycle.update({}, kRadar, 3.0);  // Expired

        const LifecycleUpdate back =
            lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 4.0);
        checkTrue("revive: updated", kindsOf(back) ==
                                          std::vector<TrackEventKind>{TrackEventKind::Updated});
        checkTrue("revive: lost reset", back.tracks[0].lostCount == 0);
        checkTrue("revive: quality recovers", back.tracks[0].quality == 50);
    }

    // 8. Removed 后重新出现 -> Added
    {
        TargetLifecycle lifecycle(baseConfig());
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        lifecycle.update({}, kRadar, 1.0);
        lifecycle.update({}, kRadar, 2.0);
        lifecycle.update({}, kRadar, 3.0);  // Expired
        lifecycle.update({}, kRadar, 4.0);
        lifecycle.update({}, kRadar, 5.0);
        lifecycle.update({}, kRadar, 6.0);  // Removed

        const LifecycleUpdate again =
            lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 7.0);
        checkTrue("re-add: added", kindsOf(again) ==
                                        std::vector<TrackEventKind>{TrackEventKind::Added});
        checkTrue("re-add: quality initial", again.tracks[0].quality == 100);
    }

    // 9. 漏检概率 1.0：真值存在但不可见
    {
        LifecycleConfig config = baseConfig();
        config.missProbability = 1.0;
        TargetLifecycle lifecycle(config);
        const LifecycleUpdate update =
            lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        checkTrue("miss: no tracks", update.tracks.empty());
        checkTrue("miss: no events", update.events.empty());
    }

    // 10. 确定性：同配置、同序列产生同样事件
    {
        auto run = [](std::vector<TrackEventKind>& kinds) {
            TargetLifecycle lifecycle(baseConfig());
            lifecycle.update({specNorthOf(1, 1000.0), specNorthOf(2, 2000.0)}, kRadar, 0.0);
            lifecycle.update({specNorthOf(1, 1500.0)}, kRadar, 1.0);
            const LifecycleUpdate update = lifecycle.update({}, kRadar, 2.0);
            kinds = kindsOf(update);
        };
        std::vector<TrackEventKind> first;
        std::vector<TrackEventKind> second;
        run(first);
        run(second);
        checkTrue("deterministic events", first == second);
    }

    // 11. 质量不会低于 0
    {
        LifecycleConfig config = baseConfig();
        config.qualityDecayPerLost = 100;
        config.lostThreshold = 10;
        TargetLifecycle lifecycle(config);
        lifecycle.update({specNorthOf(1, 1000.0)}, kRadar, 0.0);
        lifecycle.update({}, kRadar, 1.0);
        const LifecycleUpdate update = lifecycle.update({}, kRadar, 2.0);
        checkTrue("quality clamp", update.tracks[0].quality == 0);
    }

    // 12. 同一帧重复批号只处理第一条，不崩溃
    {
        TargetLifecycle lifecycle(baseConfig());
        const LifecycleUpdate update = lifecycle.update(
            {specNorthOf(1, 1000.0), specNorthOf(1, 2000.0)}, kRadar, 0.0);
        checkTrue("duplicate id: one track", update.tracks.size() == 1);
        checkTrue("duplicate id: one event", update.events.size() == 1);
        checkNear("duplicate id: first wins", update.tracks[0].distance, 1000.0, 1e-3);
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// 目标生命周期
//
// 把“本帧真实存在的目标”变成“雷达当前跟踪的航迹”，并产生事件：
// Added / Updated / Lost / Expired / Removed。
//
// 规则（团队约定，协议未规定）：
//  - 目标进入探测范围且本帧被检测到：新建或更新航迹，lostCount 归零，质量回升
//  - 目标超出探测范围，或本帧漏检：已有航迹标记为 Lost，lostCount +1，质量下降
//  - 连续丢失达到 lostThreshold：标记 Expired
//  - Expired 持续 removeAfterExpiredFrames 帧：标记 Removed，从快照中移除
//  - Expired 但未 Removed 的目标重新出现：恢复为 Updated，不新建
//  - Removed 后再次出现：作为新航迹 Added
//
// 纯 C++17，无 Qt 依赖。

#pragma once

#include "models/target_track.h"
#include "simulation/target_motion.h"

#include <cstdint>
#include <map>
#include <random>
#include <vector>

namespace drone {

enum class TrackEventKind {
    Added,
    Updated,
    Lost,
    Expired,
    Removed,
};

struct TrackEvent {
    TrackEventKind kind = TrackEventKind::Added;
    std::uint16_t trackId = 0;
    double timestampSeconds = 0.0;
    double distanceM = 0.0;   // Lost/Expired 时为最后已知距离
    std::uint8_t quality = 0;
    std::uint8_t lostCount = 0;
};

struct LifecycleConfig {
    double detectionRangeM = 50000.0;
    int lostThreshold = 3;                 // 连续丢失多少帧判过期
    int removeAfterExpiredFrames = 10;     // 过期后多少帧移除
    std::uint8_t initialQuality = 100;
    std::uint8_t qualityDecayPerLost = 20;
    std::uint8_t qualityRecoverPerHit = 10;
    double missProbability = 0.0;          // 每帧漏检概率 [0,1]
    std::uint32_t seed = 1;
};

struct LifecycleUpdate {
    std::vector<TargetTrack> tracks;   // 当前快照，按 trackId 升序，不含 Removed
    std::vector<TrackEvent> events;
};

bool isValidLifecycleConfig(const LifecycleConfig& config);

class TargetLifecycle {
public:
    explicit TargetLifecycle(const LifecycleConfig& config = {});

    // truth 为本帧真实存在的目标；radar 为雷达位置；tSeconds 为仿真时间。
    // nowMs 写入航迹的 receivedAtMs（内部元数据，可为 0）。
    LifecycleUpdate update(const std::vector<TargetSpec>& truth, const GeoPoint& radar,
                           double tSeconds, std::int64_t nowMs = 0);

    const LifecycleConfig& config() const { return config_; }
    void reset();

private:
    struct State {
        TargetTrack track;
        bool expired = false;
        int expiredFrames = 0;
    };

    LifecycleConfig config_;
    std::mt19937 rng_;
    std::map<std::uint16_t, State> states_;
};

}  // namespace drone

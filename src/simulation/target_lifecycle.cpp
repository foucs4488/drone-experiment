#include "simulation/target_lifecycle.h"

#include "simulation/coordinates.h"

#include <algorithm>
#include <cmath>

namespace drone {
namespace {

constexpr double kPi       = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kMaxUnit  = 4294967296.0;  // 2^32

double uniform01(std::mt19937& engine) {
    return static_cast<double>(engine() - std::mt19937::min()) / kMaxUnit;
}

std::uint8_t clampQuality(int value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0, 100));
}

double horizontalDistance(const PolarPoint& polar) {
    return polar.distanceM * std::cos(polar.elevationDeg * kDegToRad);
}

// 用当前真值刷新航迹字段
void fillTrack(TargetTrack& track, const TargetSpec& spec, const GeoPoint& position,
               const PolarPoint& polar, double tSeconds, std::int64_t nowMs) {
    track.trackId = spec.trackId;
    track.longitude = position.longitudeDeg;
    track.latitude = position.latitudeDeg;
    track.altitude = static_cast<float>(position.altitudeM);

    track.distance = static_cast<float>(polar.distanceM);
    track.azimuth = static_cast<float>(polar.azimuthDeg);
    track.elevation = static_cast<float>(polar.elevationDeg);

    track.speed = static_cast<float>(speedAt(spec, tSeconds));
    track.heading = static_cast<float>(headingAt(spec, tSeconds));
    track.intensity = 0.0f;  // 仿真默认，未建模

    track.targetType = spec.type;
    track.targetSize = spec.size;
    track.trackPointType = TrackPointType::Detected;
    track.trackType = TrackType::Search;

    // 无误差模型：原始值等于补偿后值
    track.rawDistance = track.distance;
    track.rawAzimuth = track.azimuth;
    track.rawElevation = track.elevation;

    track.receivedAtMs = nowMs;
}

}  // namespace

bool isValidLifecycleConfig(const LifecycleConfig& config) {
    return std::isfinite(config.detectionRangeM) && config.detectionRangeM > 0.0 &&
           config.lostThreshold >= 1 && config.removeAfterExpiredFrames >= 0 &&
           config.initialQuality <= 100 && config.qualityDecayPerLost <= 100 &&
           config.qualityRecoverPerHit <= 100 && std::isfinite(config.missProbability) &&
           config.missProbability >= 0.0 && config.missProbability <= 1.0;
}

TargetLifecycle::TargetLifecycle(const LifecycleConfig& config)
    : config_(config), rng_(config.seed) {}

void TargetLifecycle::reset() {
    states_.clear();
    rng_.seed(config_.seed);
}

LifecycleUpdate TargetLifecycle::update(const std::vector<TargetSpec>& truth,
                                       const GeoPoint& radar, double tSeconds,
                                       std::int64_t nowMs) {
    LifecycleUpdate result;
    if (!isValidLifecycleConfig(config_) || !isValidGeoPoint(radar) || !(tSeconds >= 0.0)) {
        return result;
    }

    // 1. 本帧可见目标（在范围内且未漏检）
    struct Visible {
        TargetSpec spec;
        GeoPoint position;
        PolarPoint polar;
    };
    std::map<std::uint16_t, Visible> visible;

    for (const TargetSpec& spec : truth) {
        if (!isValidSpec(spec)) {
            continue;
        }
        if (visible.find(spec.trackId) != visible.end()) {
            continue;  // 同一帧重复批号，保留第一条
        }

        const GeoPoint position = positionAt(spec, tSeconds);
        const PolarPoint polar = geodeticToPolar(radar, position);
        if (horizontalDistance(polar) > config_.detectionRangeM) {
            continue;  // 超出探测范围
        }
        if (config_.missProbability > 0.0 && uniform01(rng_) < config_.missProbability) {
            continue;  // 本帧漏检
        }
        visible.emplace(spec.trackId, Visible{spec, position, polar});
    }

    // 2. 更新或新建可见目标
    for (const auto& entry : visible) {
        const std::uint16_t id = entry.first;
        const Visible& hit = entry.second;

        auto found = states_.find(id);
        if (found == states_.end()) {
            State state;
            state.track.trackId = id;
            state.track.quality = config_.initialQuality;
            state.track.lostCount = 0;
            fillTrack(state.track, hit.spec, hit.position, hit.polar, tSeconds, nowMs);
            states_.emplace(id, state);
            result.events.push_back(TrackEvent{TrackEventKind::Added, id, tSeconds,
                                               hit.polar.distanceM, state.track.quality, 0});
        } else {
            State& state = found->second;
            state.expired = false;
            state.expiredFrames = 0;
            state.track.lostCount = 0;
            state.track.quality =
                clampQuality(static_cast<int>(state.track.quality) +
                             static_cast<int>(config_.qualityRecoverPerHit));
            fillTrack(state.track, hit.spec, hit.position, hit.polar, tSeconds, nowMs);
            result.events.push_back(TrackEvent{TrackEventKind::Updated, id, tSeconds,
                                               hit.polar.distanceM, state.track.quality, 0});
        }
    }

    // 3. 处理本帧不可见的目标
    for (auto it = states_.begin(); it != states_.end();) {
        if (visible.find(it->first) != visible.end()) {
            ++it;
            continue;
        }

        State& state = it->second;
        if (state.expired) {
            ++state.expiredFrames;
            if (state.expiredFrames > config_.removeAfterExpiredFrames) {
                result.events.push_back(TrackEvent{TrackEventKind::Removed, it->first, tSeconds,
                                                   state.track.distance, state.track.quality,
                                                   state.track.lostCount});
                it = states_.erase(it);
                continue;
            }
            ++it;
            continue;
        }

        state.track.lostCount = static_cast<std::uint8_t>(
            std::min(255, static_cast<int>(state.track.lostCount) + 1));
        state.track.quality = clampQuality(static_cast<int>(state.track.quality) -
                                           static_cast<int>(config_.qualityDecayPerLost));
        state.track.trackPointType = TrackPointType::Extrapolated;

        if (state.track.lostCount >= config_.lostThreshold) {
            state.expired = true;
            state.expiredFrames = 0;
            result.events.push_back(TrackEvent{TrackEventKind::Expired, it->first, tSeconds,
                                               state.track.distance, state.track.quality,
                                               state.track.lostCount});
        } else {
            result.events.push_back(TrackEvent{TrackEventKind::Lost, it->first, tSeconds,
                                               state.track.distance, state.track.quality,
                                               state.track.lostCount});
        }
        ++it;
    }

    // 4. 快照（map 顺序即 trackId 升序）
    result.tracks.reserve(states_.size());
    for (const auto& entry : states_) {
        result.tracks.push_back(entry.second.track);
    }
    return result;
}

}  // namespace drone

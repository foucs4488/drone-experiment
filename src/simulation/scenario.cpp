#include "simulation/scenario.h"

#include <cmath>
#include <random>

namespace drone {
namespace {

constexpr double kMaxUnit = 4294967296.0;  // 2^32

double uniform01(std::mt19937& engine) {
    return static_cast<double>(engine() - std::mt19937::min()) / kMaxUnit;
}

double uniformRange(std::mt19937& engine, double low, double high) {
    return low + (high - low) * uniform01(engine);
}

int uniformInt(std::mt19937& engine, int low, int high) {
    const int span = high - low + 1;
    return low + static_cast<int>(uniform01(engine) * span);
}

TargetType randomType(std::mt19937& engine) {
    return static_cast<TargetType>(uniformInt(engine, 0, 5));
}

TargetSize randomSize(std::mt19937& engine) {
    return static_cast<TargetSize>(uniformInt(engine, 0, 3));
}

// 在雷达周围按给定方位/距离/海拔取一个位置
GeoPoint randomPosition(const GeoPoint& radar, double azimuthDeg, double distanceM,
                        double altitudeM) {
    const double azimuthRad = azimuthDeg * 3.14159265358979323846 / 180.0;
    const EnuPoint enu{distanceM * std::sin(azimuthRad), distanceM * std::cos(azimuthRad),
                       altitudeM - radar.altitudeM};
    return enuToGeodetic(radar, enu);
}

}  // namespace

const char* toString(ScenarioKind kind) {
    switch (kind) {
    case ScenarioKind::StraightLine:
        return "straight-line";
    case ScenarioKind::Crossing:
        return "crossing";
    case ScenarioKind::InOutRange:
        return "in-out-range";
    }
    return "unknown";
}

bool isValidScenarioConfig(const ScenarioConfig& config) {
    return isValidGeoPoint(config.radar) && config.detectionRangeM > 0.0 &&
           config.durationSeconds > 0.0 && config.samplePeriodSeconds > 0.0 &&
           config.targetCount > 0 && config.targetCount <= 1000;
}

Scenario makeScenario(const ScenarioConfig& config) {
    Scenario scenario;
    scenario.kind = config.kind;
    scenario.seed = config.seed;
    scenario.name = toString(config.kind);
    scenario.radar = config.radar;
    scenario.detectionRangeM = config.detectionRangeM;
    scenario.durationSeconds = config.durationSeconds;
    scenario.samplePeriodSeconds = config.samplePeriodSeconds;

    if (!isValidScenarioConfig(config)) {
        return scenario;
    }

    std::mt19937 engine(config.seed);
    scenario.targets.reserve(static_cast<std::size_t>(config.targetCount));

    const double range = config.detectionRangeM;
    double crossingPairAzimuth = 0.0;

    for (int i = 0; i < config.targetCount; ++i) {
        TargetSpec spec;
        spec.trackId = static_cast<std::uint16_t>(i + 1);
        spec.type = randomType(engine);
        spec.size = randomSize(engine);

        switch (config.kind) {
        case ScenarioKind::StraightLine: {
            const double azimuth = uniformRange(engine, 0.0, 360.0);
            const double distance = uniformRange(engine, range * 0.05, range * 0.80);
            const double altitude = uniformRange(engine, 50.0, 500.0);
            spec.start = randomPosition(config.radar, azimuth, distance, altitude);
            spec.headingDeg = uniformRange(engine, 0.0, 360.0);
            spec.horizontalSpeedMps = uniformRange(engine, 10.0, 80.0);
            spec.verticalSpeedMps = 0.0;
            spec.turnRateDegPerSec = 0.0;
            break;
        }
        case ScenarioKind::Crossing: {
            // 两两成对：同一对从相对方位出发，朝雷达方向飞
            if (i % 2 == 0) {
                crossingPairAzimuth = uniformRange(engine, 0.0, 360.0);
            }
            const double azimuth = normalizeAzimuthDeg(crossingPairAzimuth + (i % 2) * 180.0);
            const double distance = uniformRange(engine, range * 0.50, range * 0.80);
            const double altitude = uniformRange(engine, 100.0, 400.0);
            spec.start = randomPosition(config.radar, azimuth, distance, altitude);
            spec.headingDeg = normalizeAzimuthDeg(azimuth + 180.0);
            spec.horizontalSpeedMps = uniformRange(engine, 20.0, 60.0);
            spec.verticalSpeedMps = 0.0;
            spec.turnRateDegPerSec = 0.0;
            break;
        }
        case ScenarioKind::InOutRange: {
            // 起点在 1.5 倍范围外，正对雷达；t = duration/2 时穿过雷达，
            // t = duration 时再次飞出范围。
            const double azimuth = uniformRange(engine, 0.0, 360.0);
            const double distance = range * 1.5;
            const double altitude = uniformRange(engine, 100.0, 500.0);
            spec.start = randomPosition(config.radar, azimuth, distance, altitude);
            spec.headingDeg = normalizeAzimuthDeg(azimuth + 180.0);
            spec.horizontalSpeedMps = 3.0 * range / config.durationSeconds;
            spec.verticalSpeedMps = 0.0;
            spec.turnRateDegPerSec = 0.0;
            break;
        }
        }

        scenario.targets.push_back(spec);
    }

    return scenario;
}

}  // namespace drone

#include "simulation/target_motion.h"

#include <cmath>

namespace drone {
namespace {

constexpr double kPi       = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

// 小于此角速度（rad/s）时按直线处理，避免 v/omega 放大浮点误差
constexpr double kTurnEpsilon = 1e-12;

bool finiteValue(double value) {
    return std::isfinite(value);
}

}  // namespace

bool isValidSpec(const TargetSpec& spec) {
    return isValidGeoPoint(spec.start) && finiteValue(spec.headingDeg) &&
           finiteValue(spec.horizontalSpeedMps) && spec.horizontalSpeedMps >= 0.0 &&
           finiteValue(spec.verticalSpeedMps) && finiteValue(spec.turnRateDegPerSec);
}

GeoPoint positionAt(const TargetSpec& spec, double tSeconds) {
    if (!isValidSpec(spec) || !(tSeconds > 0.0)) {
        return spec.start;
    }

    const double v = spec.horizontalSpeedMps;
    const double t = tSeconds;
    const double heading0 = spec.headingDeg * kDegToRad;
    const double omega = spec.turnRateDegPerSec * kDegToRad;

    double east = 0.0;
    double north = 0.0;

    if (std::fabs(omega) < kTurnEpsilon) {
        // 匀速直线：p = p0 + v * t * (sin h, cos h)
        east = v * t * std::sin(heading0);
        north = v * t * std::cos(heading0);
    } else {
        // 恒定转弯率：对速度向量积分
        //   east  = (v/ω) [cos(h0) - cos(h0+ωt)]
        //   north = (v/ω) [sin(h0+ωt) - sin(h0)]
        const double heading1 = heading0 + omega * t;
        const double radius = v / omega;
        east = radius * (std::cos(heading0) - std::cos(heading1));
        north = radius * (std::sin(heading1) - std::sin(heading0));
    }

    const EnuPoint enu{east, north, spec.verticalSpeedMps * t};
    return enuToGeodetic(spec.start, enu);
}

double headingAt(const TargetSpec& spec, double tSeconds) {
    if (!isValidSpec(spec)) {
        return 0.0;
    }
    const double t = tSeconds > 0.0 ? tSeconds : 0.0;
    return normalizeAzimuthDeg(spec.headingDeg + spec.turnRateDegPerSec * t);
}

double speedAt(const TargetSpec& spec, double /*tSeconds*/) {
    if (!isValidSpec(spec)) {
        return 0.0;
    }
    // 恒定速度模型：三维速率不随时间变化
    return std::hypot(spec.horizontalSpeedMps, spec.verticalSpeedMps);
}

}  // namespace drone

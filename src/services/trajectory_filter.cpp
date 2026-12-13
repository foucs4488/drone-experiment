#include "trajectory_filter.h"
#include <cmath>

namespace radar::history {

Estimate TrajectoryFilter::update(qint64 timeMs, QPointF observation) {
    const double dt = (double(timeMs) - double(lastMs_)) / 1000.0;
    const auto reset = [&](EstimateStatus reason) {
        initialized_ = true;
        lastMs_ = timeMs;
        state_ = {observation, {}, reason};
        return state_;
    };
    if (!initialized_) return reset(EstimateStatus::Initialized);
    if (dt <= 0) return reset(EstimateStatus::TimeReset);
    if (dt > 2) return reset(EstimateStatus::GapReset);
    const auto predicted = state_.position + state_.velocity * dt;
    const auto innovation = observation - predicted;
    if (std::hypot(innovation.x(), innovation.y()) > 35.0)
        return reset(EstimateStatus::InnovationReset);

    constexpr double alpha = 0.6;
    constexpr double beta = 0.15;
    state_ = {predicted + alpha * innovation, state_.velocity + (beta / dt) * innovation,
              EstimateStatus::Updated};
    lastMs_ = timeMs;
    return state_;
}

} // namespace radar::history

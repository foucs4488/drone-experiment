#pragma once

#include <QPointF>
#include <QtTypes>

namespace radar::history {

enum class EstimateStatus { Initialized, Updated, GapReset, TimeReset, InnovationReset };
struct Estimate {
    QPointF position;
    QPointF velocity;
    EstimateStatus status = EstimateStatus::Initialized;
};

// Alpha-beta v1.1.0. Every result preserves the separate input observation.
class TrajectoryFilter {
public:
    Estimate update(qint64 timeMs, QPointF observation);
private:
    bool initialized_ = false;
    qint64 lastMs_ = 0;
    Estimate state_;
};

} // namespace radar::history

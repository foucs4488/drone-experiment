#pragma once

#include "simulation/scenario.h"
#include <QString>
#include <atomic>

namespace radar::history {

struct ExportResult {
    qsizetype rows = 0;
    QString error;
};

// 只采样解析运动模型的真值，独立于 UDP、雷达命令和实时航迹缓存。
ExportResult exportSimulationCsv(const QString &path, const drone::ScenarioConfig &config,
                                 const std::atomic_bool *canceled = nullptr);

} // namespace radar::history

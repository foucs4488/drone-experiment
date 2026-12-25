#include "services/history_simulation_export.h"

#include "services/history_csv.h"
#include <QSaveFile>
#include <QTextStream>
#include <cmath>

namespace radar::history {

ExportResult exportSimulationCsv(const QString &path, const drone::ScenarioConfig &config,
                                 const std::atomic_bool *canceled) try {
    if (!path.endsWith(".csv", Qt::CaseInsensitive))
        return {0, QStringLiteral("请使用 .csv 文件名。")};
    if (!drone::isValidScenarioConfig(config) || config.durationSeconds > 86400.0) {
        return {0, QStringLiteral("场景参数无效或超出 24 小时。")};
    }
    const auto ticks = static_cast<int>(std::floor(config.durationSeconds)) + 1;
    if (static_cast<qsizetype>(ticks) * config.targetCount > kMaxHistoryRows) {
        return {0, QStringLiteral("以 1 秒采样将超过 500,000 行。请减少时长或目标数。")};
    }
    const auto scenario = drone::makeScenario(config);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {0, file.errorString()};
    }
    QTextStream out(&file);
    out.setRealNumberPrecision(12);
    out << "elapsed_ms,id,latitude_deg,longitude_deg,altitude_m,speed_mps,source,scene,seed\n";
    qsizetype rows = 0;
    const QString scene = QString::fromStdString(scenario.name);
    for (int second = 0; second < ticks; ++second) {
        if (canceled && *canceled) return {0, QStringLiteral("已取消导出。")};
        for (const auto &target : scenario.targets) {
            const auto position = drone::positionAt(target, second);
            out << second * 1000 << ',' << target.trackId << ','
                << position.latitudeDeg << ',' << position.longitudeDeg << ',' << position.altitudeM
                << ',' << drone::speedAt(target, second) << ",simulation," << scene << ','
                << scenario.seed << '\n';
            ++rows;
        }
        if (out.status() != QTextStream::Ok) {
            return {0, file.errorString()};
        }
    }
    out.flush();
    if (out.status() != QTextStream::Ok || file.size() > kMaxHistoryBytes) {
        return {0, file.error() == QFileDevice::NoError
                       ? QStringLiteral("无法完整写入可导入的 CSV。") : file.errorString()};
    }
    if (canceled && *canceled) return {0, QStringLiteral("已取消导出。")};
    if (!file.commit()) {
        return {0, file.errorString()};
    }
    return {rows, {}};
} catch (const std::bad_alloc &) {
    return {0, QStringLiteral("内存不足，未保存场景文件。")};
}

} // namespace radar::history

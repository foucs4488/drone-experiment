#include "history_reporting.h"
#include <QMap>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <new>

namespace radar::history {
namespace {
QString spreadsheetText(QString value) {
    const QString trimmed = value.trimmed();
    if (!trimmed.isEmpty() && QStringLiteral("=+-@＝＋－＠").contains(trimmed.front()))
        value.prepend(u'\'');
    return u'"' + value.replace(u'"', QStringLiteral("\"\"")) + u'"';
}

QString decimal(double value) {
    return QString::number(value, 'g', 17);
}

QString decimal(const std::optional<double> &value) {
    return value ? decimal(*value) : QString();
}

struct Statistics {
    qsizetype count = 0;
    qsizetype speedCount = 0;
    qsizetype intervals = 0;
    qint64 firstMs = 0;
    qint64 lastMs = 0;
    double sumIntervals = 0;
    double path = 0;
    double sumSpeed = 0;
    double maxSpeed = 0;
    QPointF previous;

    void add(const Record &record) {
        if (count == 0) {
            firstMs = record.timeMs;
        } else {
            const auto dt = record.timeMs - lastMs;
            if (dt <= 2000) {
                const auto step = record.horizontal - previous;
                path += std::hypot(step.x(), step.y());
                ++intervals;
                sumIntervals += dt;
            }
        }
        ++count;
        lastMs = record.timeMs;
        previous = record.horizontal;
        if (record.speedMps) {
            ++speedCount;
            sumSpeed += *record.speedMps;
            maxSpeed = std::max(maxSpeed, *record.speedMps);
        }
    }
};
}

QString exportReport(const QString &path, const ImportResult &dataset, const QString &trackId,
                     bool statistics, ImportControl *control, const QString &category,
                     std::optional<std::pair<qint64, qint64>> interval) try {
    if (dataset.inputFile.matches(path))
        return QStringLiteral("不能覆盖导入原件，请为导出结果另选文件名。");
    if (!path.endsWith(".csv", Qt::CaseInsensitive))
        return QStringLiteral("请使用 .csv 文件名。");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return file.errorString();
    QTextStream csv(&file);
    QMap<QString, Statistics> tracks;
    if (statistics) {
        csv << "track_id,observations,duration_ms,path_m,mean_interval_ms,speed_samples,mean_speed_mps,max_speed_mps\n";
    } else {
        csv << (dataset.time == TimeFormat::ElapsedMilliseconds ? "elapsed_ms" : "time_ms")
            << ",track_id,x_m,y_m,altitude_m,speed_mps,heading_deg,category,source_line\n";
    }
    qsizetype visited = 0;
    qsizetype matched = 0;
    for (const auto &row : dataset.rows) {
        ++visited;
        if (control) {
            if (control->canceled) return QStringLiteral("已取消导出。");
            if (visited % 256 == 0) control->progress = int(90 * visited / dataset.rows.size());
        }
        if (!trackId.isEmpty() && trackId != row.id) continue;
        if (!category.isEmpty() && category != row.category) continue;
        if (interval && (row.timeMs < interval->first || row.timeMs > interval->second)) continue;
        ++matched;
        if (statistics) {
            tracks[row.id].add(row);
        } else {
            csv << row.timeMs << ',' << spreadsheetText(row.id) << ',' << decimal(row.horizontal.x()) << ','
                << decimal(row.horizontal.y()) << ',' << decimal(row.altitudeM) << ',' << decimal(row.speedMps)
                << ',' << decimal(row.headingDeg) << ',' << spreadsheetText(row.category) << ',' << row.sourceLine << '\n';
        }
    }
    if (control && control->canceled) return QStringLiteral("已取消导出。");
    if (matched == 0) return QStringLiteral("当前筛选范围没有记录，未写入文件。");
    for (auto it = tracks.cbegin(); it != tracks.cend(); ++it) {
        if (control && control->canceled) return QStringLiteral("已取消导出。");
        const auto &row = it.value();
        csv << spreadsheetText(it.key()) << ',' << row.count << ',' << row.lastMs - row.firstMs << ','
            << decimal(row.path) << ',' << (row.intervals ? decimal(row.sumIntervals / row.intervals) : QString())
            << ',' << row.speedCount << ',' << (row.speedCount ? decimal(row.sumSpeed / row.speedCount) : QString())
            << ',' << (row.speedCount ? decimal(row.maxSpeed) : QString()) << '\n';
    }
    csv.flush();
    if (control && control->canceled) return QStringLiteral("已取消导出。");
    if (csv.status() != QTextStream::Ok || !file.commit()) return file.errorString();
    if (control) control->progress = 100;
    return {};
} catch (const std::bad_alloc &) {
    return QStringLiteral("内存不足，无法导出。");
}

} // namespace radar::history

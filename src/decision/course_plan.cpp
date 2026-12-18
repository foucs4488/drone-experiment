#include "course_plan.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <bitset>
#include <cmath>
#include <utility>

namespace radar::course {
using namespace observation;

static bool acceptable(const Settings &s) {
    for (double v : {s.range, s.speed, s.closing})
        if (!std::isfinite(v) || v <= 0) return false;
    for (double w : {s.nearWeight, s.speedWeight, s.trendWeight})
        if (!std::isfinite(w) || w < 0 || w > 1) return false;
    return std::abs(s.nearWeight + s.speedWeight + s.trendWeight - 1) < 1e-9 &&
           s.capacity > 0 && s.capacity <= 65536;
}

bool valid(const Plan &p, const EvaluationDataset &data, int frame) {
    if (!p.error.isEmpty() || !acceptable(p.settings) || frame < 0 || frame >= data.snapshots.size() ||
        p.groups < 1 || p.groups > 65537 || p.rows.isEmpty()) return false;
    const auto span = data.snapshots.at(frame);
    if (span.begin < 0 || span.end > data.observations.size() || p.rows.size() != span.end - span.begin)
        return false;
    std::bitset<65536> seen;
    QVector<int> counts(p.groups + 1);
    for (const auto &r : p.rows) {
        if (r.index < span.begin || r.index >= span.end || data.observations.at(r.index).trackId != r.id ||
            seen.test(r.id) || r.group < 1 || r.group > p.groups || ++counts[r.group] > p.settings.capacity)
            return false;
        seen.set(r.id);
    }
    return true;
}

Plan evaluate(const EvaluationDataset &data, int frame, Settings s, const std::atomic_bool &canceled) {
    Plan p;
    p.settings = s;
    p.error = QStringLiteral("参数或快照无效，请检查权重合计和数据。");
    if (!acceptable(s) || frame < 0 || frame >= data.snapshots.size()) return p;
    const auto span = data.snapshots.at(frame);
    if (span.begin < 0 || span.end > data.observations.size() || span.end <= span.begin ||
        span.end - span.begin > 65536) return p;

    // Only the latest strictly earlier sample of this ID supplies a trend.
    QVector<qsizetype> previous(65536, -1);
    for (qsizetype i = 0; i < span.begin; ++i) {
        if (canceled) return {};
        previous[data.observations.at(i).trackId] = i;
    }
    p.rows.reserve(span.end - span.begin);
    for (qsizetype i = span.begin; i < span.end; ++i) {
        if (canceled) return {};
        const auto &row = data.observations.at(i);
        const auto distance = row.value(Distance), speed = row.value(Speed);
        if (row.timestampMs != span.timestampMs || !distance || !speed || !std::isfinite(*distance) ||
            !std::isfinite(*speed) || *distance < 0 || *speed < 0) return p;
        std::optional<double> rate;
        if (previous.at(row.trackId) >= 0) {
            const auto &prior = data.observations.at(previous.at(row.trackId));
            const auto old = prior.value(Distance);
            const double seconds = (double(row.timestampMs) - double(prior.timestampMs)) / 1000.;
            if (!old || !std::isfinite(*old) || *old < 0 || seconds <= 0) return p;
            rate = (*old - *distance) / seconds;
            if (!std::isfinite(*rate)) return p;
        }
        p.rows.append(Ranked{row.trackId, i,
            100 * s.nearWeight * std::max(0., 1 - *distance / s.range),
            100 * s.speedWeight * std::min(1., *speed / s.speed),
            100 * s.trendWeight * std::clamp(rate.value_or(0) / s.closing, 0., 1.), rate, 0});
    }
    std::sort(p.rows.begin(), p.rows.end(), [](const Ranked &a, const Ranked &b) {
        return a.score() == b.score() ? a.id < b.id : a.score() > b.score();
    });
    const int count = (int(p.rows.size()) + s.capacity - 1) / s.capacity;
    for (int i = 0; i < p.rows.size(); ++i) p.rows[i].group = 1 + i % count;
    p.groups = count + 1; // One free destination for manual moves even when all groups are full.
    p.error.clear();
    if (!valid(p, data, frame)) p.error = QStringLiteral("批号重复或分组约束不满足。");
    return p;
}

bool move(Plan &p, int index, int destination) {
    if (index < 0 || index >= p.rows.size() || destination < 1 || destination > p.groups ||
        p.rows.at(index).group == destination) return false;
    int n = 0;
    for (const auto &r : std::as_const(p.rows))
        if (r.group == destination && ++n >= p.settings.capacity) return false;
    p.rows[index].group = destination;
    return true;
}

QString save(const QString &path, const EvaluationDataset &data, int frame, const Plan &p,
             const QStringList &events, const std::atomic_bool &canceled) {
    if (!valid(p, data, frame)) return QStringLiteral("分组约束检查失败");
    const auto &s = p.settings;
    const bool csv = path.endsWith(".csv", Qt::CaseInsensitive);
    QByteArray csvBytes;
    if (csv) csvBytes = "clock,timestamp_ms,rank,track_id,group,score,band,distance_points,speed_points,trend_points,closing_mps,quality,source_line\n";
    QJsonArray results;
    for (int index = 0; index < p.rows.size(); ++index) {
        const auto &r = p.rows.at(index);
        if (canceled) return QStringLiteral("已取消");
        const auto &o = data.observations.at(r.index);
        if (csv) {
            csvBytes += data.clock == Clock::VirtualMilliseconds ? "virtual_ms," : "unix_utc_ms,";
            csvBytes += QByteArray::number(data.snapshots.at(frame).timestampMs) + ',' +
                QByteArray::number(index + 1) + ',' +
                QByteArray::number(r.id) + ',' + QByteArray::number(r.group) + ',' +
                QByteArray::number(r.score(), 'g', 17) + ',' + QByteArray::number(r.band()) + ',' +
                QByteArray::number(r.nearPoints, 'g', 17) + ',' + QByteArray::number(r.speedPoints, 'g', 17) + ',' +
                QByteArray::number(r.trendPoints, 'g', 17) + ',';
            if (r.closing) csvBytes += QByteArray::number(*r.closing, 'g', 17);
            csvBytes += ',';
            if (auto q = o.value(Quality)) csvBytes += QByteArray::number(*q);
            csvBytes += ',' + QByteArray::number(qint64(o.sourceLine)) + '\n';
            continue;
        }
        QJsonObject target{{"rank", int(results.size()) + 1}, {"track_id", r.id}, {"group", r.group},
            {"score", r.score()}, {"band", r.band()}, {"distance_points", r.nearPoints}, {"speed_points", r.speedPoints},
            {"trend_points", r.trendPoints}, {"source_line", qint64(o.sourceLine)},
            {"distance_m", *o.value(Distance)}, {"speed_mps", *o.value(Speed)},
            {"closing_mps", r.closing ? QJsonValue(*r.closing) : QJsonValue(QJsonValue::Null)}};
        if (auto q = o.value(Quality)) target["quality"] = *q;
        results.append(target);
    }
    QJsonObject document{{"schema", "course-simulation-v1"}, {"confirmed", true},
        {"dataset", data.id}, {"name", data.name},
        {"source", data.source == Source::BuiltInSimulation ? "BuiltInSimulation" : "UserCsvImport"},
        {"clock", data.clock == Clock::VirtualMilliseconds ? "virtual_ms" : "unix_utc_ms"},
        {"timestamp_ms", data.snapshots.at(frame).timestampMs}, {"capacity", s.capacity},
        {"references_m_mps_mps", QJsonArray{s.range, s.speed, s.closing}},
        {"weights", QJsonArray{s.nearWeight, s.speedWeight, s.trendWeight}},
        {"targets", results}, {"events", QJsonArray::fromStringList(events)}};
    const auto bytes = csv ? csvBytes : QJsonDocument(document).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return file.errorString();
    if (canceled) return QStringLiteral("已取消");
    if (!file.commit()) return file.errorString();
    return {};
}
}

#include "course_plan.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QDateTime>
#include <algorithm>
#include <bitset>
#include <cmath>
#include <utility>

namespace radar::course {
using namespace observation;

bool acceptable(const Settings &s) {
    for (double v : {s.range, s.speed, s.closing})
        if (!std::isfinite(v) || v <= 0) return false;
    for (double w : {s.nearWeight, s.speedWeight, s.trendWeight})
        if (!std::isfinite(w) || w < 0 || w > 1) return false;
    return std::abs(s.nearWeight + s.speedWeight + s.trendWeight - 1) < 1e-9 &&
           s.capacity > 0 && s.capacity <= 65536 && s.groupCount >= 0 && s.groupCount <= 65536 &&
           s.windowMs > 0 && s.windowMs <= 600000 && s.cut1 > 0 && s.cut1 < s.cut2 &&
           s.cut2 < s.cut3 && s.cut3 <= 100 && s.spatialWeight >= 0 && s.spatialWeight <= 1 &&
           (!s.normalizeSingle || s.nearWeight + s.speedWeight > 0) &&
           (s.grouping == GroupMethod::RoundRobin || s.grouping == GroupMethod::Medoids) &&
           (s.scoring == ScoreMethod::Weighted || s.scoring == ScoreMethod::Rules || s.scoring == ScoreMethod::Topsis);
}

bool valid(const Plan &p, const EvaluationDataset &data, int frame) {
    if (!p.error.isEmpty() || !acceptable(p.settings) || frame < 0 || frame >= data.snapshots.size() ||
        p.groups < 2 || p.groups > 65537 || p.rows.isEmpty() || p.datasetId != data.id || p.frame != frame) return false;
    const int n = int(p.rows.size());
    const int groups = p.settings.groupCount ? p.settings.groupCount : (n + p.settings.capacity - 1) / p.settings.capacity;
    if (p.groups != groups + 1 || groups > n || qint64(groups) * p.settings.capacity < n) return false;
    const auto span = data.snapshots.at(frame);
    if (span.begin < 0 || span.end > data.observations.size() || p.rows.size() != span.end - span.begin)
        return false;
    std::bitset<65536> seen;
    QVector<int> counts(p.groups + 1);
    const Ranked *prior = nullptr;
    for (const auto &r : p.rows) {
        if (r.index < span.begin || r.index >= span.end || data.observations.at(r.index).trackId != r.id ||
            data.observations.at(r.index).timestampMs != span.timestampMs ||
            !std::isfinite(r.score()) || r.score() < 0 || r.score() > 100 ||
            (prior && (prior->score() < r.score() || (prior->score() == r.score() && prior->id >= r.id))) ||
            seen.test(r.id) || r.group < 1 || r.group > p.groups || ++counts[r.group] > p.settings.capacity)
            return false;
        prior = &r;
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

    p.datasetId = data.id;
    p.frame = frame;
    p.generatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    // Work backwards in the same clock domain. Center regression times on the current frame.
    struct History { int n = 0; double t = 0, tt = 0, d = 0, td = 0; };
    QVector<History> histories(65536);
    qint64 last = span.timestampMs;
    std::bitset<65536> seen;
    for (qsizetype i = span.begin; i > 0;) {
        if (canceled) return {};
        const auto &prior = data.observations.at(--i);
        const double age = double(span.timestampMs) - double(prior.timestampMs);
        if (age > s.windowMs) break;
        if (age <= 0 || prior.timestampMs > last) return p;
        if (last != prior.timestampMs) { seen.reset(); last = prior.timestampMs; }
        if (seen.test(prior.trackId)) return p;
        seen.set(prior.trackId);
        auto &h = histories[prior.trackId];
        if (!s.regression && h.n) continue;
        const auto old = prior.value(Distance);
        if (!old || !std::isfinite(*old) || *old < 0) return p;
        const double t = age / 1000.;
        ++h.n;
        h.t += t;
        h.tt += t * t;
        h.d += *old;
        h.td += t * *old;
    }
    p.rows.reserve(span.end - span.begin);
    for (qsizetype i = span.begin; i < span.end; ++i) {
        if (canceled) return {};
        const auto &row = data.observations.at(i);
        const auto distance = row.value(Distance), speed = row.value(Speed);
        if (row.timestampMs != span.timestampMs || !distance || !speed || !std::isfinite(*distance) ||
            !std::isfinite(*speed) || *distance < 0 || *speed < 0) return p;
        std::optional<double> rate;
        const auto &h = histories.at(row.trackId);
        if (h.n) {
            const double count = h.n + 1;
            rate = h.n == 1 ? (h.d - *distance) / h.t :
                (count * h.td - h.t * (h.d + *distance)) / (count * h.tt - h.t * h.t);
            if (!std::isfinite(*rate)) return p;
        }
        const double x = std::max(0., 1 - *distance / s.range);
        const double y = std::min(1., *speed / s.speed);
        const double z = std::clamp(rate.value_or(0) / s.closing, 0., 1.);
        const bool single = !rate && s.normalizeSingle;
        const double denom = single ? s.nearWeight + s.speedWeight : 1.;
        const double a = s.nearWeight / denom, b = s.speedWeight / denom, c = single ? 0. : s.trendWeight;
        Ranked r{row.trackId, i, 100 * a * x, 100 * b * y, 100 * c * z, rate, 0};
        r.samples = h.n + 1;
        r.weighted = std::clamp(r.nearPoints + r.speedPoints + r.trendPoints, 0., 100.);
        r.rules = 100. * ((x >= .5) + (y >= .5) + (z >= .5)) / (single ? 2 : 3);
        // TOPSIS with fixed ideal / anti-ideal endpoints on the normalized scales.
        const double positive = std::hypot(a * (1 - x), b * (1 - y), c * (1 - z));
        const double negative = std::hypot(a * x, b * y, c * z);
        r.topsis = 100. * (negative / (negative + positive));
        r.result = s.scoring == ScoreMethod::Rules ? r.rules :
                   s.scoring == ScoreMethod::Topsis ? r.topsis : r.weighted;
        r.level = 1 + (r.result >= s.cut1) + (r.result >= s.cut2) + (r.result >= s.cut3);
        p.rows.append(r);
    }
    std::sort(p.rows.begin(), p.rows.end(), [](const Ranked &a, const Ranked &b) {
        return a.score() == b.score() ? a.id < b.id : a.score() > b.score();
    });
    if (canceled) return {};
    p.error = cluster(p, data, canceled);
    if (canceled) return {};
    if (p.error.isEmpty() && !valid(p, data, frame)) p.error = QStringLiteral("批号重复或分组约束不满足。");
    if (!p.error.isEmpty()) p.rows.clear();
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
    if (data.inputFile.matches(path))
        return QStringLiteral("不能覆盖导入原件，请为导出结果另选文件名。");
    const auto &s = p.settings;
    const bool csv = path.endsWith(".csv", Qt::CaseInsensitive);
    QByteArray csvBytes;
    if (csv) csvBytes = "clock,timestamp_ms,rank,track_id,group,score,band,distance_points,speed_points,trend_points,closing_mps,quality,source_line,weighted,rules,topsis,samples,scoring,grouping\n";
    const QByteArray scoring = s.scoring == ScoreMethod::Weighted ? "weighted" : s.scoring == ScoreMethod::Rules ? "rules" : "topsis";
    const QByteArray grouping = s.grouping == GroupMethod::Medoids ? "medoids" : "round_robin";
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
            csvBytes += ',' + QByteArray::number(qint64(o.sourceLine)) + ',' + QByteArray::number(r.weighted, 'g', 17)
                + ',' + QByteArray::number(r.rules, 'g', 17) + ',' + QByteArray::number(r.topsis, 'g', 17)
                + ',' + QByteArray::number(r.samples) + ',' + scoring + ',' + grouping + '\n';
            continue;
        }
        QJsonObject target{{"rank", int(results.size()) + 1}, {"track_id", r.id}, {"group", r.group},
            {"score", r.score()}, {"band", r.band()}, {"distance_points", r.nearPoints}, {"speed_points", r.speedPoints},
            {"trend_points", r.trendPoints}, {"source_line", qint64(o.sourceLine)},
            {"distance_m", *o.value(Distance)}, {"speed_mps", *o.value(Speed)},
            {"closing_mps", r.closing ? QJsonValue(*r.closing) : QJsonValue(QJsonValue::Null)}};
        if (auto q = o.value(Quality)) target["quality"] = *q;
        if (auto lost = o.value(LostCount)) target["lost_count"] = *lost;
        if (auto point = o.value(PointType)) target["point_type"] = *point;
        target["weighted"] = r.weighted;
        target["rules"] = r.rules;
        target["topsis"] = r.topsis;
        target["samples"] = r.samples;
        results.append(target);
    }
    QJsonObject document{{"schema", "course-simulation-v2"}, {"confirmed", true},
        {"generated_utc", p.generatedUtc}, {"frame", frame + 1}, {"window_ms", s.windowMs},
        {"regression", s.regression}, {"normalize_single", s.normalizeSingle},
        {"cuts", QJsonArray{s.cut1, s.cut2, s.cut3}}, {"group_count", s.groupCount},
        {"spatial_weight", s.spatialWeight}, {"iterations", p.iterations},
        {"scoring", QString::fromLatin1(scoring)}, {"grouping", QString::fromLatin1(grouping)},
        {"dataset", data.id}, {"name", data.name},
        {"source", data.source == Source::BuiltInSimulation ? "BuiltInSimulation" : "UserCsvImport"},
        {"clock", data.clock == Clock::VirtualMilliseconds ? "virtual_ms" : "unix_utc_ms"},
        {"timestamp_ms", data.snapshots.at(frame).timestampMs}, {"capacity", s.capacity},
        {"references_m_mps_mps", QJsonArray{s.range, s.speed, s.closing}},
        {"weights", QJsonArray{s.nearWeight, s.speedWeight, s.trendWeight}},
        {"targets", results}, {"events", QJsonArray::fromStringList(events)}};
    if (!data.inputSha256.isEmpty()) {
        document["input_sha256"] = QString::fromLatin1(data.inputSha256);
        document["input_format"] = data.inputFormat;
    }
    const auto bytes = csv ? csvBytes : QJsonDocument(document).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return file.errorString();
    if (canceled) return QStringLiteral("已取消");
    if (!file.commit()) return file.errorString();
    return {};
}
}

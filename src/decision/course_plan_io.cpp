#include "course_plan.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <utility>

namespace radar::course {
using namespace observation;
namespace {

QJsonObject targetObject(const Ranked &r, const Observation &o, int rank) {
    QJsonObject target{{"rank", rank}, {"track_id", r.id}, {"group", r.group},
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
    return target;
}

// The parameter dialog uses two decimals. Refuse inputs it would silently
// clamp or round so that reopening and editing are reproducible.
std::optional<Settings> readSettings(const QJsonObject &doc) {
    const auto refs = doc["references_m_mps_mps"].toArray();
    const auto weights = doc["weights"].toArray();
    const auto cuts = doc["cuts"].toArray();
    if (refs.size() != 3 || weights.size() != 3 || cuts.size() != 3 ||
        !doc["regression"].isBool() || !doc["normalize_single"].isBool()) return {};
    Settings s;
    s.range = refs.at(0).toDouble(-1);
    s.speed = refs.at(1).toDouble(-1);
    s.closing = refs.at(2).toDouble(-1);
    s.nearWeight = weights.at(0).toDouble(-1);
    s.speedWeight = weights.at(1).toDouble(-1);
    s.trendWeight = weights.at(2).toDouble(-1);
    s.cut1 = cuts.at(0).toInt(-1);
    s.cut2 = cuts.at(1).toInt(-1);
    s.cut3 = cuts.at(2).toInt(-1);
    s.windowMs = doc["window_ms"].toInt(-1);
    s.regression = doc["regression"].toBool();
    s.normalizeSingle = doc["normalize_single"].toBool();
    s.capacity = doc["capacity"].toInt(-1);
    s.groupCount = doc["group_count"].toInt(-1);
    s.spatialWeight = doc["spatial_weight"].toDouble(-1);
    if (doc["scoring"] == "rules") s.scoring = ScoreMethod::Rules;
    else if (doc["scoring"] == "topsis") s.scoring = ScoreMethod::Topsis;
    else if (doc["scoring"] != "weighted") return {};
    if (doc["grouping"] == "medoids") s.grouping = GroupMethod::Medoids;
    else if (doc["grouping"] != "round_robin") return {};
    if (!acceptable(s)) return {};
    for (double v : {s.range, s.speed, s.closing})
        if (v < .01 || v > 1e6) return {};
    for (double v : {s.range, s.speed, s.closing, s.nearWeight, s.speedWeight, s.trendWeight, s.spatialWeight})
        if (std::round(v * 100.) / 100. != v) return {};
    return s;
}

bool consistent(const QJsonObject &saved, const QJsonObject &expected) {
    if (saved.size() != expected.size()) return false;
    for (auto it = expected.begin(); it != expected.end(); ++it) {
        const auto value = saved.value(it.key());
        if (value == it.value()) continue;
        if (!value.isDouble() || !it.value().isDouble()) return false;
        // IDs, counts, ranks and group numbers must match exactly. Permit
        // platform math-library rounding only for floating-point measurements.
        if (it.key() == "rank" || it.key() == "band" || it.key() == "track_id" ||
            it.key() == "group" || it.key() == "samples" || it.key() == "source_line" ||
            it.key() == "quality" || it.key() == "lost_count" || it.key() == "point_type") return false;
        const auto x = value.toDouble(), y = it.value().toDouble();
        if (std::abs(x - y) > 1e-10 * std::max(1., std::abs(y))) return false;
    }
    return true;
}
} // namespace

QString save(const QString &path, const EvaluationDataset &data, int frame, const Plan &p,
             const QStringList &events, const std::atomic_bool &canceled) {
    if (!valid(p, data, frame)) return QStringLiteral("分组约束检查失败");
    if (data.inputFile.matches(path))
        return QStringLiteral("不能覆盖导入原件，请为导出结果另选文件名。");
    if (!path.endsWith(".csv", Qt::CaseInsensitive) && !path.endsWith(".json", Qt::CaseInsensitive))
        return QStringLiteral("请使用 .csv 或 .json 文件名。");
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
        results.append(targetObject(r, o, index + 1));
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

Plan reopen(const QString &path, const EvaluationDataset &data, const std::atomic_bool &canceled) {
    const auto fail = [](const QString &message) {
        Plan p;
        p.error = message;
        return p;
    };
    if (canceled) return {};
    if (!path.endsWith(".json", Qt::CaseInsensitive) || !QFileInfo(path).isFile())
        return fail("请打开工作台导出的 JSON 方案。");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
    constexpr qint64 limit = radar::csv::kMaxBytes;
    const auto size = file.size();
    if (size <= 0 || size > limit) return fail("方案为空或超过 64 MiB。");
    const auto bytes = file.read(limit + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() != size)
        return fail("读取方案时文件发生变化或读取不完整。");
    if (canceled) return {};
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(bytes, &parseError).object();
    if (parseError.error != QJsonParseError::NoError)
        return fail(QStringLiteral("JSON 格式错误，字节偏移 %1。").arg(parseError.offset));
    if (doc["schema"] != "course-simulation-v2" || !doc["confirmed"].toBool())
        return fail("仅支持已确认的 course-simulation-v2 方案。");
    if (data.source == Source::UserCsvImport) {
        if (doc["source"] != "UserCsvImport" || doc["clock"] != "unix_utc_ms" ||
            data.clock != Clock::UnixUtcMilliseconds || data.inputSha256.size() != 64 ||
            doc["input_sha256"] != QString::fromLatin1(data.inputSha256) || doc["input_format"] != data.inputFormat)
            return fail("来源或文件指纹不符。请先载入原 CSV / TSV。缺少指纹的旧方案不能读回。");
    } else if (doc["source"] != "BuiltInSimulation" || doc["clock"] != "virtual_ms" ||
               data.clock != Clock::VirtualMilliseconds || data.id.isEmpty() || doc["dataset"] != data.id) {
        return fail("内置场景不匹配，请核对航线、种子和目标数，或先载入原文件。");
    }
    const int number = doc["frame"].toInt(-1);
    if (number < 1 || number > data.snapshots.size()) return fail("方案帧号超出当前数据范围。");
    const auto &span = data.snapshots.at(number - 1);
    const auto rows = doc["targets"].toArray();
    if (doc["timestamp_ms"] != QJsonValue(span.timestampMs) || rows.size() != span.end - span.begin)
        return fail("时刻或目标数与当前数据不符。");
    const auto settings = readSettings(doc);
    if (!settings) return fail("方案参数缺失、越界或精度不符合参数面板。");
    if (canceled) return {};
    auto draft = evaluate(data, number - 1, *settings, canceled);
    if (canceled) return {};
    if (!draft.error.isEmpty()) return fail(draft.error);
    if (draft.rows.size() != rows.size()) return fail("重新评估未得到完整快照。");
    for (int i = 0; i < rows.size(); ++i) {
        if (canceled) return {};
        const auto saved = rows.at(i).toObject();
        auto &target = draft.rows[i];
        target.group = saved["group"].toInt(-1);
        const auto expected = targetObject(target, data.observations.at(target.index), i + 1);
        if (!consistent(saved, expected))
            return fail(QStringLiteral("第 %1 名的批号、观测或分数与重新计算的结果不符。").arg(i + 1));
    }
    if (!valid(draft, data, number - 1)) return fail("方案组号越界或存在超容量的组。");
    return draft;
}

} // namespace radar::course

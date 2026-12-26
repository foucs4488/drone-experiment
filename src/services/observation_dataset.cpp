#include "services/observation_dataset.h"
#include "services/csv_reader.h"
#include "simulation/scenario.h"
#include "simulation/target_lifecycle.h"

#include <QFileInfo>
#include <QElapsedTimer>
#include <QUuid>
#include <cmath>
#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

namespace radar::observation {
namespace {

struct FieldSpec {
    const char *name;
    double minimum;
    double maximum;
    bool required = false;
    bool integer = false;
    bool exclusiveMaximum = false;
};

constexpr double Max = std::numeric_limits<double>::max();
constexpr std::array<FieldSpec, FieldCount> Fields{{
    {"distance_m", 0, Max, true},
    {"azimuth_deg", 0, 360, true, false, true},
    {"elevation_deg", -90, 90},
    {"speed_mps", 0, Max, true},
    {"longitude_deg", -180, 180},
    {"latitude_deg", -90, 90},
    {"altitude_m", -Max, Max},
    {"heading_deg", 0, 360, false, false, true},
    {"intensity_db", -Max, Max},
    {"target_type", 0, 5, false, true},
    {"target_size", 0, 3, false, true},
    {"point_type", 0, 1, false, true},
    {"track_type", 0, 2, false, true},
    {"lost_count", 0, 255, false, true},
    {"quality", 0, 100, false, true},
    {"raw_distance_m", 0, Max},
    {"raw_azimuth_deg", 0, 360, false, false, true},
    {"raw_elevation_deg", -90, 90}
}};

auto key(const Observation &row) { return std::tie(row.timestampMs, row.trackId); }

bool less(const Observation &left, const Observation &right) { return key(left) < key(right); }

void indexDataset(Dataset &dataset) {
    for (qsizetype row = 0; row < dataset.observations.size(); ++row) {
        const qint64 time = dataset.observations.at(row).timestampMs;
        if (dataset.snapshots.isEmpty() || dataset.snapshots.back().timestampMs != time) {
            dataset.snapshots.append({time, row, row + 1});
        } else {
            dataset.snapshots.back().end = row + 1;
        }
    }
}

QString validateRow(const QStringList &cells, const std::array<int, FieldCount + 2> &mapping,
                    Observation &row) {
    bool ok = false;
    row.timestampMs = cells.at(mapping[0]).toLongLong(&ok);
    if (!ok || row.timestampMs < csv::kEarliestUtcMs || row.timestampMs > csv::kLatestUtcMs)
        return QStringLiteral("timestamp_ms 须为 UTC 年份 0001–9999 内的 Unix 整数毫秒");
    const auto id = cells.at(mapping[1]).toUInt(&ok);
    if (!ok || id > 65535 || cells.at(mapping[1]).trimmed().startsWith(u'-'))
        return QStringLiteral("track_id 须为 0–65535 的整数");
    row.trackId = quint16(id);
    for (int field = 0; field < FieldCount; ++field) {
        const auto &spec = Fields[field];
        const int column = mapping[field + 2];
        const auto text = column < 0 ? QString{} : cells.at(column).trimmed();
        const auto name = QLatin1String(spec.name);
        if (text.isEmpty()) {
            if (spec.required) return QStringLiteral("%1 为必需值").arg(name);
            continue;
        }
        const double value = spec.integer ? double(text.toLongLong(&ok)) : text.toDouble(&ok);
        if (!ok || !std::isfinite(value))
            return spec.integer ? QStringLiteral("%1 须为整数").arg(name)
                                : QStringLiteral("%1 须为有限数值").arg(name);
        if (value < spec.minimum || value > spec.maximum ||
            (spec.exclusiveMaximum && value == spec.maximum))
            return QStringLiteral("%1 超出允许范围").arg(name);
        row.set(Field(field), value);
    }
    if (row.value(Longitude).has_value() != row.value(Latitude).has_value())
        return QStringLiteral("longitude_deg 与 latitude_deg 须同时提供或同时留空");
    return {};
}

void reject(Validation &result, qsizetype line, const QString &reason) {
    ++result.rejected;
    if (result.issues.size() < csv::kMaxIssues) result.issues.append({line, reason});
}

} // namespace

QStringList header() {
    QStringList columns{QStringLiteral("timestamp_ms"), QStringLiteral("track_id")};
    for (const auto &field : Fields) columns.append(QLatin1String(field.name));
    return columns;
}

QStringList requiredColumns() {
    QStringList columns{QStringLiteral("timestamp_ms"), QStringLiteral("track_id")};
    for (const auto &field : Fields) {
        if (field.required) columns.append(QLatin1String(field.name));
    }
    return columns;
}

std::shared_ptr<const Dataset> builtInDataset(int kind, int seed, int count, const std::atomic_bool *canceled) {
    if (kind < 0 || kind > 2 || seed < 0 || count < 1 || count > 1000) return {};
    constexpr drone::ScenarioKind kinds[] = {drone::ScenarioKind::Crossing, drone::ScenarioKind::StraightLine,
                                             drone::ScenarioKind::InOutRange};
    const QStringList names{"交叉航线", "直线航线", "进出范围"};
    auto dataset = std::make_shared<Dataset>();
    dataset->id = kind == 0 && seed == 42 && count == 8 ? QStringLiteral("crossing-42-v1")
        : QStringLiteral("scenario-%1-%2-%3-v1").arg(kind).arg(seed).arg(count);
    dataset->name = QStringLiteral("%1 · 种子 %2 · 生成 %3 个").arg(names.at(kind)).arg(seed).arg(count);
    drone::ScenarioConfig config;
    config.kind = kinds[kind];
    config.seed = seed;
    config.targetCount = count;
    config.durationSeconds = 30;
    config.detectionRangeM = 5000;
    config.samplePeriodSeconds = 0.5;
    const auto scenario = drone::makeScenario(config);
    drone::LifecycleConfig lifecycleConfig;
    lifecycleConfig.detectionRangeM = config.detectionRangeM;
    lifecycleConfig.seed = config.seed;
    drone::TargetLifecycle lifecycle(lifecycleConfig);
    std::bitset<65536> tracks;
    for (int tick = 0; tick <= 60; ++tick) {
        if (canceled && *canceled) return {};
        const qint64 timeMs = tick * 500;
        for (const auto &track : lifecycle.update(scenario.targets, scenario.radar, timeMs / 1000.0).tracks) {
            Observation row;
            row.timestampMs = timeMs;
            row.trackId = track.trackId;
            row.set(Distance, track.distance);
            row.set(Azimuth, track.azimuth);
            row.set(Elevation, track.elevation);
            row.set(Speed, track.speed);
            row.set(Longitude, track.longitude);
            row.set(Latitude, track.latitude);
            row.set(Altitude, track.altitude);
            row.set(Heading, track.heading);
            row.set(Intensity, track.intensity);
            row.set(TargetType, static_cast<int>(track.targetType));
            row.set(TargetSize, static_cast<int>(track.targetSize));
            row.set(PointType, static_cast<int>(track.trackPointType));
            row.set(TrackType, static_cast<int>(track.trackType));
            row.set(LostCount, track.lostCount);
            row.set(Quality, track.quality);
            row.set(RawDistance, track.rawDistance);
            row.set(RawAzimuth, track.rawAzimuth);
            row.set(RawElevation, track.rawElevation);
            tracks.set(row.trackId);
            dataset->observations.append(row);
        }
    }
    std::sort(dataset->observations.begin(), dataset->observations.end(), less);
    dataset->uniqueTracks = qsizetype(tracks.count());
    indexDataset(*dataset);
    if (dataset->snapshots.isEmpty()) return {};
    return dataset;
}

Validation validateCsv(const QString &path, csv::ImportControl *control) {
    Validation result;
    const QFileInfo file(path);
    result.fileName = file.fileName();
    if (!file.isFile()) {
        result.error = QStringLiteral("请选择可读取的普通 CSV 或 TSV 文件");
        return result;
    }
    csv::CsvReader reader(path, control, true);
    result.fileBytes = reader.fileBytes;
    if (reader.validEncoding) result.encoding = reader.hasBom ? QStringLiteral("UTF-8 BOM") : QStringLiteral("UTF-8");
    if (!reader.next(result.header)) {
        result.error = reader.error.isEmpty() ? QStringLiteral("文件为空，缺少表头") : reader.error;
        return result;
    }
    const qsizetype headerLine = reader.rowLine;
    const auto canonical = header();
    std::array<int, FieldCount + 2> mapping;
    mapping.fill(-1);
    for (int column = 0; column < result.header.size(); ++column) {
        const auto &name = result.header.at(column);
        const auto index = canonical.indexOf(name);
        if (index < 0 || mapping[index] >= 0) {
            result.error = QStringLiteral("第 %1 行表头 · %2列 %3").arg(headerLine)
                .arg(index < 0 ? QStringLiteral("未知") : QStringLiteral("重复"), name.left(100));
            return result;
        }
        mapping[index] = column;
    }
    for (const auto &required : requiredColumns()) {
        if (mapping[canonical.indexOf(required)] < 0) {
            result.error = QStringLiteral("第 %1 行表头缺少必需列 %2").arg(headerLine).arg(required);
            return result;
        }
    }
    auto dataset = std::make_shared<Dataset>();
    dataset->source = Source::UserCsvImport;
    dataset->clock = Clock::UnixUtcMilliseconds;
    dataset->name = result.fileName;
    dataset->inputFormat = file.suffix().compare("tsv", Qt::CaseInsensitive) == 0 ? "TSV" : "CSV";
    dataset->inputSha256 = reader.sha256;
    dataset->inputFile = csv::SourceFile::fromPath(path);
    QStringList cells;
    std::bitset<65536> tracks;
    while (reader.next(cells)) {
        if (++result.total > csv::kMaxRows) {
            reject(result, reader.rowLine, QStringLiteral("记录数超过 500,000 条"));
            result.error = QStringLiteral("记录数超过 500,000 条");
            return result;
        }
        if (result.preview.size() < 10) {
            auto preview = cells;
            for (auto &cell : preview) {
                if (cell.size() > 160) cell = cell.left(160) + u'…';
            }
            result.preview.append(std::move(preview));
            result.previewLines.append(reader.rowLine);
        }
        if (cells.size() != result.header.size()) {
            reject(result, reader.rowLine, QStringLiteral("记录的列数与表头不同"));
            continue;
        }
        Observation row;
        row.sourceLine = reader.rowLine;
        const auto problem = validateRow(cells, mapping, row);
        if (!problem.isEmpty()) {
            reject(result, reader.rowLine, problem);
            continue;
        }
        tracks.set(row.trackId);
        if (!dataset->observations.empty() && less(row, dataset->observations.back()))
            result.reordered = true;
        dataset->observations.append(row);
        ++result.passed;
    }
    if (!reader.error.isEmpty()) {
        if (!control || !control->canceled) {
            ++result.total;
            reject(result, reader.rowLine, reader.error);
        }
        result.error = reader.error;
        return result;
    }
    if (control) control->progress = 85;
    if (result.reordered) {
        QElapsedTimer elapsed;
        elapsed.start();
        std::stable_sort(dataset->observations.begin(), dataset->observations.end(), less);
        result.sortUs = elapsed.nsecsElapsed() / 1000;
    }
    for (qsizetype i = 1; i < dataset->observations.size(); ++i) {
        if ((i % 4096 == 0) && reader.canceled()) {
            result.error = reader.error;
            return result;
        }
        const auto &row = dataset->observations.at(i);
        const auto &previous = dataset->observations.at(i - 1);
        if (key(previous) == key(row)) {
            --result.passed;
            reject(result, row.sourceLine,
                QStringLiteral("timestamp_ms 和 track_id 重复，前一处在第 %1 行").arg(previous.sourceLine));
        }
    }
    if (reader.canceled()) {
        result.error = reader.error;
        return result;
    }
    result.uniqueTracks = qsizetype(tracks.count());
    if (!dataset->observations.isEmpty()) {
        result.firstMs = dataset->observations.first().timestampMs;
        result.lastMs = dataset->observations.last().timestampMs;
    }
    if (result.rejected || result.passed == 0) {
        result.error = result.rejected ? QStringLiteral("文件有拒收记录，整批无法载入")
                                       : QStringLiteral("文件不包含有效记录");
    } else {
        dataset->id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        dataset->uniqueTracks = result.uniqueTracks;
        indexDataset(*dataset);
        for (const auto &snapshot : std::as_const(dataset->snapshots))
            result.largestSnapshot = std::max(result.largestSnapshot, snapshot.end - snapshot.begin);
        if (reader.canceled()) {
            result.error = reader.error;
            return result;
        }
        result.candidate = std::move(dataset);
    }
    if (control) control->progress = 100;
    return result;
}

} // namespace radar::observation

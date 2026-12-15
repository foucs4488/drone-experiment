#include "services/history_csv.h"

#include "simulation/coordinates.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QUuid>
#include <new>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <algorithm>
#include <cmath>

namespace radar::history {
namespace {

constexpr qint64 kEarliestMs = -62135596800000LL; // 0001-01-01 UTC
constexpr qint64 kLatestMs = 253402300799999LL; // 9999-12-31 UTC
constexpr qint64 kMaxElapsedMs = kLatestMs - kEarliestMs;
constexpr qsizetype kMaxColumns = 128;

class CsvReader {
public:
    explicit CsvReader(const QString &path, ImportControl *control) : control_(control) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("无法打开文件。%1").arg(file.errorString());
            return;
        }
        if (file.size() > kMaxHistoryBytes) {
            error = QStringLiteral("CSV 超过 64 MiB。");
            return;
        }
        QByteArray bytes;
        while (!file.atEnd() && bytes.size() <= kMaxHistoryBytes && !canceled()) {
            const auto chunk = file.read(256 * 1024);
            if (chunk.isEmpty()) break;
            bytes += chunk;
            if (control_) control_->progress = int(15 * bytes.size() / std::max<qint64>(1, file.size()));
        }
        if (canceled()) return;
        if (file.error() != QFileDevice::NoError || bytes.size() > kMaxHistoryBytes) {
            error = QStringLiteral("无法完整读取 CSV，或文件超过 64 MiB。");
            return;
        }
        QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        text_ = decoder(bytes);
        if (decoder.hasError() || text_.contains(QChar::Null)) {
            error = QStringLiteral("需要有效的 UTF-8 文本 CSV。");
        }
    }

    bool next(QStringList &fields) {
        fields.clear();
        while (error.isEmpty() && cursor_ < text_.size() && !canceled()) {
            if (control_) control_->progress = 15 + int(65 * cursor_ / text_.size());
            const QChar first = text_.at(cursor_);
            if (first == u'\r' || first == u'\n') {
                newline();
                continue;
            }
            rowLine = line_;
            return readRow(fields);
        }
        return false;
    }

    bool canceled() {
        if (!control_ || !control_->canceled) return false;
        error = QStringLiteral("已取消导入。");
        return true;
    }

    QString error;
    qsizetype rowLine = 1;

private:
    void newline() {
        if (text_.at(cursor_++) == u'\r' && cursor_ < text_.size() &&
            text_.at(cursor_) == u'\n') {
            ++cursor_;
        }
        ++line_;
    }

    bool badRow() {
        error = QStringLiteral("第 %1 行 CSV 格式错误，检查引号、逗号或列数上限。").arg(rowLine);
        return false;
    }

    bool readRow(QStringList &fields) {
        for (;;) {
            if (fields.size() == kMaxColumns) {
                return badRow();
            }
            QString field;
            if (cursor_ < text_.size() && text_.at(cursor_) == u'"') {
                ++cursor_;
                bool closed = false;
                while (cursor_ < text_.size()) {
                    if (field.size() >= 65536) return badRow();
                    const QChar ch = text_.at(cursor_);
                    if (ch == u'"') {
                        ++cursor_;
                        if (cursor_ == text_.size() || text_.at(cursor_) != u'"') {
                            closed = true;
                            break;
                        }
                        field += u'"';
                        ++cursor_;
                    } else if (ch == u'\r' || ch == u'\n') {
                        field += u'\n';
                        newline();
                    } else {
                        field += ch;
                        ++cursor_;
                    }
                }
                if (!closed) {
                    return badRow();
                }
            } else {
                const qsizetype start = cursor_;
                while (cursor_ < text_.size()) {
                    const QChar ch = text_.at(cursor_);
                    if (ch == u',' || ch == u'\r' || ch == u'\n') {
                        break;
                    }
                    if (ch == u'"') {
                        return badRow();
                    }
                    ++cursor_;
                }
                if (cursor_ - start > 65536) return badRow();
                field = text_.mid(start, cursor_ - start);
            }
            fields.append(std::move(field));
            if (cursor_ == text_.size()) {
                return true;
            }
            const QChar delimiter = text_.at(cursor_);
            if (delimiter == u'\r' || delimiter == u'\n') {
                newline();
                return true;
            }
            if (delimiter != u',') {
                return badRow();
            }
            ++cursor_;
        }
    }

    ImportControl *control_;
    QString text_;
    qsizetype cursor_ = 0;
    qsizetype line_ = 1;
};

bool validMapping(const Mapping &mapping, qsizetype columnCount) {
    if (mapping.origin && (mapping.coordinates == Coordinates::Polar ||
        !std::isfinite(mapping.origin->x()) || !std::isfinite(mapping.origin->y()) ||
        (mapping.coordinates == Coordinates::Geographic &&
         (std::abs(mapping.origin->x()) > 180 || std::abs(mapping.origin->y()) > 90)) ||
        (mapping.coordinates == Coordinates::Local &&
         (std::abs(mapping.origin->x()) > 1e9 || std::abs(mapping.origin->y()) > 1e9)))) return false;
    QSet<int> selected;
    for (int field = 0; field < ColumnCount; ++field) {
        const int column = mapping.columns[field];
        if (field >= Altitude && column == -1 && !(mapping.ngsim && field == Location)) {
            continue;
        }
        if (column < 0 || column >= columnCount || selected.contains(column)) {
            return false;
        }
        selected.insert(column);
    }
    return true;
}

std::optional<qint64> timeValue(const QString &value, TimeFormat format) {
    if (format == TimeFormat::Iso8601) {
        static const QRegularExpression pattern(QStringLiteral(
            R"(^\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}:\d{2}(?:\.\d{1,3})?(?:Z|[+-]\d{2}:\d{2})$)"));
        if (!pattern.match(value).hasMatch()) {
            return std::nullopt;
        }
        const auto parsed = QDateTime::fromString(value, Qt::ISODateWithMs);
        if (parsed.isValid()) {
            const auto ms = parsed.toMSecsSinceEpoch();
            if (ms >= kEarliestMs && ms <= kLatestMs) {
                return ms;
            }
        }
        return std::nullopt;
    }
    bool ok = false;
    const qint64 stamp = value.toLongLong(&ok);
    if (!ok) {
        return std::nullopt;
    }
    if (format == TimeFormat::UnixSeconds) {
        if (stamp >= kEarliestMs / 1000 && stamp <= kLatestMs / 1000) {
            return stamp * 1000;
        }
    } else if (format == TimeFormat::ElapsedMilliseconds) {
        if (stamp >= 0 && stamp <= kMaxElapsedMs) {
            return stamp;
        }
    } else if (stamp >= kEarliestMs && stamp <= kLatestMs) {
        return stamp;
    }
    return std::nullopt;
}

std::optional<double> number(const QString &value) {
    bool ok = false;
    const double result = value.toDouble(&ok);
    if (ok && std::isfinite(result)) {
        return result;
    }
    return std::nullopt;
}

QString validate(const QStringList &fields, const Mapping &mapping, Record &row) {
    const auto field = [&](Column column) {
        const int index = mapping.columns[column];
        return index < 0 ? QString() : fields.at(index).trimmed();
    };
    const auto stamp = timeValue(field(Time), mapping.time);
    if (!stamp) {
        return QStringLiteral("时间不符合所选格式或超出范围。");
    }
    row.timeMs = *stamp;
    row.id = field(Id);
    if (row.id.isEmpty() || row.id.size() > 256 ||
        std::any_of(row.id.cbegin(), row.id.cend(), [](QChar ch) {
            return ch.category() == QChar::Other_Control;
        })) {
        return QStringLiteral("编号为空、含控制字符或超过 256 字符。");
    }
    const auto first = number(field(Latitude));
    const auto second = number(field(Longitude));
    if (!first || !second || std::abs(*first) > 1e9 || std::abs(*second) > 1e9)
        return QStringLiteral("位置缺失、非有限或超出支持范围。");
    row.rawFirst = *first;
    row.rawSecond = *second;
    if (mapping.coordinates == Coordinates::Geographic) {
        if (std::abs(*first) > 90 || std::abs(*second) > 180)
            return QStringLiteral("经纬度超出十进制度范围。");
        row.latitudeDeg = *first;
        row.longitudeDeg = *second;
    } else if (mapping.coordinates == Coordinates::Polar) {
        if (*first < 0 || *second < 0 || *second > 360)
            return QStringLiteral("斜距必须非负，方位角须在 [0°, 360°]。");
        if (!field(Elevation).isEmpty()) {
            row.rawElevationDeg = number(field(Elevation));
            if (!row.rawElevationDeg || std::abs(*row.rawElevationDeg) > 90)
                return QStringLiteral("俯仰角须在 [-90°, 90°]。");
        }
    }
    if (!field(Heading).isEmpty()) {
        row.headingDeg = number(field(Heading));
        if (!row.headingDeg || *row.headingDeg < 0 || *row.headingDeg > 360)
            return QStringLiteral("航向角须在 [0°, 360°]。");
    }
    row.location = field(Location);
    row.category = field(Category);
    if (mapping.ngsim && (row.location.isEmpty() || row.location.size() > 80 || row.location.contains(u'/') ||
                         !std::all_of(row.id.cbegin(), row.id.cend(), [](QChar c) { return c.isDigit(); })))
        return QStringLiteral("NGSIM 需要有效路段和数字车辆编号。");
    if (mapping.ngsim) row.id = row.location + u'/' + row.id;
    const auto altitude = field(Altitude);
    if (!altitude.isEmpty()) {
        const auto value = number(altitude);
        const double factor = mapping.altitude == AltitudeUnit::Feet ? 0.3048 : 1.0;
        if (!value || std::abs(*value * factor) > 1e8) {
            return QStringLiteral("高度必须是有限数值。");
        }
        row.altitudeM = *value * factor;
    }
    const auto speed = field(Speed);
    if (!speed.isEmpty()) {
        const auto value = number(speed);
        const double factors[] = {1.0, 1.0 / 3.6, 1852.0 / 3600.0, 0.3048};
        if (!value || *value < 0 || *value > 1e8) {
            return QStringLiteral("速度必须是有限的非负数值。");
        }
        row.speedMps = *value * factors[static_cast<int>(mapping.speed)];
    }
    return {};
}

void reject(ImportResult &result, qsizetype line, const QString &reason) {
    ++result.rejected;
    if (result.issues.size() < kMaxImportIssues) {
        result.issues.append({line, reason});
    }
}
} // namespace

CsvPreview previewCsv(const QString &path, ImportControl *control) try {
    CsvReader reader(path, control);
    CsvPreview preview;
    if (reader.next(preview.header)) {
        QStringList row;
        while (preview.rows.size() < 20 && reader.next(row)) {
            for (auto &cell : row) {
                cell = cell.size() > 160 ? cell.left(159) + u'…' : cell;
            }
            preview.rows.append(std::move(row));
        }
    }
    preview.error = reader.error;
    if (preview.error.isEmpty() && preview.header.size() < 4) {
        preview.error = QStringLiteral("表头至少应有时间、编号和两列位置。");
    }
    return preview;
} catch (const std::bad_alloc &) {
    CsvPreview preview;
    preview.error = QStringLiteral("内存不足，无法预览该文件。");
    return preview;
}

Mapping suggestMapping(const QStringList &header) {
    const std::array<QStringList, ColumnCount> names{{
        {QStringLiteral("time_ms"), QStringLiteral("elapsed_ms"), QStringLiteral("timestamp"), QStringLiteral("global_time")},
        {QStringLiteral("id"), QStringLiteral("track_id"), QStringLiteral("vehicle_id")},
        {QStringLiteral("latitude_deg"), QStringLiteral("latitude"), QStringLiteral("lat"), QStringLiteral("x"), QStringLiteral("x_m"), QStringLiteral("local_x"), QStringLiteral("slant_range"), QStringLiteral("slant_range_m")},
        {QStringLiteral("longitude_deg"), QStringLiteral("longitude"), QStringLiteral("lon"), QStringLiteral("y"), QStringLiteral("y_m"), QStringLiteral("local_y"), QStringLiteral("azimuth"), QStringLiteral("azimuth_deg")},
        {QStringLiteral("altitude_m"), QStringLiteral("altitude_ft"), QStringLiteral("altitude")},
        {QStringLiteral("speed_mps"), QStringLiteral("speed_kmh"), QStringLiteral("speed_knots"),
         QStringLiteral("speed"), QStringLiteral("v_vel"), QStringLiteral("speed_fps")},
        {QStringLiteral("elevation"), QStringLiteral("elevation_deg")},
        {QStringLiteral("heading"), QStringLiteral("heading_deg")},
        {QStringLiteral("location")},
        {QStringLiteral("v_class"), QStringLiteral("category")}
    }};
    Mapping result;
    for (int field = 0; field < ColumnCount; ++field) {
        for (qsizetype i = 0; i < header.size(); ++i) {
            if (names[field].contains(header.at(i).trimmed().toLower())) {
                result.columns[field] = static_cast<int>(i);
                break;
            }
        }
    }
    const auto name = [&](Column column) {
        const int i = result.columns[column];
        return i < 0 ? QString() : header.at(i).trimmed().toLower();
    };
    if (name(Latitude).startsWith(QStringLiteral("slant_range"))) {
        result.coordinates = Coordinates::Polar;
    } else if (name(Latitude) == QStringLiteral("x") || name(Latitude) == QStringLiteral("x_m") ||
               name(Latitude) == QStringLiteral("local_x")) {
        result.coordinates = Coordinates::Local;
    }
    result.ngsim = name(Id) == QStringLiteral("vehicle_id") && name(Time) == QStringLiteral("global_time") &&
                   name(Latitude) == QStringLiteral("local_x") && name(Longitude) == QStringLiteral("local_y") &&
                   name(Location) == QStringLiteral("location");
    if (result.ngsim) result.distance = AltitudeUnit::Feet;
    if (name(Time) == QStringLiteral("elapsed_ms")) {
        result.time = TimeFormat::ElapsedMilliseconds;
    }
    if (name(Time) == QStringLiteral("timestamp")) {
        result.time = TimeFormat::Iso8601;
    }
    if (name(Altitude) == QStringLiteral("altitude_ft")) {
        result.altitude = AltitudeUnit::Feet;
    }
    if (name(Speed) == QStringLiteral("speed_kmh")) {
        result.speed = SpeedUnit::KilometersPerHour;
    } else if (name(Speed) == QStringLiteral("speed_knots")) {
        result.speed = SpeedUnit::Knots;
    }
    if (name(Speed) == QStringLiteral("v_vel") || name(Speed) == QStringLiteral("speed_fps"))
        result.speed = SpeedUnit::FeetPerSecond;
    return result;
}

ImportResult importCsv(const QString &path, const QStringList &expectedHeader, const Mapping &mapping, ImportControl *control) try {
    QElapsedTimer phase;
    phase.start();
    CsvReader reader(path, control);
    ImportResult result;
    result.time = mapping.time;
    result.mapping = mapping;
    result.datasetId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    result.name = QFileInfo(path).fileName();
    QStringList fields;
    if (!reader.next(fields) || fields != expectedHeader || !validMapping(mapping, fields.size())) {
        result.error = reader.error.isEmpty()
            ? QStringLiteral("表头已改变，或必填列未映射、列重复。请检查预览和字段映射。")
            : reader.error;
        return result;
    }
    qint64 latest = kEarliestMs;
    while (reader.next(fields)) {
        if (++result.total > kMaxHistoryRows) {
            result.error = QStringLiteral("CSV 超过 500,000 条记录。");
            result.rows.clear();
            return result;
        }
        Record row;
        row.sourceLine = reader.rowLine;
        const auto issue = fields.size() == expectedHeader.size() ? validate(fields, mapping, row)
            : QStringLiteral("列数与表头不一致。");
        if (!issue.isEmpty()) {
            reject(result, row.sourceLine, issue);
            continue;
        }
        result.reordered += row.timeMs < latest;
        latest = std::max(latest, row.timeMs);
        result.rows.append(std::move(row));
    }
    if (!reader.error.isEmpty()) {
        result.error = reader.error;
        result.rows.clear();
        return result;
    }
    result.parseMs = phase.restart();
    if (control) control->progress = 81;
    std::sort(result.rows.begin(), result.rows.end(), [](const Record &a, const Record &b) {
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        if (a.id != b.id) return a.id < b.id;
        return a.sourceLine < b.sourceLine;
    });
    struct TrackKey { QString key; qint64 last; int segment; };
    QHash<QString, TrackKey> identifiers;
    QSet<QString> trackKeys;
    QPointF minimum(1e12, 1e12);
    QPointF maximum(-1e12, -1e12);
    auto end = result.rows.begin();
    for (auto row = result.rows.begin(); row != result.rows.end(); ++row) {
        if (reader.canceled()) break;
        auto known = identifiers.find(row->id);
        if (known != identifiers.end() && known->last == row->timeMs) {
            ++result.duplicates;
            reject(result, row->sourceLine, QStringLiteral("相同时间和编号重复，保留文件中首条有效记录。"));
            continue;
        }
        result.missingAltitude += !row->altitudeM.has_value();
        result.missingSpeed += !row->speedMps.has_value();
        const QString rawKey = row->id;
        if (known == identifiers.end()) {
            known = identifiers.insert(rawKey, {mapping.ngsim ? rawKey + QStringLiteral("/1") : rawKey,
                                                row->timeMs, 1});
        } else if (mapping.ngsim && row->timeMs - known->last > 1000) {
            known->key = rawKey + u'/' + QString::number(++known->segment);
        }
        known->last = row->timeMs;
        row->id = known->key;
        trackKeys.insert(row->id);
        result.assumedElevation += mapping.coordinates == Coordinates::Polar && !row->rawElevationDeg;
        minimum.setX(std::min(minimum.x(), row->rawFirst));
        minimum.setY(std::min(minimum.y(), row->rawSecond));
        maximum.setX(std::max(maximum.x(), row->rawFirst));
        maximum.setY(std::max(maximum.y(), row->rawSecond));
        if (end != row) {
            *end = std::move(*row);
        }
        ++end;
    }
    result.rows.erase(end, result.rows.end());
    if (result.rows.isEmpty()) {
        result.error = reader.canceled() ? reader.error : QStringLiteral("没有可导入记录。");
        return result;
    }
    result.trajectories = trackKeys.size();
    const auto &first = result.rows.first();
    if (mapping.coordinates == Coordinates::Geographic) {
        result.origin = mapping.origin.value_or(QPointF(first.longitudeDeg, first.latitudeDeg));
    } else if (mapping.coordinates == Coordinates::Local) {
        result.origin = mapping.origin.value_or((minimum + maximum) * 0.5);
    }
    const double factor = mapping.distance == AltitudeUnit::Feet ? 0.3048 : 1.0;
    if (control) control->progress = 90;
    for (auto &row : result.rows) {
        if (reader.canceled()) break;
        if (mapping.coordinates == Coordinates::Local) {
            row.horizontal = (QPointF(row.rawFirst, row.rawSecond) - result.origin) * factor;
        } else if (mapping.coordinates == Coordinates::Geographic) {
            // Project both endpoints on the ellipsoid. Altitude remains a separate
            // observation and must not move a stationary track in the XY plane.
            const auto p = drone::geodeticToEnu({result.origin.y(), result.origin.x(), 0},
                                                {row.latitudeDeg, row.longitudeDeg, 0});
            row.horizontal = {p.eastM, p.northM};
        } else {
            const double elev = row.rawElevationDeg.value_or(0);
            // Keep exact zeros on the cardinal axes without rounding nearby bearings.
            const auto az = drone::normalizeAzimuthDeg(row.rawSecond);
            const auto p = drone::polarToEnu({row.rawFirst * factor, az, elev});
            row.horizontal = std::abs(elev) == 90 ? QPointF()
                : QPointF(az == 0 || az == 180 ? 0 : p.eastM,
                          az == 90 || az == 270 ? 0 : p.northM);
        }
    }
    if (reader.canceled()) {
        result.rows.clear();
        result.error = reader.error;
        return result;
    }
    std::sort(result.issues.begin(), result.issues.end(),
              [](const ImportIssue &a, const ImportIssue &b) { return a.line < b.line; });
    result.normalizeMs = phase.elapsed();
    if (control) control->progress = 94;
    return result;
} catch (const std::bad_alloc &) {
    ImportResult result;
    result.error = QStringLiteral("内存不足，请缩小 CSV 后重试。");
    return result;
}

} // namespace radar::history

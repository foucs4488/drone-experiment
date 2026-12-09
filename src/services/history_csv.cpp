#include "services/history_csv.h"

#include <QDateTime>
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
    explicit CsvReader(const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("无法打开文件。%1").arg(file.errorString());
            return;
        }
        if (file.size() > kMaxHistoryBytes) {
            error = QStringLiteral("CSV 超过 64 MiB。");
            return;
        }
        const QByteArray bytes = file.read(kMaxHistoryBytes + 1);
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
        while (error.isEmpty() && cursor_ < text_.size()) {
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

    QString text_;
    qsizetype cursor_ = 0;
    qsizetype line_ = 1;
};

bool validMapping(const Mapping &mapping, qsizetype columnCount) {
    QSet<int> selected;
    for (int field = 0; field < ColumnCount; ++field) {
        const int column = mapping.columns[field];
        if (field >= Altitude && column == -1) {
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
    const auto latitude = number(field(Latitude));
    const auto longitude = number(field(Longitude));
    if (!latitude || !longitude || std::abs(*latitude) > 90 || std::abs(*longitude) > 180) {
        return QStringLiteral("经纬度缺失或超出十进制度范围。");
    }
    row.latitudeDeg = *latitude;
    row.longitudeDeg = *longitude;
    const auto altitude = field(Altitude);
    if (!altitude.isEmpty()) {
        const auto value = number(altitude);
        const double factor = mapping.altitude == AltitudeUnit::Feet ? 0.3048 : 1.0;
        if (!value || !std::isfinite(*value * factor)) {
            return QStringLiteral("高度必须是有限数值。");
        }
        row.altitudeM = *value * factor;
    }
    const auto speed = field(Speed);
    if (!speed.isEmpty()) {
        const auto value = number(speed);
        const double factors[] = {1.0, 1.0 / 3.6, 1852.0 / 3600.0};
        if (!value || *value < 0) {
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

CsvPreview previewCsv(const QString &path) {
    CsvReader reader(path);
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
        preview.error = QStringLiteral("表头至少应有时间、编号、纬度、经度四列。");
    }
    return preview;
}

Mapping suggestMapping(const QStringList &header) {
    const std::array<QStringList, ColumnCount> names{{
        {QStringLiteral("time_ms"), QStringLiteral("elapsed_ms"), QStringLiteral("timestamp")},
        {QStringLiteral("id"), QStringLiteral("track_id")},
        {QStringLiteral("latitude_deg"), QStringLiteral("latitude"), QStringLiteral("lat")},
        {QStringLiteral("longitude_deg"), QStringLiteral("longitude"), QStringLiteral("lon")},
        {QStringLiteral("altitude_m"), QStringLiteral("altitude_ft"), QStringLiteral("altitude")},
        {QStringLiteral("speed_mps"), QStringLiteral("speed_kmh"), QStringLiteral("speed_knots"),
         QStringLiteral("speed")}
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
    return result;
}

ImportResult importCsv(const QString &path, const QStringList &expectedHeader, const Mapping &mapping) {
    CsvReader reader(path);
    ImportResult result;
    result.time = mapping.time;
    QStringList fields;
    if (!reader.next(fields) || fields != expectedHeader || !validMapping(mapping, fields.size())) {
        result.error = reader.error.isEmpty()
            ? QStringLiteral("表头已改变，或必填列未映射、列重复。请检查预览和字段映射。")
            : reader.error;
        return result;
    }
    qsizetype dataRows = 0;
    qint64 latest = kEarliestMs;
    while (reader.next(fields)) {
        if (++dataRows > kMaxHistoryRows) {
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
    std::sort(result.rows.begin(), result.rows.end(), [](const Record &a, const Record &b) {
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        if (a.id != b.id) return a.id < b.id;
        return a.sourceLine < b.sourceLine;
    });
    QHash<QString, QString> identifiers;
    auto end = result.rows.begin();
    for (auto row = result.rows.begin(); row != result.rows.end(); ++row) {
        if (end != result.rows.begin() && (end - 1)->timeMs == row->timeMs && (end - 1)->id == row->id) {
            ++result.duplicates;
            reject(result, row->sourceLine, QStringLiteral("相同时间和编号重复，保留文件中首条有效记录。"));
            continue;
        }
        result.missingAltitude += !row->altitudeM.has_value();
        result.missingSpeed += !row->speedMps.has_value();
        // 多次采样共享编号的字符缓冲区。
        const auto known = identifiers.constFind(row->id);
        if (known == identifiers.cend()) {
            identifiers.insert(row->id, row->id);
        } else {
            row->id = *known;
        }
        if (end != row) {
            *end = std::move(*row);
        }
        ++end;
    }
    result.rows.erase(end, result.rows.end());
    std::sort(result.issues.begin(), result.issues.end(),
              [](const ImportIssue &a, const ImportIssue &b) { return a.line < b.line; });
    return result;
}

} // namespace radar::history

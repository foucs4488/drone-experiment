#pragma once

#include "models/history_record.h"
#include <QStringList>
#include <QVector>
#include <array>

namespace radar::history {

enum Column { Time, Id, Latitude, Longitude, Altitude, Speed, ColumnCount };
enum class AltitudeUnit { Meters, Feet };
enum class SpeedUnit { MetersPerSecond, KilometersPerHour, Knots };

constexpr qsizetype kMaxHistoryRows = 500000;
constexpr qint64 kMaxHistoryBytes = 64 * 1024 * 1024;
constexpr qsizetype kMaxImportIssues = 50;

struct Mapping {
    std::array<int, ColumnCount> columns{{-1, -1, -1, -1, -1, -1}};
    TimeFormat time = TimeFormat::UnixMilliseconds;
    AltitudeUnit altitude = AltitudeUnit::Meters;
    SpeedUnit speed = SpeedUnit::MetersPerSecond;
};

struct CsvPreview {
    QStringList header;
    QVector<QStringList> rows;
    QString error;
};

struct ImportIssue {
    qsizetype line;
    QString message;
};

struct ImportResult {
    QVector<Record> rows;
    QVector<ImportIssue> issues;
    QString error; // 一旦非空，文件级校验失败，不能应用。
    TimeFormat time = TimeFormat::UnixMilliseconds;
    qsizetype rejected = 0;
    qsizetype duplicates = 0;
    qsizetype missingAltitude = 0;
    qsizetype missingSpeed = 0;
    qsizetype reordered = 0; // 时间比此前有效行的最大时间更早的行数。
};

CsvPreview previewCsv(const QString &path);
Mapping suggestMapping(const QStringList &header);
ImportResult importCsv(const QString &path, const QStringList &expectedHeader, const Mapping &mapping);

} // namespace radar::history

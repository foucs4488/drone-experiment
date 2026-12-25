#pragma once
#include "services/source_file.h"

#include "models/history_record.h"
#include "services/csv_import_control.h"
#include <QStringList>
#include <QVector>
#include <array>
#include <memory>

namespace radar::history {

enum Column { Time, Id, Latitude, Longitude, Altitude, Speed, Elevation, Heading, Location, Category, ColumnCount };
enum class AltitudeUnit { Meters, Feet };
enum class SpeedUnit { MetersPerSecond, KilometersPerHour, Knots, FeetPerSecond };

constexpr qsizetype kMaxHistoryRows = csv::kMaxRows;
constexpr qint64 kMaxHistoryBytes = csv::kMaxBytes;
constexpr qsizetype kMaxImportIssues = csv::kMaxIssues;

struct Mapping {
    std::array<int, ColumnCount> columns{{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
    Coordinates coordinates = Coordinates::Geographic;
    AltitudeUnit distance = AltitudeUnit::Meters;
    std::optional<QPointF> origin; // local X/Y in input units or longitude/latitude
    bool ngsim = false;
    TimeFormat time = TimeFormat::UnixMilliseconds;
    AltitudeUnit altitude = AltitudeUnit::Meters;
    SpeedUnit speed = SpeedUnit::MetersPerSecond;
};

using ImportControl = csv::ImportControl;

struct CsvPreview {
    QStringList header;
    QVector<QStringList> rows;
    QVector<qsizetype> lines;
    QString error;
    QByteArray sha256;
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
    Mapping mapping;
    QString datasetId;
    QString name;
    csv::SourceFile inputFile;
    QPointF origin;
    qsizetype total = 0;
    qsizetype trajectories = 0;
    qsizetype assumedElevation = 0;
    qsizetype rejected = 0;
    qint64 parseMs = 0;
    qint64 normalizeMs = 0;
    qsizetype duplicates = 0;
    qsizetype missingAltitude = 0;
    qsizetype missingSpeed = 0;
    qsizetype reordered = 0; // 时间比此前有效行的最大时间更早的行数。
};

CsvPreview previewCsv(const QString &path, ImportControl *control = nullptr);
Mapping suggestMapping(const QStringList &header);
ImportResult importCsv(const QString &path, const QStringList &expectedHeader, const Mapping &mapping,
                       ImportControl *control = nullptr, const QByteArray &previewSha256 = {});

} // namespace radar::history

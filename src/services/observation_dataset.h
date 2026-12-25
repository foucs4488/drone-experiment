#pragma once

#include "services/csv_import_control.h"
#include "services/source_file.h"
#include <QStringList>
#include <QVector>
#include <array>
#include <bitset>
#include <memory>
#include <optional>

namespace radar::observation {

enum class Source { BuiltInSimulation, UserCsvImport, UserCsv = UserCsvImport };
enum class Clock { VirtualMilliseconds, UnixUtcMilliseconds };

enum Field { Distance, Azimuth, Elevation, Speed, Longitude, Latitude, Altitude, Heading,
             Intensity, TargetType, TargetSize, PointType, TrackType, LostCount, Quality,
             RawDistance, RawAzimuth, RawElevation, FieldCount };

struct Observation {
    qint64 timestampMs = 0;
    quint16 trackId = 0;
    qsizetype sourceLine = 0;

    std::optional<double> value(Field field) const {
        if (present_.test(field)) return values_[field];
        return std::nullopt;
    }
    void set(Field field, double value) {
        values_[field] = value;
        present_.set(field);
    }
private:
    std::array<double, FieldCount> values_{};
    std::bitset<FieldCount> present_;
};

struct Snapshot {
    qint64 timestampMs;
    qsizetype begin;
    qsizetype end;
};

struct EvaluationDataset {
    QString id;
    QString name;
    csv::SourceFile inputFile;
    QByteArray inputSha256; // Hash the exact bytes decoded during this validation.
    QString inputFormat;
    Source source = Source::BuiltInSimulation;
    Clock clock = Clock::VirtualMilliseconds;
    QVector<Observation> observations;
    QVector<Snapshot> snapshots; // Contiguous rows at each exact timestamp, sorted by batch number.
    qsizetype uniqueTracks = 0;
};

using Dataset = EvaluationDataset;

struct Issue {
    qsizetype line;
    QString reason;
};

struct Validation {
    std::shared_ptr<const Dataset> candidate; // Published by the caller only after confirmation.
    QString fileName;
    QString encoding;
    qint64 fileBytes = 0;
    QStringList header;
    QVector<QStringList> preview;
    QVector<qsizetype> previewLines; // Physical start line of each row, counting the header and blank lines.
    QVector<Issue> issues;
    QString error;
    qsizetype total = 0;
    qsizetype passed = 0;
    qsizetype rejected = 0;
    qsizetype uniqueTracks = 0;
    qint64 sortUs = 0;
    bool reordered = false;
    qsizetype largestSnapshot = 0;
    std::optional<qint64> firstMs;
    std::optional<qint64> lastMs;
};

QStringList header();
QStringList requiredColumns();
std::shared_ptr<const Dataset> builtInDataset(int kind = 0, int seed = 42, int count = 8,
                                             const std::atomic_bool *canceled = nullptr);
Validation validateCsv(const QString &path, csv::ImportControl *control = nullptr);

} // namespace radar::observation

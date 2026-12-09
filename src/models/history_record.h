#pragma once

#include <QString>
#include <optional>

namespace radar::history {

enum class TimeFormat { UnixMilliseconds, UnixSeconds, Iso8601, ElapsedMilliseconds };

struct Record {
    qint64 timeMs = 0;
    QString id;
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    std::optional<double> altitudeM;
    std::optional<double> speedMps;
    qsizetype sourceLine = 0;
};

} // namespace radar::history

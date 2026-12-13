#pragma once

#include <QString>
#include <QPointF>
#include <optional>

namespace radar::history {

enum class TimeFormat { UnixMilliseconds, UnixSeconds, Iso8601, ElapsedMilliseconds };

enum class Coordinates { Geographic, Local, Polar };

struct Record {
    qint64 timeMs = 0;
    QString id;
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    std::optional<double> altitudeM;
    std::optional<double> speedMps;
    qsizetype sourceLine = 0;
    double rawFirst = 0.0; // latitude, local X or slant range in input units
    double rawSecond = 0.0; // longitude, local Y or azimuth
    std::optional<double> rawElevationDeg;
    std::optional<double> headingDeg;
    QString location;
    QString category;
    QPointF horizontal; // display X / Y in meters, positive Y up
};

} // namespace radar::history

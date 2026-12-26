#include "services/history_reporting.h"
#include "services/history_csv.h"
#include "services/history_simulation_export.h"

#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

namespace {
bool write(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
}

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main() {
    using namespace radar::history;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto tabPath = dir.filePath("trajectory.tsv");
    CHECK(write(tabPath, "elapsed_ms\tid\tx\ty\n0\tA,1\t4\t8\n500\tA,1\t8\t9\n"));
    const auto tabHeader = previewCsv(tabPath).header;
    const auto tab = importCsv(tabPath, tabHeader, suggestMapping(tabHeader));
    CHECK(tab.error.isEmpty() && tab.rows.size() == 2 && tab.rows.first().id == "A,1");
    // The decision template can also be inspected as polar history, even when
    // optional absolute coordinates coexist or appear in another column order.
    const auto polarPath = dir.filePath("course.TSV");
    CHECK(write(polarPath, "timestamp_ms\ttrack_id\tdistance_m\tazimuth_deg\tspeed_mps\n"
                          "1735689600000\t1001\t850\t90\t12\n"));
    const auto polarHeader = previewCsv(polarPath).header;
    const auto polarMap = suggestMapping(polarHeader);
    CHECK(polarMap.coordinates == Coordinates::Polar && polarMap.time == TimeFormat::UnixMilliseconds);
    const auto polar = importCsv(polarPath, polarHeader, polarMap);
    CHECK(polar.error.isEmpty() && polar.rejected == 0 && polar.rows.size() == 1);
    CHECK(polar.rows.first().timeMs == 1735689600000LL && polar.rows.first().id == "1001");
    CHECK(std::abs(polar.rows.first().horizontal.x() - 850) < 1e-8 && polar.assumedElevation == 1);
    const auto mixed = suggestMapping({"longitude_deg","timestamp_ms","latitude_deg","track_id",
                                       "azimuth_deg","speed_mps","distance_m","target_type"});
    CHECK(mixed.coordinates == Coordinates::Polar && mixed.columns[Latitude] == 6 &&
          mixed.columns[Longitude] == 4 && mixed.columns[Category] == 7);
    // Auto-mapping must not silently pair a bearing with a latitude or local X.
    const auto partial = suggestMapping({"time_ms","id","latitude","azimuth_deg"});
    CHECK(partial.columns[Latitude] == -1 || partial.columns[Longitude] == -1);
    const auto localPair = suggestMapping({"elapsed_ms","id","latitude","x_m","azimuth_deg","y_m"});
    CHECK(localPair.coordinates == Coordinates::Local && localPair.columns[Latitude] == 3 &&
          localPair.columns[Longitude] == 5);
    const auto geoPair = suggestMapping({"elapsed_ms","id","longitude","x","latitude"});
    CHECK(geoPair.coordinates == Coordinates::Geographic && geoPair.columns[Latitude] == 4 &&
          geoPair.columns[Longitude] == 2);
    const auto path = dir.filePath("history.csv");
    CHECK(write(path, "\xef\xbb\xbf" "timestamp,id,latitude,longitude,altitude_ft,speed_knots,note\r\n"
        "2020-01-01T02:00:01+02:00,\"A, \"\"one\"\"\",1,2,1000,36,\"two\r\nlines\"\r\n"
        "2020-01-01T00:00:00Z,B,-90,180,,0,\r\n"
        "2020-01-01T00:00:01Z,\"A, \"\"one\"\"\",3,4,0,0,duplicate\r\n"
        "2020-01-01T00:00:02,NA,0,0,,,missing zone\r\n"
        "2020-01-01T00:00:03Z,C,91,0,,,bad latitude\r\n"
        "2020-01-01T00:00:04Z,D,0,0,inf,,bad altitude\r\n"
        "2020-01-01T00:00:05Z,E,0,0,,nan,bad speed\r\n"
        "2020-01-01T00:00:06Z,F,0,0,,,-\r\n"
        "2020-01-01T00:00:07Z,G,0,0\n"));
    const auto preview = previewCsv(path);
    CHECK(preview.error.isEmpty() && preview.header.first() == "timestamp" && preview.rows.size() == 9);
    CHECK(preview.lines.size() == 9 && preview.lines.at(0) == 2 && preview.lines.at(1) == 4);
    CHECK(preview.rows.first().at(6) == "two\nlines");
    const auto mapping = suggestMapping(preview.header);
    const auto imported = importCsv(path, preview.header, mapping);
    for (bool stats : {false, true}) {
        CHECK(exportReport(dir.filePath("./history.csv"), imported, {}, stats).contains("原件"));
        CHECK(previewCsv(path).header == preview.header);
    }
    CHECK(imported.error.isEmpty() && imported.rows.size() == 3 && imported.rejected == 6);
    CHECK(imported.duplicates == 1 && imported.missingAltitude == 2 && imported.missingSpeed == 1);
    CHECK(imported.reordered == 1 && imported.issues.size() == 6 && imported.issues.first().line == 5);
    CHECK(imported.rows.first().id == "B" && imported.rows.first().sourceLine == 4);
    const auto &quoted = imported.rows.at(1);
    CHECK(quoted.id == "A, \"one\"" && quoted.timeMs == 1577836801000LL && quoted.longitudeDeg == 2);
    CHECK(quoted.altitudeM && std::abs(*quoted.altitudeM - 304.8) < 1e-8);
    CHECK(quoted.speedMps && std::abs(*quoted.speedMps - 18.52) < 1e-8);

    auto repeated = mapping;
    repeated.columns[Id] = repeated.columns[Time];
    CHECK(!importCsv(path, preview.header, repeated).error.isEmpty());
    CHECK(!importCsv(path, {"changed"}, mapping).error.isEmpty());
    CHECK(write(path, "foo,bar,y,x,s\n-1,ID,0,0,36\n253402300800,ID,4,8,1\n"));
    Mapping custom;
    custom.columns[Time] = 0;
    custom.columns[Id] = 1;
    custom.columns[Latitude] = 2;
    custom.columns[Longitude] = 3;
    custom.columns[Speed] = 4;
    custom.time = TimeFormat::UnixSeconds;
    custom.speed = SpeedUnit::KilometersPerHour;
    const auto seconds = importCsv(path, previewCsv(path).header, custom);
    CHECK(seconds.rows.size() == 1 && seconds.rejected == 1 && seconds.rows.first().timeMs == -1000);
    CHECK(seconds.rows.first().speedMps == 10.0);
    CHECK(write(path, "time_ms,id,lat,lon\n0,A,0,0\n1,\"open,7,8\n"));
    CHECK(!previewCsv(path).error.isEmpty());
    CHECK(write(path, QByteArray("x,\xff,y,z\n")));
    CHECK(!previewCsv(path).error.isEmpty());

    drone::ScenarioConfig scenario;
    scenario.targetCount = 3;
    scenario.seed = 42;
    scenario.durationSeconds = 5;
    const auto generated = exportSimulationCsv(path, scenario);
    CHECK(generated.error.isEmpty() && generated.rows == 18);
    std::atomic_bool canceled{true};
    CHECK(!exportSimulationCsv(path, scenario, &canceled).error.isEmpty());
    CHECK(!exportSimulationCsv(dir.filePath("bad.xlsx"), scenario).error.isEmpty());
    const auto simulationHeader = previewCsv(path).header;
    const auto simulation = importCsv(path, simulationHeader, suggestMapping(simulationHeader));
    CHECK(simulation.error.isEmpty() && simulation.rejected == 0 && simulation.rows.size() == 18);
    CHECK(simulation.time == TimeFormat::ElapsedMilliseconds && simulation.rows.last().timeMs == 5000);
    const auto second = dir.filePath("repeat.csv");
    CHECK(exportSimulationCsv(second, scenario).error.isEmpty());
    QFile firstFile(path), secondFile(second);
    CHECK(firstFile.open(QIODevice::ReadOnly) && secondFile.open(QIODevice::ReadOnly));
    CHECK(firstFile.readAll() == secondFile.readAll());
    scenario.targetCount = 1000;
    scenario.durationSeconds = 900;
    CHECK(!exportSimulationCsv(dir.filePath("large.csv"), scenario).error.isEmpty());
    CHECK(!QFile::exists(dir.filePath("large.csv")));
    scenario.targetCount = 3;
    CHECK(!exportSimulationCsv(dir.filePath("missing/subdir.csv"), scenario).error.isEmpty());
    std::cout << "CSV parsing, validation, units and deterministic export round-trip passed\n";
    return 0;
}

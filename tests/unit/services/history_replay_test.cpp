#include "services/history_replay.h"
#include "services/history_reporting.h"

#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main() {
    using namespace radar::history;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto path = dir.filePath("local.csv");
    const auto write = [&](const QByteArray &data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    };
    CHECK(write("location,Local_Y,Vehicle_ID,Global_Time,Local_X,v_Vel\n"
                "north,100,42,3000,10,20\n"
                "south,120,42,1000,10,20\n"
                "north,100,42,1000,20,20\n"
                "north,101,42,1100,30,20\n"
                "north,101,42,1100,99,20\n"));
    const auto preview = previewCsv(path);
    auto mapping = suggestMapping(preview.header);
    CHECK(mapping.ngsim && mapping.coordinates == Coordinates::Local && mapping.distance == AltitudeUnit::Feet);
    mapping.origin = QPointF(10, 100);
    const auto result = importCsv(path, preview.header, mapping);
    CHECK(result.error.isEmpty() && result.total == 5 && result.trajectories == 3 && result.duplicates == 1);
    CHECK(result.rows.size() == 4 && result.rows[0].id == "north/42/1");
    CHECK(result.rows[1].id == "south/42/1" && result.rows[3].id == "north/42/2");
    CHECK(result.rows[2].rawFirst == 30 && result.rows[2].sourceLine == 5);
    CHECK(std::abs(result.rows[2].horizontal.x() - 6.096) < 1e-8);
    CHECK(std::abs(*result.rows[2].speedMps - 6.096) < 1e-8);
    CHECK(result.rows[2].rawSecond == 101 && result.reordered == 4);

    ReplayIndex index;
    index.build(result.rows);
    CHECK(index.frame(result.rows, 999).indices.isEmpty());
    CHECK(index.frame(result.rows, 1100).indices.size() == 2);
    CHECK(index.frame(result.rows, 1100, "north/42/1").indices == QVector<qsizetype>{2});
    CHECK(index.frame(result.rows, 3101, "north/42/1").indices.isEmpty());
    CHECK(index.tail(result.rows, 3) == QVector<qsizetype>{3});

    CHECK(write("elapsed_ms,id,slant_range,azimuth,elevation\n0,A,1000,270,90\n"
                "100,A,1000,90,-90\n200,A,100,90,\n300,A,-1,90,0\n400,A,10,90,91\n"));
    auto header = previewCsv(path).header;
    const auto polar = importCsv(path, header, suggestMapping(header));
    CHECK(polar.error.isEmpty() && polar.rejected == 2 && polar.assumedElevation == 1);
    CHECK(polar.rows[0].horizontal.isNull() && polar.rows[1].horizontal.isNull());
    CHECK(std::abs(polar.rows[2].horizontal.x() - 100) < 1e-8 && !polar.rows[2].rawElevationDeg);
    CHECK(write("elapsed_ms,id,latitude,longitude\n0,A,0,179.999\n100,A,0,-179.999\n"));
    header = previewCsv(path).header;
    const auto geo = importCsv(path, header, suggestMapping(header));
    CHECK(geo.rows.size() == 2 && geo.origin.x() == 179.999 && geo.rows.first().horizontal.isNull());
    CHECK(geo.rows.last().horizontal.x() > 220 && geo.rows.last().horizontal.x() < 225);
    ImportControl control;
    control.canceled = true;
    CHECK(!importCsv(path, header, suggestMapping(header), &control).error.isEmpty());

    CHECK(write("elapsed_ms,id,x,y\n0,=2+2,5,0\n100,=2+2,10,0\n0,other,0,0\n"));
    header = previewCsv(path).header;
    const auto report = importCsv(path, header, suggestMapping(header));
    CHECK(report.error.isEmpty());
    const auto output = dir.filePath("export.csv");
    CHECK(exportReport(output, report, {}, false).isEmpty());
    QFile values(output);
    CHECK(values.open(QIODevice::ReadOnly));
    CHECK(values.readAll().contains("\"'=2+2\""));
    values.close();
    CHECK(exportReport(output, report, "=2+2", false, nullptr, {}, std::make_pair(100LL, 100LL)).isEmpty());
    CHECK(!exportReport(output, report, {}, true, &control).isEmpty());
    CHECK(values.open(QIODevice::ReadOnly));
    const auto filtered = values.readAll();
    CHECK(filtered.contains("\n100,\"'=2+2\"") && !filtered.contains("other") && filtered.count('\n') == 2);
    values.close();
    for (const bool stats : {false, true}) {
        CHECK(!exportReport(output, report, "missing-id", stats).isEmpty());
        CHECK(values.open(QIODevice::ReadOnly) && values.readAll() == filtered);
        values.close();
    }
    CHECK(exportReport(output, report, "=2+2", true).isEmpty());
    CHECK(values.open(QIODevice::ReadOnly));
    const auto csv = values.readAll();
    CHECK(csv.contains("\"'=2+2\",2,100,5,100,0,,") && !csv.contains("other"));

    ReplayClock clock;
    clock.reset(6000);
    clock.advance(25, 0.5);
    clock.advance(25, 0.5);
    CHECK(clock.offset() == 25);
    clock.seekSlider(kTimelineSteps / 2);
    CHECK(clock.offset() == 3000);
    clock.advance(2000, 2);
    CHECK(clock.offset() == clock.duration());
    clock.seek(-100);
    CHECK(clock.offset() == 0);
    clock.reset(0);
    CHECK(clock.slider() == 0);

    TrajectoryFilter filter;
    CHECK(filter.update(0, {0, 0}).status == EstimateStatus::Initialized);
    CHECK(filter.update(100, {1, 0}).status == EstimateStatus::Updated);
    CHECK(filter.update(500, {5, 0}).velocity.x() > 1);
    CHECK(filter.update(900, {1000, 0}).status == EstimateStatus::InnovationReset);
    CHECK(filter.update(899, {6, 0}).status == EstimateStatus::TimeReset);
    CHECK(filter.update(5000, {7, 0}).status == EstimateStatus::GapReset);
    std::cout << "PASS coordinates, NGSIM segmentation, gaps, timeline and filter states\n";
    return 0;
}

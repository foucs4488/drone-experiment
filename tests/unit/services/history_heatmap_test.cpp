#include "services/history_heatmap.h"
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <iostream>
#include <limits>

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)
using namespace radar::history;

int main() {
    QVector<Record> rows;
    auto add = [&](qint64 time, const QString &id, const QString &category, QPointF p) {
        Record row;
        row.id = id;
        row.timeMs = time;
        row.category = category;
        row.horizontal = p;
        rows.append(row);
    };
    add(100, "a", "1", {-10, 10});
    add(200, "a", "1", {-9, 9});
    add(200, "b", "1", {10, -10});
    add(300, "b", "2", {0, 0});
    add(400, "a", "2", {11, 0});
    add(500, "a", "1", {std::numeric_limits<double>::quiet_NaN(), 0});
    HistoryHeatmap grid;
    grid.reset(10, 4, 100, {}, {});
    CHECK(!grid.advance(rows, 99));
    CHECK(grid.advance(rows, 200));
    CHECK(grid.total() == 3 && grid.peak() == 2 && grid.cellM() == 5);
    CHECK(grid.count(0, 0) == 2 && grid.count(3, 3) == 1);
    CHECK(!grid.advance(rows, 200));
    CHECK(grid.advance(rows, 500) && grid.total() == 4 && grid.count(2, 2) == 1);
    CHECK(grid.advance(rows, 200) && grid.peak() == 2 && grid.total() == 3);
    CHECK(grid.advance(rows, 199) && grid.total() == 1 && grid.peak() == 1);
    CHECK(grid.advance(rows, 99) && grid.total() == 0 && grid.peak() == 0);
    CHECK(grid.advance(rows, 200) && grid.total() == 3);
    grid.reset(10, 32, 200, "a", "1");
    CHECK(grid.advance(rows, 300) && grid.total() == 1);
    grid.reset(10, 32, 200, "b", "1");
    CHECK(!grid.advance(rows, 199));
    CHECK(grid.advance(rows, 300) && grid.total() == 1);
    grid.reset(10, 32, 200, "a", "2");
    CHECK(!grid.advance(rows, 300));

    // The two valid spellings of north must not split a peak at X = 0.
    QTemporaryFile csv;
    CHECK(csv.open());
    csv.write("elapsed_ms,track_id,slant_range_m,azimuth_deg,elevation_deg\n"
              "0,A,100,0,0\n1000,A,100,360,0\n");
    csv.close();
    const auto header = previewCsv(csv.fileName()).header;
    const auto data = importCsv(csv.fileName(), header, suggestMapping(header));
    CHECK(data.rows.size() == 2 && data.rows.last().rawSecond == 360);
    ReplayIndex index;
    index.build(data.rows);
    for (int n : {32, 64, 128}) {
        grid.reset(index.heatmapRangeM(), n, 0, {}, {});
        CHECK(grid.advance(data.rows, 1000) && grid.total() == 2 && grid.peak() == 2);
        CHECK(grid.advance(data.rows, 0) && grid.total() == 1 && grid.peak() == 1);
        grid.reset(index.heatmapRangeM(), n, 0, {}, {});
        CHECK(grid.advance(data.rows, 1000, &index) && grid.peak() == 2);
    }
    // A change of altitude alone must never spread a stationary horizontal track.
    for (const QByteArray location : {QByteArray("36.1,120.4"), QByteArray("31.2,121.5")}) {
        QTemporaryFile geo;
        CHECK(geo.open());
        geo.write("elapsed_ms,track_id,latitude,longitude,altitude_m\n");
        int t = 0;
        for (int h : {0, 10, 30, 60, 90}) {
            geo.write(QByteArray::number(t) + ",A," + location + "," + QByteArray::number(h) + "\n");
            t += 1000;
        }
        geo.close();
        const auto fields = previewCsv(geo.fileName()).header;
        auto mapping = suggestMapping(fields);
        for (bool custom : {false, true}) {
            if (custom) mapping.origin = QPointF(120, 35);
            const auto track = importCsv(geo.fileName(), fields, mapping);
            CHECK(track.rows.size() == 5 && track.rows.last().altitudeM == 90);
            index.build(track.rows);
            for (int n : {32, 64, 128}) {
                grid.reset(index.heatmapRangeM(), n, 0, {}, {});
                CHECK(grid.advance(track.rows, 4000) && grid.peak() == 5);
                CHECK(grid.advance(track.rows, 1000) && grid.peak() == 2);
                grid.reset(index.heatmapRangeM(), n, 0, {}, {});
                CHECK(grid.advance(track.rows, 4000, &index) && grid.peak() == 5);
            }
            for (const auto &r : track.rows) CHECK(r.horizontal == track.rows.first().horizontal);
        }
    }
    for (int angle : {0, 90, 180, 270, 360}) {
        QTemporaryFile polar;
        CHECK(polar.open());
        polar.write("elapsed_ms,track_id,slant_range_m,azimuth_deg,elevation_deg\n");
        int t = 0;
        for (const auto *distance : {"95.17", "95.20", "100"}) {
            polar.write(QByteArray::number(t) + ",A," + distance + "," + QByteArray::number(angle) + ",0\n");
            t += 1000;
        }
        polar.close();
        const auto track = importCsv(polar.fileName(), header, suggestMapping(header));
        CHECK(track.rows.size() == 3 && track.rows.first().rawSecond == angle);
        index.build(track.rows);
        for (int n : {32, 64, 128}) {
            grid.reset(index.heatmapRangeM(), n, 0, {}, {});
            CHECK(grid.advance(track.rows, 2000) && grid.total() == 3 && grid.peak() == 2);
        }
        for (const auto &r : track.rows) CHECK((angle % 180 ? r.horizontal.y() : r.horizontal.x()) == 0);
    }
    rows.clear();
    add(0, "a", "1", {-1e-15, 0});
    add(1, "a", "1", {0, 0});
    add(2, "a", "1", {-1e-8, 0});
    grid.reset(1, 64, 0, {}, {});
    CHECK(grid.advance(rows, 2) && grid.count(32, 32) == 2 && grid.count(31, 32) == 1);
    rows.clear();
    grid.reset(10, 128, 0, {}, {});
    CHECK(!grid.advance(rows, 0));
    rows.reserve(kMaxHistoryRows);
    for (qsizetype i = 0; i < kMaxHistoryRows; ++i) add(i, "a", "1", {0, 0});
    QElapsedTimer elapsed;
    elapsed.start();
    CHECK(grid.advance(rows, kMaxHistoryRows) && grid.total() == kMaxHistoryRows);
    CHECK(grid.peak() == kMaxHistoryRows);
    std::cout << "500000 rows heatmap ms: " << elapsed.elapsed() << "\n";
    CHECK(grid.advance(rows, 0) && grid.total() == 1);
    CHECK(grid.advance(rows, kMaxHistoryRows) && grid.total() == kMaxHistoryRows);
    return 0;
}

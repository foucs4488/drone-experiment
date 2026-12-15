#include "services/history_heatmap.h"
#include <QElapsedTimer>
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

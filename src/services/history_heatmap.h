#pragma once

#include "services/history_replay.h"

namespace radar::history {

// Rows must be sorted by time. Reset when the dataset, projection or filters change.
class HistoryHeatmap {
public:
    void reset(double rangeM, int side, qint64 startMs, QString id, QString category);
    // Inclusive end. A null index uses the original horizontal measurements.
    bool advance(const QVector<Record> &rows, qint64 endMs, const ReplayIndex *estimates = nullptr);
    int side() const { return side_; }
    double cellM() const { return rangeM_ * 2 / side_; }
    int count(int x, int y) const { return counts_.at(y * side_ + x); }
    int total() const { return total_; }
    int peak() const { return peak_; }
private:
    int bin(QPointF point) const;
    double rangeM_ = 1;
    int side_ = 1;
    qint64 startMs_ = 0;
    QString id_, category_;
    QVector<int> counts_{0};
    qsizetype cursor_ = 0;
    int total_ = 0;
    int peak_ = 0;
};

} // namespace radar::history

#pragma once

#include "services/history_csv.h"
#include "services/trajectory_filter.h"
#include <QHash>
#include <limits>

namespace radar::history {

constexpr qint64 kActiveHistoryMs = 2000;
constexpr qsizetype kVisibleTracks = 256;
constexpr qsizetype kFrameSearchLimit = 12000;
constexpr int kTimelineSteps = 100000;

struct ReplayFrame {
    QVector<qsizetype> indices;
    bool truncated = false;
};

class ReplayIndex {
public:
    void build(const QVector<Record> &rows, ImportControl *control = nullptr);
    ReplayFrame frame(const QVector<Record> &rows, qint64 timeMs, const QString &id = {},
                      const QString &category = {}, qint64 sinceMs = std::numeric_limits<qint64>::min()) const;
    QVector<qsizetype> tail(const QVector<Record> &rows, qsizetype selected) const;
    const Estimate &estimate(qsizetype index) const { return estimates_.at(index); }
    double maxRangeM() const { return rangeM_; }
    double heatmapRangeM() const { return heatRangeM_ > 0 ? heatRangeM_ : 1.0; }
private:
    QHash<QString, QVector<qsizetype>> tracks_;
    QVector<Estimate> estimates_;
    double rangeM_ = 10.0;
    double heatRangeM_ = 0.0;
};

class ReplayClock {
public:
    void reset(qint64 duration);
    void seek(qint64 offset);
    void advance(double elapsedMs, double speed);
    qint64 offset() const { return qint64(offset_); }
    qint64 duration() const { return duration_; }
    int slider() const;
    void seekSlider(int value);
private:
    qint64 duration_ = 0;
    double offset_ = 0;
};

} // namespace radar::history

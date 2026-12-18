#include "history_heatmap.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace radar::history {

void HistoryHeatmap::reset(double rangeM, int side, qint64 startMs, QString id, QString category) {
    rangeM_ = rangeM;
    side_ = std::clamp(side, 1, 256);
    startMs_ = startMs;
    id_ = std::move(id);
    category_ = std::move(category);
    counts_.fill(0, side_ * side_);
    cursor_ = total_ = peak_ = 0;
}

int HistoryHeatmap::bin(QPointF point) const {
    if (!(rangeM_ > 0) || !std::isfinite(rangeM_) ||
        !(std::abs(point.x()) <= rangeM_ && std::abs(point.y()) <= rangeM_)) return -1;
    // Include the outer boundary. Screen rows run downwards, local Y runs upwards.
    const auto cell = [this](double v) {
        const double scaled = (v / rangeM_ + 1.0) * 0.5 * side_;
        const double edge = std::round(scaled);
        // Only absorb floating-point noise from normalization at a cell edge.
        const double tolerance = 8 * std::numeric_limits<double>::epsilon() * side_;
        return std::min(side_ - 1, int(std::abs(scaled - edge) <= tolerance ? edge : scaled));
    };
    return cell(-point.y()) * side_ + cell(point.x());
}

bool HistoryHeatmap::advance(const QVector<Record> &rows, qint64 endMs, const ReplayIndex *estimates) {
    const auto begin = std::lower_bound(rows.cbegin(), rows.cend(), startMs_,
        [](const Record &r, qint64 t) { return r.timeMs < t; });
    const auto end = std::upper_bound(begin, rows.cend(), endMs,
        [](qint64 t, const Record &r) { return t < r.timeMs; }) - rows.cbegin();
    // Moving the slider backwards removes the crossed samples, including tied timestamps.
    cursor_ = std::max(cursor_, begin - rows.cbegin());
    const int delta = end < cursor_ ? -1 : 1;
    const auto previous = total_;
    bool peakRemoved = false;
    for (auto i = std::min(cursor_, end); i < std::max(cursor_, end); ++i) {
        const auto &row = rows.at(i);
        if ((!id_.isEmpty() && row.id != id_) ||
            (!category_.isEmpty() && row.category != category_)) continue;
        const int cell = bin(estimates ? estimates->estimate(i).position : row.horizontal);
        if (cell < 0) continue;
        // Forward playback only increases the peak. Recheck the grid only after
        // scrubbing backwards through a cell that actually held the old maximum.
        if (delta < 0 && counts_[cell] == peak_) peakRemoved = true;
        counts_[cell] += delta;
        if (delta > 0) peak_ = std::max(peak_, counts_[cell]);
        total_ += delta;
    }
    cursor_ = end;
    if (previous == total_) return false;
    if (peakRemoved) peak_ = *std::max_element(counts_.cbegin(), counts_.cend());
    return true;
}

} // namespace radar::history

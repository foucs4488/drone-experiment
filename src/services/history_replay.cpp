#include "history_replay.h"
#include <QSet>
#include <algorithm>
#include <cmath>

namespace radar::history {

void ReplayIndex::build(const QVector<Record> &rows, ImportControl *control) {
    tracks_.clear();
    estimates_.clear();
    estimates_.resize(rows.size());
    rangeM_ = 10.0;
    heatRangeM_ = 0.0;
    QHash<QString, TrajectoryFilter> filters;
    for (qsizetype i = 0; i < rows.size(); ++i) {
        if (control && control->canceled) return;
        const auto &row = rows.at(i);
        tracks_[row.id].append(i);
        estimates_[i] = filters[row.id].update(row.timeMs, row.horizontal);
        const auto &estimated = estimates_.at(i).position;
        // Keep the heatmap scale stable across filters, without the PPI's 10 m floor.
        heatRangeM_ = std::max({heatRangeM_, 1.05 * std::abs(row.horizontal.x()),
                                1.05 * std::abs(row.horizontal.y()), 1.05 * std::abs(estimated.x()),
                                1.05 * std::abs(estimated.y())});
        rangeM_ = std::max({rangeM_, 1.08 * std::hypot(row.horizontal.x(), row.horizontal.y()),
                           1.08 * std::hypot(estimated.x(), estimated.y())});
    }
}

ReplayFrame ReplayIndex::frame(const QVector<Record> &rows, qint64 timeMs, const QString &id,
                               const QString &category, qint64 sinceMs) const {
    ReplayFrame result;
    const auto earliest = std::max(timeMs - kActiveHistoryMs, sinceMs);
    if (earliest > timeMs) return result;
    const auto matches = [&](const Record &row) { return category.isEmpty() || row.category == category; };
    if (!id.isEmpty()) {
        const auto track = tracks_.constFind(id);
        if (track == tracks_.cend()) return result;
        auto it = std::upper_bound(track->cbegin(), track->cend(), timeMs,
            [&](qint64 time, qsizetype index) { return time < rows.at(index).timeMs; });
        if (it != track->cbegin()) {
            const auto index = *--it;
            if (rows.at(index).timeMs >= earliest && matches(rows.at(index))) result.indices.append(index);
        }
        return result;
    }

    const auto first = std::lower_bound(rows.cbegin(), rows.cend(), earliest,
        [](const Record &row, qint64 time) { return row.timeMs < time; });
    auto next = std::upper_bound(first, rows.cend(), timeMs,
        [](qint64 time, const Record &row) { return time < row.timeMs; });
    QSet<QString> visible;
    qsizetype inspected = 0;
    for (; next != first; ++inspected) {
        if (inspected == kFrameSearchLimit) {
            result.truncated = true;
            break;
        }
        --next;
        if (visible.contains(next->id)) continue;
        visible.insert(next->id);
        if (!matches(*next)) continue;
        if (result.indices.size() == kVisibleTracks) {
            result.truncated = true;
            break;
        }
        result.indices.append(next - rows.cbegin());
    }
    return result;
}

QVector<qsizetype> ReplayIndex::tail(const QVector<Record> &rows, qsizetype selected) const {
    QVector<qsizetype> result;
    const auto track = tracks_.constFind(rows.at(selected).id);
    if (track == tracks_.cend()) return result;
    auto pos = std::lower_bound(track->cbegin(), track->cend(), selected);
    qint64 time = rows.at(selected).timeMs;
    while (result.size() < 32) {
        const auto &row = rows.at(*pos);
        if (time - row.timeMs > kActiveHistoryMs || rows.at(selected).timeMs - row.timeMs > 5000) break;
        result.append(*pos);
        time = row.timeMs;
        if (pos == track->cbegin()) break;
        --pos;
    }
    return result;
}

void ReplayClock::reset(qint64 duration) {
    duration_ = std::max<qint64>(0, duration);
    offset_ = 0;
}

void ReplayClock::seek(qint64 offset) {
    offset_ = double(std::clamp<qint64>(offset, 0, duration_));
}

void ReplayClock::advance(double elapsedMs, double speed) {
    offset_ = std::clamp(offset_ + elapsedMs * speed, 0.0, double(duration_));
}

int ReplayClock::slider() const {
    return duration_ ? int(std::lround(kTimelineSteps * offset_ / double(duration_))) : 0;
}

void ReplayClock::seekSlider(int value) {
    seek(qint64(std::llround(double(duration_) * value / kTimelineSteps)));
}

} // namespace radar::history

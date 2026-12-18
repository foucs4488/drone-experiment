#pragma once

#include <QtGlobal>
#include <atomic>

namespace radar::csv {

constexpr qsizetype kMaxRows = 500000;
constexpr qint64 kMaxBytes = 64 * 1024 * 1024;
constexpr qsizetype kMaxIssues = 50;
constexpr qint64 kEarliestUtcMs = -62135596800000LL;
constexpr qint64 kLatestUtcMs = 253402300799999LL;

struct ImportControl {
    std::atomic_bool canceled{false};
    std::atomic_int progress{0};
};

} // namespace radar::csv

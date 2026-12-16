#include "decision/review_grouping.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace radar::course {

ReviewGrouping groupReviewWork(const ReviewBatch &batch, GroupingConfig config) {
    ReviewGrouping result;
    result.config = config;
    result.evaluatedAtMs = batch.evaluatedAtMs;
    if (config.groupCount < 1 || config.groupCount > kMaxReviewTargets ||
        config.capacityPerGroup < 1 || config.capacityPerGroup > kMaxReviewTargets) {
        result.error = GroupingError::InvalidConfiguration;
        return result;
    }

    std::map<std::uint16_t, std::size_t> counts;
    for (const auto &row : batch.observations) ++counts[row.track.trackId];

    std::vector<ReviewWorkItem> available;
    for (const auto &row : batch.observations) {
        const auto id = row.track.trackId;
        if (counts.at(id) > 1) {
            result.excluded.push_back({id, ObservationStatus::DuplicateId});
        } else if (row.status != ObservationStatus::Valid) {
            result.excluded.push_back({id, row.status});
        } else if (id == 0 || !row.rank || *row.rank == 0) {
            result.excluded.push_back({id, ObservationStatus::InvalidFields});
        } else {
            available.push_back({id, row.reviewItems()});
        }
    }

    const auto capacity = std::size_t(config.groupCount) * std::size_t(config.capacityPerGroup);
    if (available.size() > capacity) {
        result.error = GroupingError::InsufficientCapacity;
        return result;
    }

    result.groups = balanceReviewWork(std::move(available), config);
    return result;
}

std::vector<ReviewGroup> balanceReviewWork(std::vector<ReviewWorkItem> items, GroupingConfig config) {
    std::sort(items.begin(), items.end(), [](const auto &a, const auto &b) {
        return std::make_tuple(-a.items, a.id) < std::make_tuple(-b.items, b.id);
    });
    std::vector<ReviewGroup> groups;
    for (int id = 1; id <= config.groupCount; ++id) groups.push_back({id, {}, 0});
    for (const auto &entry : items) {
        ReviewGroup *best = nullptr;
        for (auto &group : groups) {
            if (group.memberIds.size() == std::size_t(config.capacityPerGroup)) continue;
            const auto order = [](const ReviewGroup &g) {
                return std::make_tuple(g.reviewItems, g.memberIds.size(), g.id);
            };
            if (!best || order(group) < order(*best)) best = &group;
        }
        // Prechecked total capacity ensures one non-full group per available record.
        best->memberIds.push_back(entry.id);
        best->reviewItems += entry.items;
    }
    return groups;
}

} // namespace radar::course

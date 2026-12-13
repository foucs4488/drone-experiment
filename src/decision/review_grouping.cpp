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

    std::vector<const ObservationReview *> available;
    for (const auto &row : batch.observations) {
        const auto id = row.track.trackId;
        if (counts.at(id) > 1) {
            result.excluded.push_back({id, ObservationStatus::DuplicateId});
        } else if (row.status != ObservationStatus::Valid) {
            result.excluded.push_back({id, row.status});
        } else if (id == 0 || !row.rank || *row.rank == 0) {
            result.excluded.push_back({id, ObservationStatus::InvalidFields});
        } else {
            available.push_back(&row);
        }
    }

    const auto capacity = std::size_t(config.groupCount) * std::size_t(config.capacityPerGroup);
    if (available.size() > capacity) {
        result.error = GroupingError::InsufficientCapacity;
        return result;
    }

    std::sort(available.begin(), available.end(), [](const auto *a, const auto *b) {
        return std::make_tuple(-a->reviewItems(), a->track.trackId) <
               std::make_tuple(-b->reviewItems(), b->track.trackId);
    });
    for (int id = 1; id <= config.groupCount; ++id) result.groups.push_back({id, {}, 0});
    for (const auto *entry : available) {
        ReviewGroup *best = nullptr;
        for (auto &group : result.groups) {
            if (group.memberIds.size() == std::size_t(config.capacityPerGroup)) continue;
            const auto order = [](const ReviewGroup &g) {
                return std::make_tuple(g.reviewItems, g.memberIds.size(), g.id);
            };
            if (!best || order(group) < order(*best)) best = &group;
        }
        // Prechecked total capacity ensures one non-full group per available record.
        best->memberIds.push_back(entry->track.trackId);
        best->reviewItems += entry->reviewItems();
    }
    return result;
}

} // namespace radar::course

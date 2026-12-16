#pragma once

#include "decision/simulation_review.h"

namespace radar::course {

inline constexpr const char *kGroupingVersion = "course-review-allocation/1";

struct GroupingConfig {
    int groupCount = 3;
    int capacityPerGroup = 4;
};

enum class GroupingError { None, InvalidConfiguration, InsufficientCapacity };

struct ReviewGroup {
    int id = 0;
    std::vector<std::uint16_t> memberIds;
    int reviewItems = 0;
};

struct ReviewExclusion {
    std::uint16_t id = 0;
    ObservationStatus status = ObservationStatus::InvalidFields;
};

struct ReviewGrouping {
    GroupingConfig config;
    std::int64_t evaluatedAtMs = 0;
    GroupingError error = GroupingError::None;
    std::vector<ReviewGroup> groups;
    std::vector<ReviewExclusion> excluded;
};

ReviewGrouping groupReviewWork(const ReviewBatch &batch, GroupingConfig config);

struct ReviewWorkItem {
    std::uint16_t id;
    int items;
};

// Shared workload baseline. The caller supplies validated, unique IDs and prechecked capacity.
std::vector<ReviewGroup> balanceReviewWork(std::vector<ReviewWorkItem> items, GroupingConfig config);

} // namespace radar::course

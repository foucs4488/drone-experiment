#pragma once

#include "decision/recording_risk.h"
#include "decision/review_grouping.h"

#include <atomic>

namespace radar::course {

inline constexpr auto kRecordingGroupingVersion = "synthetic-recording-groups/1";

enum class RecordingGroupingMethod { Greedy, KMeans, KMedoids };
enum class FeatureDistance { Euclidean, Manhattan };
enum class CenterInitialization { FarthestFirst, SeededSample };
enum class RecordingGroupingError { None, InvalidConfiguration, InsufficientCapacity, Canceled, Inconsistent };

struct RecordingGroupingConfig {
    GroupingConfig limits{3, 4};
    RecordingGroupingMethod method = RecordingGroupingMethod::KMedoids;
    FeatureDistance distance = FeatureDistance::Euclidean;
    CenterInitialization initialization = CenterInitialization::FarthestFirst;
    std::array<bool, kRecordingFeatures> include{true, true, true};
    std::uint32_t seed = 42;
    unsigned maxIterations = 30;
};

struct RecordingGroup {
    ReviewGroup workload;
    std::optional<std::uint16_t> medoid;
    std::optional<RecordingValues> center;
};

struct RecordingGroupingMetrics {
    std::optional<double> silhouette;
    std::optional<double> daviesBouldin;
    std::optional<double> loadCv;
    std::optional<double> withinDistance;
    std::optional<double> betweenDistance;
    std::size_t capacityViolations = 0;
    std::size_t duplicateAssignments = 0;
    std::size_t missingAssignments = 0;
};

struct RecordingGrouping {
    RecordingGroupingError error = RecordingGroupingError::None;
    std::vector<RecordingGroup> groups;
    std::vector<std::pair<std::uint16_t, RecordingStatus>> excluded;
    RecordingGroupingMetrics metrics;
    unsigned iterations = 0;
    bool converged = false;
    double elapsedMs = 0;
};

struct RecordingGroupingControl {
    std::atomic_bool canceled{false};
    std::atomic_int progress{0};
};

RecordingGrouping clusterRecordings(const RecordingRiskBatch &batch, const RecordingGroupingConfig &config,
                                   RecordingGroupingControl *control = nullptr);

std::optional<double> adjustedRandIndex(const RecordingGrouping &first, const RecordingGrouping &second);

} // namespace radar::course

#include "decision/recording_groups.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace radar::course;

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

RecordingRiskRow row(std::uint16_t id, double value) {
    RecordingRiskRow entry;
    entry.id = id;
    entry.status = RecordingStatus::Ranked;
    entry.features.values = {value, value, value};
    return entry;
}

void verify(const RecordingGrouping &result, std::size_t count, std::size_t capacity) {
    check(result.error == RecordingGroupingError::None, "successful grouping");
    check(!result.metrics.capacityViolations && !result.metrics.missingAssignments &&
          !result.metrics.duplicateAssignments, "measured allocation constraints");
    std::set<std::uint16_t> ids;
    std::size_t assigned = 0;
    for (const auto &group : result.groups) {
        const auto &members = group.workload.memberIds;
        assigned += members.size();
        ids.insert(members.begin(), members.end());
        check(members.size() <= capacity, "capacity");
        if (group.medoid) {
            check(std::find(members.begin(), members.end(), *group.medoid) != members.end(), "member medoid");
        }
    }
    check(assigned == count && ids.size() == count, "coverage and uniqueness");
}

void clustered() {
    RecordingRiskBatch batch;
    batch.rows = {row(21, 0.99), row(3, 0.46), row(4, 0.51), row(23, 1.0),
                  row(2, 0.54), row(22, 0.96), row(1, 0.50)};
    RecordingGroupingConfig config;
    config.limits = {2, 4};
    const auto medoids = clusterRecordings(batch, config);
    verify(medoids, 7, 4);
    check(medoids.iterations >= 2 && medoids.converged, "convergence");
    check(medoids.metrics.silhouette > 0.85 && medoids.metrics.daviesBouldin < 0.2 &&
          medoids.metrics.withinDistance < medoids.metrics.betweenDistance, "separated fixtures");
    check(std::abs(*medoids.metrics.loadCv - 1.0 / 7) < 1e-12, "analytical load CV");
    check(medoids.groups[0].medoid == 1 || medoids.groups[1].medoid == 1, "deterministic medoid tie");
    std::reverse(batch.rows.begin(), batch.rows.end());
    for (std::size_t i = 0; i < medoids.groups.size(); ++i) {
        const auto reversed = clusterRecordings(batch, config);
        check(reversed.groups[i].workload.memberIds == medoids.groups[i].workload.memberIds, "permutation");
    }
    config.method = RecordingGroupingMethod::KMeans;
    const auto means = clusterRecordings(batch, config);
    verify(means, 7, 4);
    check(adjustedRandIndex(medoids, means) == 1 && !means.groups[0].medoid, "shared partition");
    config.method = RecordingGroupingMethod::Greedy;
    const auto greedy = clusterRecordings(batch, config);
    verify(greedy, 7, 4);
    check(adjustedRandIndex(medoids, greedy) < 1, "distinct baseline partition");
    config.method = RecordingGroupingMethod::KMedoids;
    config.initialization = CenterInitialization::SeededSample;
    config.distance = FeatureDistance::Manhattan;
    config.include[1] = false;
    verify(clusterRecordings(batch, config), 7, 4);
    config.maxIterations = 1;
    const auto limited = clusterRecordings(batch, config);
    verify(limited, 7, 4);
    check(limited.iterations == 1 && !limited.converged, "iteration cap");
}

void edges() {
    RecordingGroupingConfig config;
    config.limits = {3, 2};
    verify(clusterRecordings({}, config), 0, 2);
    RecordingRiskBatch batch;
    batch.rows = {row(2, 0.3), row(1, 0.2), row(3, 0.5), row(4, 0.7), row(4, 0.8)};
    batch.rows[2].features.values[2] = std::nullopt;
    const auto sparse = clusterRecordings(batch, config);
    verify(sparse, 2, 2);
    check(sparse.groups.back().workload.memberIds.empty() && !sparse.groups.back().medoid &&
          sparse.excluded.size() == 3, "empty group and explicit exclusions");
    config.limits = {1, 1};
    check(clusterRecordings(batch, config).error == RecordingGroupingError::InsufficientCapacity, "infeasible");
    config.limits = {0, 1};
    check(clusterRecordings(batch, config).error == RecordingGroupingError::InvalidConfiguration, "zero groups");
    config.limits = {2, 1};
    RecordingGroupingControl control;
    control.canceled = true;
    check(clusterRecordings(batch, config, &control).error == RecordingGroupingError::Canceled, "canceled");
    control.canceled = false;
    verify(clusterRecordings(batch, config, &control), 2, 1);
    check(control.progress == 100, "progress");
    config.limits = {2, 2};
    batch.rows = {row(2, 0.3), row(1, 0.3), row(3, 0.3), row(4, 0.3)};
    const auto same = clusterRecordings(batch, config);
    check(!same.metrics.daviesBouldin && same.metrics.silhouette == 0, "coincident centers");
    verify(same, 4, 2);
}
} // namespace

int main() {
    try {
        clustered();
        edges();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

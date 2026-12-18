#include "decision/recording_groups.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <tuple>

namespace radar::course {
namespace {

struct Point {
    std::uint16_t id;
    int workItems;
    RecordingValues features;
};
using Members = std::vector<std::vector<std::size_t>>;

double distance(const RecordingValues &a, const RecordingValues &b, FeatureDistance metric) {
    double sum = 0;
    for (std::size_t j = 0; j < a.size(); ++j) {
        const auto difference = a[j] - b[j];
        sum += metric == FeatureDistance::Euclidean ? difference * difference : std::abs(difference);
    }
    return metric == FeatureDistance::Euclidean ? std::sqrt(sum) : sum;
}

bool update(RecordingGroupingControl *control, int percent) {
    if (!control) return true;
    control->progress.store(percent, std::memory_order_relaxed);
    return !control->canceled.load(std::memory_order_relaxed);
}

std::vector<std::size_t> initialCenters(const std::vector<Point> &points, std::size_t count,
                                        const RecordingGroupingConfig &config) {
    std::mt19937 random(config.seed);
    if (config.initialization == CenterInitialization::SeededSample) {
        std::vector<std::size_t> chosen(points.size());
        std::iota(chosen.begin(), chosen.end(), 0);
        for (std::size_t i = 0; i < count; ++i) {
            std::swap(chosen[i], chosen[i + random() % (points.size() - i)]);
        }
        chosen.resize(count);
        return chosen;
    }
    std::vector<std::size_t> chosen{random() % points.size()};
    std::vector<double> closest(points.size(), std::numeric_limits<double>::infinity());
    while (chosen.size() < count) {
        const auto last = chosen.back();
        const auto &center = points[last].features;
        closest[last] = -1;
        for (std::size_t i = 0; i < points.size(); ++i) {
            closest[i] = std::min(closest[i], distance(points[i].features, center, config.distance));
        }
        chosen.push_back(std::max_element(closest.begin(), closest.end()) - closest.begin());
    }
    return chosen;
}

Members assign(const std::vector<Point> &points, const std::vector<RecordingValues> &centers,
               const std::vector<std::size_t> &anchors, const RecordingGroupingConfig &config) {
    Members members(centers.size());
    std::vector<bool> anchored(points.size(), false);
    for (std::size_t group = 0; group < centers.size(); ++group) {
        members[group].push_back(anchors[group]);
        anchored[anchors[group]] = true;
    }
    struct Candidate { std::size_t point; double regret; };
    std::vector<Candidate> queue;
    queue.reserve(points.size() - centers.size());
    std::vector<double> distances(points.size() * centers.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (anchored[i]) continue;
        double first = std::numeric_limits<double>::infinity();
        double second = first;
        for (std::size_t group = 0; group < centers.size(); ++group) {
            const auto value = distance(points[i].features, centers[group], config.distance);
            distances[i * centers.size() + group] = value;
            if (value < first) {
                second = first;
                first = value;
            } else {
                second = std::min(second, value);
            }
        }
        queue.push_back({i, second - first});
    }
    std::sort(queue.begin(), queue.end(), [](const Candidate &a, const Candidate &b) {
        return a.regret == b.regret ? a.point < b.point : a.regret > b.regret;
    });
    for (const auto &entry : queue) {
        std::size_t best = centers.size();
        double nearest = std::numeric_limits<double>::infinity();
        for (std::size_t group = 0; group < centers.size(); ++group) {
            if (members[group].size() == static_cast<std::size_t>(config.limits.capacityPerGroup)) continue;
            const auto value = distances[entry.point * centers.size() + group];
            if (value < nearest) {
                nearest = value;
                best = group;
            }
        }
        // Total capacity is checked against all eligible points before any assignment.
        members[best].push_back(entry.point);
    }
    for (auto &group : members) std::sort(group.begin(), group.end());
    return members;
}

RecordingValues mean(const std::vector<Point> &points, const std::vector<std::size_t> &members) {
    RecordingValues center{};
    for (const auto row : members) {
        for (std::size_t j = 0; j < center.size(); ++j) center[j] += points[row].features[j];
    }
    for (auto &value : center) value /= members.size();
    return center;
}

std::size_t medoid(const std::vector<Point> &points, const std::vector<std::size_t> &members,
                   FeatureDistance metric, const RecordingGroupingControl *control) {
    std::vector<double> sums(members.size(), 0);
    for (std::size_t first = 0; first < members.size(); ++first) {
        if (control && control->canceled.load(std::memory_order_relaxed)) return members.front();
        for (std::size_t second = first + 1; second < members.size(); ++second) {
            const auto value = distance(points[members[first]].features, points[members[second]].features, metric);
            sums[first] += value;
            sums[second] += value;
        }
    }
    const auto minimum = *std::min_element(sums.begin(), sums.end());
    const double tolerance = 1e-12 * std::max(1.0, minimum);
    const auto tied = std::find_if(sums.begin(), sums.end(),
                                  [&](double sum) { return sum - minimum <= tolerance; });
    return members[tied - sums.begin()];
}

bool measure(const std::vector<Point> &points, const Members &members, const RecordingGroupingConfig &config,
             RecordingGrouping &result, RecordingGroupingControl *control) {
    auto &metrics = result.metrics;
    std::vector<std::size_t> groupOf(points.size(), members.size());
    std::vector<std::size_t> active;
    const double averageLoad = double(points.size()) / members.size();
    double loadSquares = 0;
    for (std::size_t group = 0; group < members.size(); ++group) {
        const auto &rows = members[group];
        const auto delta = double(rows.size()) - averageLoad;
        loadSquares += delta * delta;
        metrics.capacityViolations += rows.size() > static_cast<std::size_t>(config.limits.capacityPerGroup);
        if (!rows.empty()) active.push_back(group);
        for (const auto row : rows) {
            metrics.duplicateAssignments += groupOf[row] != members.size();
            groupOf[row] = group;
        }
    }
    metrics.missingAssignments = std::count(groupOf.begin(), groupOf.end(), members.size());
    if (metrics.capacityViolations || metrics.duplicateAssignments || metrics.missingAssignments) {
        result.error = RecordingGroupingError::Inconsistent;
        return true;
    }
    if (points.empty()) return update(control, 100);
    metrics.loadCv = std::sqrt(loadSquares / members.size()) / averageLoad;

    const auto groupCount = members.size();
    // Pack groups together so the exact pair pass can reuse the group and
    // feature addresses across an entire contiguous slice.
    std::vector<RecordingValues> packed;
    packed.reserve(points.size());
    std::vector<std::size_t> offsets{0};
    std::size_t withinPairs = 0;
    for (const auto &group : members) {
        for (const auto index : group) packed.push_back(points[index].features);
        offsets.push_back(packed.size());
        if (group.size() > 1) withinPairs += group.size() * (group.size() - 1) / 2;
    }
    std::vector<double> distances(points.size() * groupCount, 0);
    std::size_t groupA = 0;
    for (std::size_t a = 0; a < packed.size(); ++a) {
        if (!update(control, 55 + static_cast<int>(44 * a / points.size()))) return false;
        while (a >= offsets[groupA + 1]) ++groupA;
        const auto &features = packed[a];
        double *accumulated = distances.data() + a * groupCount;
        for (std::size_t groupB = groupA; groupB < groupCount; ++groupB) {
            const auto start = std::max(a + 1, offsets[groupB]);
            double sum = 0;
            for (std::size_t b = start; b < offsets[groupB + 1]; ++b) {
                const auto d = distance(features, packed[b], config.distance);
                sum += d;
                distances[b * groupCount + groupA] += d;
            }
            accumulated[groupB] += sum;
        }
    }
    double withinSum = 0;
    double betweenSum = 0;
    double silhouetteSum = 0;
    const bool hasSilhouette = active.size() >= 2 && active.size() < points.size();
    for (const auto group : active) {
        for (std::size_t i = offsets[group]; i < offsets[group + 1]; ++i) {
            const auto *row = distances.data() + i * groupCount;
            withinSum += row[group];
            auto nearest = std::numeric_limits<double>::infinity();
            for (const auto other : active) {
                if (other == group) continue;
                betweenSum += row[other];
                nearest = std::min(nearest, row[other] / members[other].size());
            }
            if (!hasSilhouette || members[group].size() == 1) continue;
            const auto own = row[group] / (members[group].size() - 1);
            if (std::max(own, nearest) > 0) silhouetteSum += (nearest - own) / std::max(own, nearest);
        }
    }
    const std::size_t totalPairs = points.size() * (points.size() - 1) / 2;
    const std::size_t betweenPairs = totalPairs - withinPairs;
    if (withinPairs) metrics.withinDistance = withinSum / (2 * withinPairs);
    if (betweenPairs) metrics.betweenDistance = betweenSum / (2 * betweenPairs);
    if (hasSilhouette) metrics.silhouette = silhouetteSum / points.size();

    if (active.size() >= 2) {
        // Davies–Bouldin uses arithmetic centers for all methods, independent of assignment.
        std::vector<RecordingValues> centers(groupCount);
        std::vector<double> scatter(groupCount, 0);
        for (const auto group : active) {
            centers[group] = mean(points, members[group]);
            for (const auto i : members[group]) {
                scatter[group] += distance(points[i].features, centers[group], config.distance);
            }
            scatter[group] /= members[group].size();
        }
        double sum = 0;
        bool distinct = true;
        for (const auto a : active) {
            double worst = 0;
            for (const auto b : active) {
                if (a == b) continue;
                const auto separation = distance(centers[a], centers[b], config.distance);
                if (separation == 0) {
                    distinct = false;
                } else {
                    worst = std::max(worst, (scatter[a] + scatter[b]) / separation);
                }
            }
            sum += worst;
        }
        if (distinct) metrics.daviesBouldin = sum / active.size();
    }
    return update(control, 100);
}

} // namespace

RecordingGrouping clusterRecordings(const RecordingRiskBatch &batch, const RecordingGroupingConfig &config,
                                   RecordingGroupingControl *control) {
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    RecordingGrouping result;
    const auto run = [&] {
        const auto limits = config.limits;
        if (!batch.error.empty() || limits.groupCount < 1 || limits.groupCount > 64 ||
            limits.capacityPerGroup < 1 || limits.capacityPerGroup > 65535 ||
            config.maxIterations < 1 || config.maxIterations > 100 ||
            std::none_of(config.include.begin(), config.include.end(), [](bool include) { return include; }) ||
            (config.method == RecordingGroupingMethod::KMeans && config.distance != FeatureDistance::Euclidean)) {
            result.error = RecordingGroupingError::InvalidConfiguration;
            return;
        }
        if (!update(control, 0)) {
            result.error = RecordingGroupingError::Canceled;
            return;
        }
        std::vector<Point> points;
        std::map<std::uint16_t, std::size_t> frequencies;
        for (const auto &row : batch.rows) ++frequencies[row.id];
        for (const auto &row : batch.rows) {
            auto status = frequencies.at(row.id) > 1 ? RecordingStatus::Duplicate : row.status;
            RecordingValues features{};
            if (status == RecordingStatus::Ranked) {
                for (std::size_t j = 0; j < config.include.size(); ++j) {
                    if (!config.include[j]) continue;
                    const auto value = row.features.values[j];
                    if (!value) {
                        status = RecordingStatus::MissingSignal;
                    } else if (!std::isfinite(*value) || *value < 0 || *value > 1) {
                        status = RecordingStatus::InvalidSignal;
                        break;
                    } else {
                        features[j] = *value;
                    }
                }
            }
            if (status != RecordingStatus::Ranked || row.id == 0) {
                result.excluded.emplace_back(row.id, row.id == 0 ? RecordingStatus::InvalidObservation : status);
                continue;
            }
            points.push_back({row.id, 1 + (row.quality < 50) + (row.lostCount > 0) + row.extrapolated, features});
        }
        if (points.size() > std::size_t(limits.groupCount) * std::size_t(limits.capacityPerGroup)) {
            result.error = RecordingGroupingError::InsufficientCapacity;
            return;
        }
        std::sort(points.begin(), points.end(), [](const Point &a, const Point &b) { return a.id < b.id; });
        std::sort(result.excluded.begin(), result.excluded.end());
        const auto count = std::min(points.size(), static_cast<std::size_t>(limits.groupCount));
        Members members(limits.groupCount);
        std::vector<std::size_t> anchors;
        if (config.method == RecordingGroupingMethod::Greedy) {
            std::vector<ReviewWorkItem> items;
            for (const auto &point : points) items.push_back({point.id, point.workItems});
            const auto groups = balanceReviewWork(std::move(items), limits);
            std::map<std::uint16_t, std::size_t> index;
            for (std::size_t i = 0; i < points.size(); ++i) index.emplace(points[i].id, i);
            for (std::size_t group = 0; group < groups.size(); ++group) {
                for (const auto id : groups[group].memberIds) members[group].push_back(index.at(id));
            }
            result.converged = true;
        } else if (count != 0) {
            anchors = initialCenters(points, count, config);
            std::vector<RecordingValues> centers;
            for (const auto anchor : anchors) centers.push_back(points[anchor].features);
            Members previous;
            for (unsigned iteration = 0; iteration < config.maxIterations; ++iteration) {
                if (!update(control, static_cast<int>(54 * iteration / config.maxIterations))) {
                    result.error = RecordingGroupingError::Canceled;
                    return;
                }
                members = assign(points, centers, anchors, config);
                ++result.iterations;
                if (members == previous) {
                    result.converged = true;
                    break;
                }
                for (std::size_t group = 0; group < count; ++group) {
                    const auto &rows = members[group];
                    if (config.method == RecordingGroupingMethod::KMedoids) {
                        anchors[group] = medoid(points, rows, config.distance, control);
                        centers[group] = points[anchors[group]].features;
                    } else {
                        centers[group] = mean(points, rows);
                        anchors[group] = *std::min_element(rows.begin(), rows.end(), [&](auto a, auto b) {
                            return distance(points[a].features, centers[group], config.distance) <
                                   distance(points[b].features, centers[group], config.distance);
                        });
                    }
                }
                previous = members;
            }
            members.resize(limits.groupCount);
        } else {
            result.converged = true;
        }
        if (!update(control, 55) || !measure(points, members, config, result, control)) {
            result.error = RecordingGroupingError::Canceled;
            return;
        }
        if (result.error != RecordingGroupingError::None) return;
        for (std::size_t group = 0; group < members.size(); ++group) {
            auto &entry = result.groups.emplace_back();
            entry.workload.id = static_cast<int>(group) + 1;
            for (const auto i : members[group]) {
                entry.workload.memberIds.push_back(points[i].id);
                entry.workload.reviewItems += points[i].workItems;
            }
            if (members[group].empty()) continue;
            if (config.method == RecordingGroupingMethod::KMedoids) {
                entry.medoid = points[anchors[group]].id;
                entry.center = points[anchors[group]].features;
            } else {
                entry.center = mean(points, members[group]);
            }
        }
    };
    run();
    result.elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    return result;
}

std::optional<double> adjustedRandIndex(const RecordingGrouping &first, const RecordingGrouping &second) {
    if (first.error != RecordingGroupingError::None || second.error != RecordingGroupingError::None) {
        return std::nullopt;
    }
    std::map<std::uint16_t, int> left;
    for (const auto &group : first.groups) {
        for (const auto id : group.workload.memberIds) left.emplace(id, group.workload.id);
    }
    std::map<std::pair<int, int>, double> cells;
    std::map<int, double> rowCounts;
    std::map<int, double> columnCounts;
    double common = 0;
    for (const auto &group : second.groups) {
        for (const auto id : group.workload.memberIds) {
            const auto a = left.find(id);
            if (a == left.end()) continue;
            ++common;
            ++cells[{a->second, group.workload.id}];
            ++rowCounts[a->second];
            ++columnCounts[group.workload.id];
        }
    }
    if (common < 2) return std::nullopt;
    const auto pairs = [](double size) { return size * (size - 1) / 2; };
    const auto sumPairs = [&](const auto &counts) {
        double total = 0;
        for (const auto &entry : counts) total += pairs(entry.second);
        return total;
    };
    const auto rows = sumPairs(rowCounts);
    const auto columns = sumPairs(columnCounts);
    const auto expected = rows * columns / pairs(common);
    const auto maximum = (rows + columns) / 2;
    return maximum == expected ? 1.0 : (sumPairs(cells) - expected) / (maximum - expected);
}

} // namespace radar::course

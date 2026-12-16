#include "decision/recording_groups.h"
#include "decision/recording_metrics.h"

#include <QCryptographicHash>
#include <QString>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {
using namespace radar::course;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
constexpr std::array rankingMethods{RecordingMethod::Rule, RecordingMethod::Wsm, RecordingMethod::Topsis};
constexpr std::array groupingMethods{RecordingGroupingMethod::Greedy, RecordingGroupingMethod::KMeans,
                                     RecordingGroupingMethod::KMedoids};
constexpr std::array rankNames{"rule", "wsm", "topsis"};
constexpr std::array groupNames{"greedy", "kmeans", "kmedoids"};
constexpr std::int64_t simulationMs = 2000;

std::optional<std::uint64_t> peakBytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return std::nullopt;
    return counters.PeakWorkingSetSize;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return std::nullopt;
#ifdef __APPLE__
    return usage.ru_maxrss;
#else
    return std::uint64_t(usage.ru_maxrss) * 1024;
#endif
#endif
}

template <typename T> void write(std::ostream &out, std::optional<T> value) {
    if (value) out << *value;
    out << ',';
}

std::ofstream file(const fs::path &path) {
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << std::setprecision(17);
    return out;
}

struct Fixture {
    std::vector<RecordingRiskInput> inputs;
    std::vector<RecordingTruth> truth;
    std::string csv;
    std::string hash;
};

Fixture fixture(unsigned n, RecordingContext context) {
    Fixture result;
    std::ostringstream csv;
    csv << std::setprecision(17) << "id,scheduler,buffer,retry,age_ms,quality,lost,extrapolated\n";
    for (unsigned id = 1; id <= n; ++id) {
        RecordingRiskInput row;
        row.observation.track.trackId = std::uint16_t(id);
        row.observation.track.quality = std::uint8_t(40 + id % 61);
        row.observation.track.lostCount = std::uint8_t(id % 5);
        row.observation.extrapolated = id % 7 == 0;
        row.observation.ageMs = id % 1100;
        row.observation.status = ObservationStatus::Valid;
        row.features = recordingSignals(context, std::uint16_t(id), simulationMs);
        result.truth.push_back(recordingTruth(context, std::uint16_t(id), simulationMs));
        result.inputs.push_back(row);
        csv << id;
        for (const auto value : row.features.values) csv << ',' << *value;
        csv << ',' << *row.observation.ageMs << ',' << int(row.observation.track.quality)
            << ',' << int(row.observation.track.lostCount) << ',' << row.observation.extrapolated << '\n';
    }
    result.csv = csv.str();
    result.hash = QCryptographicHash::hash(QByteArray::fromStdString(result.csv), QCryptographicHash::Sha256).toHex().toStdString();
    return result;
}

void requireGrouping(const RecordingGrouping &grouping, unsigned expected) {
    std::size_t assigned = 0;
    for (const auto &group : grouping.groups) assigned += group.workload.memberIds.size();
    if (grouping.error != RecordingGroupingError::None || assigned != expected ||
        grouping.metrics.capacityViolations || grouping.metrics.missingAssignments ||
        grouping.metrics.duplicateAssignments || !grouping.excluded.empty()) {
        throw std::runtime_error("Grouping correctness check failed");
    }
}

void quality(const fs::path &directory) {
    auto ranking = file(directory / "ranking-summary.csv");
    auto rankRows = file(directory / "ranking-scores.csv");
    auto grouping = file(directory / "grouping-summary.csv");
    auto groupRows = file(directory / "grouping-members.csv");
    auto groundTruth = file(directory / "scenario-truth.csv");
    ranking << "seed,n,noise,case,weights,input_sha256,method,spearman,kendall_tau_b,ndcg_at_k,top_k_overlap,"
               "stable_spearman,stable_kendall,stable_top_k,k,compared\n";
    rankRows << "seed,case,noise,method,id,score,rank\n";
    grouping << "seed,n,noise,case,input_sha256,method,groups,capacity,initialization,distance,features,"
                "silhouette,davies_bouldin,load_cv,within_distance,between_distance,ari_vs_default,capacity_violations,"
                "duplicates,missing,elapsed_ms,iterations,converged\n";
    groupRows << "seed,case,method,group,member,medoid\n";
    groundTruth << "seed,time_ms,id,future_failed_writes\n";
    for (const auto seed : {42u, 43u, 44u}) {
        const auto baseline = fixture(100, {seed, 0.08});
        for (const auto &truth : baseline.truth) {
            groundTruth << seed << ',' << simulationMs << ',' << truth.id << ',' << truth.failedWrites << '\n';
        }
        const auto reference = assessRecordingRisk(baseline.inputs);
        struct RankCase { const char *name; double noise; RecordingValues weights; };
        const std::array rankCases{
            RankCase{"default", 0.08, {1, 1, 1}}, RankCase{"noise-free", 0, {1, 1, 1}},
            RankCase{"strong-noise", 0.25, {1, 1, 1}}, RankCase{"buffer-weight-4", 0.08, {1, 4, 1}},
            RankCase{"without-scheduler", 0.08, {0, 1, 1}}, RankCase{"without-buffer", 0.08, {1, 0, 1}},
            RankCase{"without-retry", 0.08, {1, 1, 0}},
        };
        for (const auto &variant : rankCases) {
            const auto data = fixture(100, {seed, variant.noise});
            const auto batch = assessRecordingRisk(data.inputs, {variant.weights});
            file(directory / (data.hash + ".csv")) << data.csv;
            for (std::size_t m = 0; m < rankingMethods.size(); ++m) {
                const auto method = rankingMethods[m];
                const auto metrics = evaluateRecordingRisk(batch, method, baseline.truth, 10);
                const auto stability = compareRecordingRanks(reference, method, batch, 10);
                ranking << seed << ",100," << variant.noise << ',' << variant.name << ',' << variant.weights[0]
                        << ':' << variant.weights[1] << ':' << variant.weights[2] << ',' << data.hash
                        << ',' << rankNames[m] << ',';
                write(ranking, metrics.spearman);
                write(ranking, metrics.kendallTauB);
                write(ranking, metrics.ndcg);
                write(ranking, metrics.topKOverlap);
                write(ranking, stability.spearman);
                write(ranking, stability.kendallTauB);
                write(ranking, stability.topKOverlap);
                ranking << metrics.topK << ',' << metrics.compared << '\n';
                for (const auto &row : batch.rows) {
                    const auto &score = row.score(method);
                    rankRows << seed << ',' << variant.name << ',' << variant.noise << ',' << rankNames[m] << ','
                             << row.id << ',' << score.index << ',' << score.rank << '\n';
                }
            }
        }

        RecordingGroupingConfig config;
        config.limits = {5, 24};
        config.seed = seed;
        const auto referenceGroups = clusterRecordings(reference, config);
        for (const auto name : {"default", "groups-8", "capacity-20", "scale-500", "strong-noise",
                                "seeded-sample", "manhattan", "without-buffer"}) {
            const std::string variant = name;
            const unsigned n = variant == "scale-500" ? 500 : 100;
            const double noise = variant == "strong-noise" ? 0.25 : 0.08;
            const auto data = fixture(n, {seed, noise});
            const auto batch = assessRecordingRisk(data.inputs);
            file(directory / (data.hash + ".csv")) << data.csv;
            auto trial = config;
            if (variant == "groups-8") trial.limits = {8, 16};
            if (variant == "capacity-20") trial.limits.capacityPerGroup = 20;
            if (variant == "scale-500") trial.limits.capacityPerGroup = 120;
            if (variant == "seeded-sample") trial.initialization = CenterInitialization::SeededSample;
            if (variant == "manhattan") trial.distance = FeatureDistance::Manhattan;
            if (variant == "without-buffer") trial.include[1] = false;
            for (std::size_t m = 0; m < groupingMethods.size(); ++m) {
                trial.method = groupingMethods[m];
                if (trial.method == RecordingGroupingMethod::KMeans && trial.distance == FeatureDistance::Manhattan) continue;
                const auto result = clusterRecordings(batch, trial);
                requireGrouping(result, n);
                grouping << seed << ',' << n << ',' << noise << ',' << name << ',' << data.hash << ',' << groupNames[m]
                         << ',' << trial.limits.groupCount << ',' << trial.limits.capacityPerGroup << ','
                         << (trial.initialization == CenterInitialization::FarthestFirst ? "farthest-first" : "seeded-sample") << ','
                         << (trial.distance == FeatureDistance::Euclidean ? "euclidean" : "manhattan") << ',';
                for (const auto included : trial.include) grouping << int(included);
                grouping << ',';
                write(grouping, result.metrics.silhouette);
                write(grouping, result.metrics.daviesBouldin);
                write(grouping, result.metrics.loadCv);
                write(grouping, result.metrics.withinDistance);
                write(grouping, result.metrics.betweenDistance);
                write(grouping, adjustedRandIndex(referenceGroups, result));
                grouping << result.metrics.capacityViolations << ',' << result.metrics.duplicateAssignments << ','
                         << result.metrics.missingAssignments << ',' << result.elapsedMs << ','
                         << result.iterations << ',' << result.converged << '\n';
                for (const auto &group : result.groups) {
                    for (const auto id : group.workload.memberIds) {
                        groupRows << seed << ',' << name << ',' << groupNames[m] << ',' << group.workload.id << ',' << id << ',';
                        if (group.medoid) groupRows << *group.medoid;
                        groupRows << '\n';
                    }
                }
            }
        }
    }
}

void performance(const fs::path &directory, int repetitions) {
    auto runs = file(directory / "performance-runs.csv");
    auto summary = file(directory / "performance-summary.csv");
    runs << "algorithm,n,k,capacity,seed,input_sha256,run,elapsed_ms,process_peak_rss_bytes,iterations,converged,status\n";
    summary << "algorithm,n,k,capacity,seed,input_sha256,runs,mean_ms,p95_ms,cumulative_process_peak_rss_bytes,max_iterations,"
               "converged_runs,status\n";
    for (const auto n : {32u, 100u, 500u, 1000u, 5000u, 10000u}) {
        const auto data = fixture(n, {42, 0.08});
        file(directory / (data.hash + ".csv")) << data.csv;
        const auto ranked = assessRecordingRisk(data.inputs);
        for (int test = -1; test < int(groupingMethods.size()); ++test) {
            const auto name = test < 0 ? "ranking-all" : groupNames[std::size_t(test)];
            RecordingGroupingConfig cfg;
            cfg.limits = test < 0 ? GroupingConfig{0, 0} : GroupingConfig{8, int((n + 6) / 7)};
            cfg.seed = 42;
            const auto prefix = [&](std::ostream &out) -> std::ostream & {
                return out << name << ',' << n << ',' << cfg.limits.groupCount << ',' << cfg.limits.capacityPerGroup
                           << ",42," << data.hash << ',';
            };
            std::vector<double> times;
            unsigned iterations = 0;
            unsigned converged = 0;
            for (int attempt = 1; attempt <= repetitions; ++attempt) {
                unsigned iterationCount = 0;
                bool didConverge = true;
                double time = 0;
                if (test < 0) {
                    const auto start = Clock::now();
                    const auto output = assessRecordingRisk(data.inputs);
                    time = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
                    if (output.rows.size() != n || !output.error.empty() ||
                        std::any_of(output.rows.begin(), output.rows.end(), [](const auto &row) {
                            return row.status != RecordingStatus::Ranked;
                        })) throw std::runtime_error("Ranking correctness check failed");
                } else {
                    cfg.method = groupingMethods[std::size_t(test)];
                    const auto output = clusterRecordings(ranked, cfg);
                    time = output.elapsedMs;
                    requireGrouping(output, n);
                    iterationCount = output.iterations;
                    didConverge = output.converged;
                }
                times.push_back(time);
                iterations = std::max(iterations, iterationCount);
                converged += didConverge;
                prefix(runs) << attempt << ',' << time << ',';
                write(runs, peakBytes());
                runs << iterationCount << ',' << didConverge << ",PASS\n";
            }
            std::sort(times.begin(), times.end());
            const auto mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
            const auto p95 = times[(95 * times.size() + 99) / 100 - 1];
            prefix(summary) << times.size() << ',' << mean << ',' << p95 << ',';
            write(summary, peakBytes());
            summary << iterations << ',' << converged << ",PASS\n";
        }
    }
}

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc < 2 || argc > 4) throw std::invalid_argument("recording_experiment NEW_DIRECTORY [quality|performance|all] [repetitions]");
        const std::string mode = argc >= 3 ? argv[2] : "all";
        const int repetitions = argc == 4 ? std::stoi(argv[3]) : 5;
        if ((mode != "quality" && mode != "performance" && mode != "all") || repetitions < 1 || repetitions > 100) {
            throw std::invalid_argument("Invalid experiment mode or repeat count");
        }
        const fs::path directory = fs::u8path(argv[1]);
        if (!fs::create_directory(directory)) throw std::invalid_argument("Use a fresh output directory");
        file(directory / "configuration.txt") << kRecordingRiskVersion << '\n' << kRecordingGroupingVersion
            << "\nmode=" << mode << "\nrepetitions=" << repetitions << "\nscenario_time_ms=" << simulationMs
            << "\nnoise=uniform_halfwidth\npeak_memory=cumulative_process_max_rss\n";
        if (mode != "performance") quality(directory);
        if (mode != "quality") performance(directory, repetitions);
        std::cout << "Wrote " << directory.u8string() << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#include "monitoring_demo.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace {

using namespace a2::demo;
constexpr Tick evaluatedAt{10000};

Sample observation(std::uint32_t id, std::optional<double> distance, std::optional<double> speed) {
    return {id, distance, speed, std::uint8_t{90}, std::uint8_t{0}, std::uint8_t{0},
            std::uint8_t{0}, Tick{9900}};
}

struct Scenario {
    std::string_view name;
    std::vector<Sample> samples;
};

std::vector<Scenario> makeScenarios() {
    Scenario geometry{"distance_speed", {
        observation(101, 10, 2), observation(102, 90, 18), observation(103, 10, 16),
        observation(104, 50, 16), observation(105, 80, 2), observation(106, 0, 0),
        observation(107, 100, 20), observation(108, 140, 25),
    }};
    Scenario reliability{"reliability", {}};
    for (std::uint32_t id = 201; id <= 206; ++id) {
        reliability.samples.push_back(observation(id, 25, 10));
    }
    reliability.samples[1].quality = std::uint8_t{15};
    reliability.samples[2].lostCount = std::uint8_t{4};
    reliability.samples[3].pointKind = std::uint8_t{1};
    reliability.samples[4].receivedAt = Tick{6400};
    reliability.samples[5].sourceMode = std::uint8_t{1};

    Scenario missing{"missing_invalid", {
        observation(301, 25, 10), observation(302, std::nullopt, 10),
        observation(303, 25, std::nullopt), observation(304, -10, 10),
        observation(305, 25, std::numeric_limits<double>::infinity()),
        observation(306, std::numeric_limits<double>::quiet_NaN(), -1),
        observation(307, std::nullopt, std::nullopt),
        observation(308, 25, 10), observation(308, 30, 12),
    }};
    missing.samples[5].quality = std::uint8_t{101};
    missing.samples[5].receivedAt = Tick{11000};
    missing.samples[6].quality.reset();
    missing.samples[6].receivedAt.reset();
    return {std::move(geometry), std::move(reliability), std::move(missing)};
}

struct Run {
    std::string_view name;
    Config config{};
};

Run withWeights(std::string_view name, double distance, double speed) {
    Run run{name};
    run.config.distanceWeight = distance;
    run.config.speedWeight = speed;
    return run;
}

Run withThresholds(std::string_view name, std::array<double, 3> thresholds) {
    Run run{name};
    run.config.thresholds = thresholds;
    return run;
}

constexpr std::array<std::string_view, 9> featureNames{
    "Used", "ZeroWeight", "MissingValue", "InvalidValue", "MissingReference", "InvalidReference",
    "InvalidConfig", "DuplicateId",
};
constexpr std::array statusNames{"Scored", "PartialFeatures", "NoUsableFeatures", "DuplicateId", "InvalidConfig"};
constexpr std::array levelNames{"Unclassified", "Low", "Medium", "High", "VeryHigh"};
constexpr std::array warningNames{
    "MissingQuality", "InvalidQuality", "LowQuality", "MissingLostCount", "MissedSamples",
    "MissingPointKind", "InvalidPointKind", "EstimatedPoint", "MissingSourceMode",
    "InvalidSourceMode", "MissingReceivedAt", "InvalidTime", "Stale", "IncompleteFeatures", "NoUsableFeatures",
};

template <typename T>
void field(std::ostream& out, const T& value) {
    out << value;
}

void field(std::ostream& out, std::uint8_t value) {
    out << static_cast<unsigned int>(value);
}

void field(std::ostream& out, Tick value) {
    out << value.count();
}

void field(std::ostream& out, double value) {
    if (std::isnan(value)) {
        out << "nan";
    } else if (std::isinf(value)) {
        out << (value > 0 ? "+inf" : "-inf");
    } else {
        out << value;
    }
}

template <typename T>
void field(std::ostream& out, const std::optional<T>& value) {
    if (value) {
        field(out, *value);
    }
}

template <typename First, typename... Rest>
void fields(std::ostream& out, const First& first, const Rest&... rest) {
    field(out, first);
    ((out.put(','), field(out, rest)), ...);
}

void featureFields(std::ostream& out, const Feature& feature) {
    fields(out, feature.raw, featureNames.at(static_cast<std::size_t>(feature.status)),
           feature.normalized, feature.weight, feature.effectiveWeight, feature.points);
}

std::string warningList(const std::vector<Warning>& warnings) {
    std::string result;
    for (Warning warning : warnings) {
        if (!result.empty()) {
            result += '|';
        }
        result += warningNames.at(static_cast<std::size_t>(warning));
    }
    return result;
}

void writeRows(std::ostream& out, const Scenario& scenario, const Run& run, std::string_view listName,
               const std::vector<ThreatAssessmentResult>& results) {
    for (const auto& row : results) {
        const auto available = row.coverage ? std::optional{row.coverage->available} : std::nullopt;
        const auto ratio = row.coverage ? std::optional{row.coverage->ratio()} : std::nullopt;
        fields(out, scenario.name, run.name, row.trackId, row.inputIndex, listName,
               statusNames.at(static_cast<std::size_t>(row.status)), row.riskScore, row.partialScore,
               levelNames.at(static_cast<std::size_t>(row.threatLevel)), row.rank,
               available, FeatureCoverage::required, ratio);
        out.put(',');
        featureFields(out, row.distance);
        out.put(',');
        featureFields(out, row.speed);
        out.put(',');
        const auto& reliability = row.reliability;
        fields(out, reliability.quality, reliability.lostCount, reliability.pointKind,
               reliability.sourceMode, reliability.age, warningList(row.warnings), closingSpeedStatus,
               categoryStatus, categoryStatus, row.algorithmVersion, row.evaluatedAt, Config::calibrationStatus);
        out.put('\n');
    }
}

using Ranks = std::unordered_map<std::uint32_t, std::uint64_t>;

Ranks scoredRanks(const ThreatAssessmentBatchResult& batch) {
    Ranks ranks;
    for (const auto& row : batch.ranked) {
        ranks.emplace(row.trackId, row.rank.value());
    }
    return ranks;
}

struct Stability {
    std::size_t commonCount{};
    std::size_t topK{};
    std::optional<double> overlap;
    std::optional<double> spearman;
    std::optional<std::uint64_t> maxRankShift;
};

Stability compare(const ThreatAssessmentBatchResult& reference, const ThreatAssessmentBatchResult& candidate) {
    const auto referenceRanks = scoredRanks(reference);
    const auto candidateRanks = scoredRanks(candidate);
    Stability result;
    result.topK = std::min({std::size_t{3}, referenceRanks.size(), candidateRanks.size()});

    Ranks commonReferenceRanks;
    std::size_t topIntersection = 0;
    for (const auto& row : reference.ranked) {
        const auto candidateRank = candidateRanks.find(row.trackId);
        if (candidateRank == candidateRanks.end()) {
            continue;
        }
        commonReferenceRanks.emplace(row.trackId, ++result.commonCount);
        if (*row.rank <= result.topK && candidateRank->second <= result.topK) {
            ++topIntersection;
        }
        const auto high = std::max(*row.rank, candidateRank->second);
        const auto low = std::min(*row.rank, candidateRank->second);
        result.maxRankShift = std::max(result.maxRankShift.value_or(0), high - low);
    }
    if (result.topK > 0) {
        result.overlap = static_cast<double>(topIntersection) / static_cast<double>(result.topK);
    }
    if (result.commonCount >= 2) {
        std::size_t rank = 0;
        double squaredDifferences = 0.0;
        for (const auto& row : candidate.ranked) {
            const auto match = commonReferenceRanks.find(row.trackId);
            if (match != commonReferenceRanks.end()) {
                const double difference = static_cast<double>(++rank) - static_cast<double>(match->second);
                squaredDifferences += difference * difference;
            }
        }
        const double n = static_cast<double>(result.commonCount);
        result.spearman = 1.0 - 6.0 * squaredDifferences / (n * (n * n - 1.0));
    }
    return result;
}

void writeSummary(std::ostream& out, const Scenario& scenario, const Run& run,
                  const ThreatAssessmentBatchResult& reference, const ThreatAssessmentBatchResult& batch,
                  std::string_view comparedTo) {
    const auto stability = compare(reference, batch);
    std::array<std::size_t, levelNames.size()> counts{};
    for (const auto& row : batch.ranked) {
        ++counts.at(static_cast<std::size_t>(row.threatLevel));
    }
    const auto unclassified = batch.partial.size() + batch.invalid.size();
    const auto sampleCount = batch.ranked.size() + unclassified;
    const auto partialWithScore = std::count_if(batch.partial.begin(), batch.partial.end(),
        [](const auto& row) { return row.partialScore.has_value(); });
    const auto& config = batch.configuration;
    fields(out, scenario.name, run.name, comparedTo, config.distanceReference, config.speedReference,
           config.distanceWeight, config.speedWeight, config.thresholds[0], config.thresholds[1],
           config.thresholds[2], config.staleAt, config.lowQualityBelow, sampleCount, batch.ranked.size(),
           batch.partial.size(), partialWithScore, batch.invalid.size(), counts[1], counts[2], counts[3],
           counts[4], unclassified, stability.commonCount, stability.topK, stability.overlap,
           stability.spearman, stability.maxRankShift, batch.algorithmVersion, Config::calibrationStatus);
    out.put('\n');
}

void writeRun(std::ostream& rows, std::ostream& summary, const Scenario& scenario, const Run& run,
              const ThreatAssessmentBatchResult& reference, std::string_view referenceName) {
    const auto batch = assess(scenario.samples, run.config, evaluatedAt);
    if (!batch.configErrors.empty()) {
        throw std::runtime_error("Invalid built-in experiment configuration");
    }
    writeRows(rows, scenario, run, "ranked", batch.ranked);
    writeRows(rows, scenario, run, "partial", batch.partial);
    writeRows(rows, scenario, run, "invalid", batch.invalid);
    writeSummary(summary, scenario, run, reference, batch, referenceName);
}

std::ofstream csvFile(const std::filesystem::path& path) {
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(path, std::ios::binary | std::ios::trunc);
    out.imbue(std::locale::classic());
    out << std::setprecision(12);
    return out;
}

void experiment(const std::filesystem::path& destination) {
    std::filesystem::create_directories(destination);
    if (std::filesystem::exists(destination / "scores.csv") ||
        std::filesystem::exists(destination / "summary.csv")) {
        throw std::runtime_error("Choose a new output directory to preserve the existing CSV files");
    }
    auto rows = csvFile(destination / "scores.csv");
    auto summary = csvFile(destination / "summary.csv");
    rows << "scenario,run,sample_id,input_index,result_list,status,risk_score,partial_score,level,rank,"
            "available_features,required_features,feature_coverage,"
            "distance,distance_status,distance_normalized,distance_weight,distance_effective_weight,distance_points,"
            "speed,speed_status,speed_normalized,speed_weight,speed_effective_weight,speed_points,"
            "quality,lost_count,point_kind,source_mode,age_ms,warnings,closing_speed_status,"
            "target_type_status,target_size_status,version,evaluated_at_ms,calibration_status\n";
    summary << "scenario,run,compared_to,distance_reference,speed_reference,distance_weight,speed_weight,"
               "medium_at,high_at,very_high_at,stale_at_ms,low_quality_below,samples,ranked,"
               "partial,partial_with_score,invalid,low,medium,high,very_high,unclassified,"
               "common_count,top_k,top_k_overlap,spearman,max_rank_shift,version,calibration_status\n";

    const Run equal{"equal"};
    const std::array runs{
        withWeights("distance_only", 1, 0), withWeights("speed_only", 0, 1), equal,
        withWeights("distance_4_to_1", 4, 1), withWeights("distance_2_to_1", 2, 1),
        withWeights("speed_1_to_2", 1, 2), withWeights("speed_1_to_4", 1, 4),
        withThresholds("thresholds_20_40_60", {20, 40, 60}),
        withThresholds("thresholds_45_70_90", {45, 70, 90}),
    };
    for (const auto& scenario : makeScenarios()) {
        const auto reference = assess(scenario.samples, equal.config, evaluatedAt);
        for (const auto& run : runs) {
            writeRun(rows, summary, scenario, run, reference, equal.name);
        }
    }

    const Scenario complete{"ablation", {
        observation(401, 10, 2), observation(402, 80, 16), observation(403, 25, 10),
    }};
    const Run full{"complete"};
    const auto reference = assess(complete.samples, full.config, evaluatedAt);
    writeRun(rows, summary, complete, full, reference, full.name);
    for (std::string_view name : {"no_distance", "no_speed", "no_features"}) {
        Scenario masked = complete;
        for (auto& sample : masked.samples) {
            if (name != "no_speed") {
                sample.distance.reset();
            }
            if (name != "no_distance") {
                sample.speed.reset();
            }
        }
        writeRun(rows, summary, masked, Run{name}, reference, full.name);
    }

    rows.close();
    summary.close();
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: a2_experiments OUTPUT_DIRECTORY\n";
        return 2;
    }
    try {
        experiment(argv[1]);
        std::cout << Config::calibrationStatus << "\nWrote scores.csv and summary.csv to " << argv[1] << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "A2 experiment failed: " << error.what() << '\n';
        return 1;
    }
}

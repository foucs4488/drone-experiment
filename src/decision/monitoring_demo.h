#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace a2::demo {

// These types describe built-in classroom samples and their virtual clock.
using Tick = std::chrono::milliseconds;
inline constexpr std::string_view version = "a2-monitoring-demo-2.0";
inline constexpr std::string_view closingSpeedStatus = "DisabledUnconfirmedHeadingReference";
inline constexpr std::string_view categoryStatus = "DisabledUnconfiguredCategoryPrior";

struct Sample {
    std::uint32_t id{};
    std::optional<double> distance;
    std::optional<double> speed;
    std::optional<std::uint8_t> quality;
    std::optional<std::uint8_t> lostCount;
    std::optional<std::uint8_t> pointKind; // 0 observed, 1 estimated
    std::optional<std::uint8_t> sourceMode; // 0 generated, 1 replayed
    std::optional<Tick> receivedAt;
};

struct Config {
    // These weights and thresholds are for classroom simulation display only.
    // They have not been calibrated against real data.
    static constexpr std::string_view calibrationStatus = "CourseSimulationDisplayUncalibrated";

    // References are in synthetic scene units. Missing or invalid references
    // make the corresponding feature unavailable on its own.
    std::optional<double> distanceReference{100.0};
    std::optional<double> speedReference{20.0};
    double distanceWeight{1.0};
    double speedWeight{1.0};
    std::array<double, 3> thresholds{30.0, 55.0, 75.0};
    Tick staleAt{3000};
    std::uint8_t lowQualityBelow{50};
};

enum class FeatureStatus {
    Used, ZeroWeight, MissingValue, InvalidValue, MissingReference, InvalidReference,
    InvalidConfig, DuplicateId
};

struct Feature {
    FeatureStatus status{FeatureStatus::MissingValue};
    std::optional<double> raw;
    double weight{};
    std::optional<double> normalized;
    std::optional<double> effectiveWeight;
    std::optional<double> points;
};

enum class Level { Unclassified, Low, Medium, High, VeryHigh };
enum class Status { Scored, PartialFeatures, NoUsableFeatures, DuplicateId, InvalidConfig };
enum class ConfigError { Weights, Thresholds, StaleAt, LowQualityBelow };
enum class Warning {
    MissingQuality, InvalidQuality, LowQuality, MissingLostCount, MissedSamples,
    MissingPointKind, InvalidPointKind, EstimatedPoint, MissingSourceMode,
    InvalidSourceMode, MissingReceivedAt, InvalidTime, Stale, IncompleteFeatures, NoUsableFeatures
};

struct Reliability {
    std::optional<std::uint8_t> quality;
    std::optional<std::uint8_t> lostCount;
    std::optional<std::uint8_t> pointKind;
    std::optional<std::uint8_t> sourceMode;
    std::optional<Tick> age;
};

struct FeatureCoverage {
    static constexpr std::uint8_t required = 2;
    std::uint8_t available{};

    double ratio() const noexcept { return static_cast<double>(available) / required; }
};

// Result for one synthetic sample. trackId comes from the offline fixture ID.
struct ThreatAssessmentResult {
    std::uint32_t trackId{};
    std::size_t inputIndex{};
    Status status{Status::NoUsableFeatures};
    std::optional<double> riskScore;    // Only present for complete, ranked results.
    std::optional<double> partialScore; // Diagnostic only. Never used for ranking or grading.
    Level threatLevel{Level::Unclassified};
    std::optional<std::uint64_t> rank;
    std::optional<FeatureCoverage> coverage;
    Feature distance;
    Feature speed;
    Reliability reliability;
    std::vector<Warning> warnings;
    std::string_view algorithmVersion{version};
    Tick evaluatedAt{};
};

struct ThreatAssessmentBatchResult {
    std::string_view algorithmVersion{version};
    Tick evaluatedAt{};
    Config configuration;
    std::vector<ConfigError> configErrors;
    std::vector<ThreatAssessmentResult> ranked;
    std::vector<ThreatAssessmentResult> partial;
    std::vector<ThreatAssessmentResult> invalid;
};

// Assess offline fixture snapshots at an explicit virtual time. Only rows with
// both required features and a computable score receive a one-based rank.
// Partial and invalid rows are retained in input order for inspection.
ThreatAssessmentBatchResult assess(const std::vector<Sample>& samples, const Config& config,
                                   Tick evaluatedAt);

} // namespace a2::demo

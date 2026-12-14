#pragma once

#include "decision/simulation_review.h"

#include <array>
#include <string_view>

namespace radar::course {

inline constexpr auto kRecordingRiskVersion = "synthetic-recording-risk/1";
inline constexpr std::size_t kRecordingFeatures = 3;
using RecordingValues = std::array<double, kRecordingFeatures>;

// The three channels belong to a fictional recorder in the classroom exercise.
struct RecordingSignals {
    std::array<std::optional<double>, kRecordingFeatures> values; // normalized [0, 1]
};

struct RecordingContext {
    std::uint32_t seed = 42;
    double sensorNoise = 0.08; // uniform half-width in normalized units
};

struct RecordingTruth {
    std::uint16_t id;
    unsigned failedWrites; // next 32 independently simulated archive writes
};

RecordingSignals recordingSignals(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs);
RecordingTruth recordingTruth(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs);

struct RecordingRiskInput {
    ObservationReview observation;
    RecordingSignals features;
};

struct RecordingRiskConfig {
    RecordingValues weights{1, 1, 1};
    std::array<bool, kRecordingFeatures> higherMeansRisk{true, true, true};
};

enum class RecordingMethod { Rule, Wsm, Topsis };
inline constexpr std::size_t kRecordingMethods = 3;
enum class RecordingStatus { Ranked, InvalidObservation, Duplicate, MissingSignal, InvalidSignal };

struct RecordingScore {
    double index = 0;
    std::size_t rank = 0;
    // Rule and WSM use additive score points. TOPSIS uses squared ideal distances.
    RecordingValues contributions{};
    RecordingValues distanceFromBestSquared{};
    RecordingValues distanceFromWorstSquared{};
};

struct RecordingRiskRow {
    std::uint16_t id = 0;
    RecordingStatus status = RecordingStatus::InvalidObservation;
    ObservationStatus observationStatus = ObservationStatus::InvalidFields;
    std::optional<double> credibility;
    std::optional<std::int64_t> ageMs;
    std::uint8_t quality = 0;
    std::uint8_t lostCount = 0;
    bool extrapolated = false;
    double completeness = 0;
    RecordingSignals features;
    RecordingValues oriented{};
    std::array<RecordingScore, kRecordingMethods> scores;

    const RecordingScore &score(RecordingMethod method) const {
        return scores[static_cast<std::size_t>(method)];
    }
};

struct RecordingRiskBatch {
    std::vector<RecordingRiskRow> rows; // increasing ID, independently ranked by all three methods
    std::string_view error;
};

RecordingRiskBatch assessRecordingRisk(const std::vector<RecordingRiskInput> &inputs,
                                       const RecordingRiskConfig &config = {});

} // namespace radar::course

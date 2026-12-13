#pragma once

#include "models/target_track.h"
#include "simulation/scenario.h"
#include "simulation/target_lifecycle.h"

#include <cstddef>
#include <optional>

namespace radar::course {

inline constexpr const char *kReviewVersion = "course-observation-review/1";
inline constexpr int kMaxReviewTargets = 32;
inline constexpr std::int64_t kReviewStepMs = 500;

struct SimulatedReviewFrame {
    std::int64_t elapsedMs = 0;
    std::int64_t evaluatedAtMs = 1;
    std::vector<drone::TargetTrack> tracks;
    std::vector<std::uint16_t> expiredIds;
};

// In-process scenario generator. UI callers receive frames only from this source.
class ReviewScenario {
public:
    ReviewScenario(drone::ScenarioKind kind, std::uint32_t seed, int targetCount);
    std::optional<SimulatedReviewFrame> next();
    double horizontalRangeM() const { return scenario_.detectionRangeM; }

private:
    drone::Scenario scenario_;
    drone::TargetLifecycle lifecycle_;
    std::vector<std::uint16_t> expiredIds_;
    std::int64_t elapsedMs_ = 0;
};

enum class ObservationStatus {
    Valid,
    Expired,
    InvalidTime,
    InvalidFields,
    DuplicateId,
};

struct ObservationReview {
    drone::TargetTrack track;
    ObservationStatus status = ObservationStatus::InvalidFields;
    std::optional<std::int64_t> ageMs;
    std::optional<std::size_t> rank;
    bool lowQuality = false;
    bool missingFrames = false;
    bool extrapolated = false;
    // Work to inspect observation quality, in checklist items.
    int reviewItems() const { return 1 + lowQuality + missingFrames + extrapolated; }
};

struct ReviewBatch {
    std::int64_t evaluatedAtMs = 0;
    std::vector<ObservationReview> observations;
    std::size_t rankedCount = 0;
    std::size_t expiredCount = 0;
};

ReviewBatch reviewObservations(const SimulatedReviewFrame &frame, std::int64_t maxAgeMs);

} // namespace radar::course

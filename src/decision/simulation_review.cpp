#include "decision/simulation_review.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace radar::course {
namespace {

drone::Scenario makeScenario(drone::ScenarioKind kind, std::uint32_t seed, int count) {
    if (count < 1 || count > kMaxReviewTargets) throw std::invalid_argument("course review target count");
    drone::ScenarioConfig config;
    config.kind = kind;
    config.seed = seed;
    config.targetCount = count;
    config.durationSeconds = 120.0;
    config.samplePeriodSeconds = kReviewStepMs / 1000.0;
    return drone::makeScenario(config);
}

drone::LifecycleConfig lifecycleConfig(const drone::Scenario &scenario) {
    drone::LifecycleConfig config;
    config.detectionRangeM = scenario.detectionRangeM;
    config.seed = scenario.seed;
    config.missProbability = 0.12; // Fixed simulated data-loss exercise.
    return config;
}

bool validFields(const drone::TargetTrack &track) {
    if (track.trackId == 0 || track.quality > 100 ||
        !std::isfinite(track.distance) || track.distance < 0 ||
        !std::isfinite(track.speed) || track.speed < 0 ||
        !std::isfinite(track.azimuth) || track.azimuth < 0 || track.azimuth > 360 ||
        !std::isfinite(track.elevation) || std::abs(track.elevation) > 90) return false;
    switch (track.trackPointType) {
    case drone::TrackPointType::Detected:
    case drone::TrackPointType::Extrapolated:
        break;
    default:
        return false;
    }
    switch (track.trackType) {
    case drone::TrackType::Simulated:
    case drone::TrackType::Search:
    case drone::TrackType::Tracking:
        return true;
    default:
        return false;
    }
}

} // namespace

ReviewScenario::ReviewScenario(drone::ScenarioKind kind, std::uint32_t seed, int targetCount)
    : scenario_(makeScenario(kind, seed, targetCount)), lifecycle_(lifecycleConfig(scenario_)) {}

std::optional<SimulatedReviewFrame> ReviewScenario::next() {
    const double seconds = elapsedMs_ / 1000.0;
    if (seconds > scenario_.durationSeconds) return std::nullopt;

    SimulatedReviewFrame frame;
    frame.elapsedMs = elapsedMs_;
    frame.evaluatedAtMs = 1 + elapsedMs_;
    auto update = lifecycle_.update(scenario_.targets, scenario_.radar, seconds, frame.evaluatedAtMs);
    for (const auto &event : update.events) {
        switch (event.kind) {
        case drone::TrackEventKind::Expired:
            expiredIds_.push_back(event.trackId);
            break;
        case drone::TrackEventKind::Added:
        case drone::TrackEventKind::Updated:
        case drone::TrackEventKind::Removed:
            expiredIds_.erase(std::remove(expiredIds_.begin(), expiredIds_.end(), event.trackId),
                              expiredIds_.end());
            break;
        case drone::TrackEventKind::Lost:
            break;
        }
    }
    frame.tracks = std::move(update.tracks);
    frame.expiredIds = expiredIds_;
    elapsedMs_ += kReviewStepMs;
    return frame;
}

ReviewBatch reviewObservations(const SimulatedReviewFrame &frame, std::int64_t maxAgeMs) {
    std::map<std::uint16_t, std::size_t> counts;
    for (const auto &track : frame.tracks) ++counts[track.trackId];

    ReviewBatch batch;
    batch.evaluatedAtMs = frame.evaluatedAtMs;
    batch.observations.reserve(frame.tracks.size());
    for (const auto &track : frame.tracks) {
        ObservationReview entry;
        entry.track = track;
        entry.lowQuality = track.quality < 50;
        entry.missingFrames = track.lostCount != 0;
        entry.extrapolated = track.trackPointType == drone::TrackPointType::Extrapolated;
        const bool timeValid = maxAgeMs > 0 && track.receivedAtMs > 0 &&
                               track.receivedAtMs <= frame.evaluatedAtMs;
        if (timeValid) entry.ageMs = frame.evaluatedAtMs - track.receivedAtMs;
        if (counts.at(track.trackId) > 1) {
            entry.status = ObservationStatus::DuplicateId;
        } else if (!validFields(track)) {
            entry.status = ObservationStatus::InvalidFields;
        } else if (!timeValid) {
            entry.status = ObservationStatus::InvalidTime;
        } else if (*entry.ageMs >= maxAgeMs ||
                   std::find(frame.expiredIds.begin(), frame.expiredIds.end(), track.trackId) != frame.expiredIds.end()) {
            entry.status = ObservationStatus::Expired;
            ++batch.expiredCount;
        } else {
            entry.status = ObservationStatus::Valid;
        }
        batch.observations.push_back(entry);
    }
    std::stable_sort(batch.observations.begin(), batch.observations.end(),
        [](const ObservationReview &a, const ObservationReview &b) {
            const bool validA = a.status == ObservationStatus::Valid;
            const bool validB = b.status == ObservationStatus::Valid;
            if (validA != validB) return validA;
            if (validA && a.reviewItems() != b.reviewItems()) return a.reviewItems() > b.reviewItems();
            return a.track.trackId < b.track.trackId;
        });
    for (auto &entry : batch.observations) {
        if (entry.status != ObservationStatus::Valid) break;
        entry.rank = ++batch.rankedCount;
    }
    return batch;
}

} // namespace radar::course

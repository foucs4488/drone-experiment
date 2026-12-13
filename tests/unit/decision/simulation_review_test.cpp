#include "decision/simulation_review.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main() {
    using namespace radar::course;
    SimulatedReviewFrame frame;
    frame.evaluatedAtMs = 13010;
    CHECK(reviewObservations(frame, 13000).observations.empty());
    const auto track = [](std::uint16_t id) {
        drone::TargetTrack t;
        t.trackId = id;
        t.receivedAtMs = 13010;
        t.longitude = 42.0;
        t.azimuth = 360;
        t.elevation = -90;
        return t;
    };
    const auto valid = track(4);
    auto concern = track(2);
    concern.quality = 30;
    concern.lostCount = 2;
    concern.trackPointType = drone::TrackPointType::Extrapolated;
    auto stale = track(3);
    stale.receivedAtMs = 10;
    auto lateTimestamp = track(5);
    lateTimestamp.receivedAtMs += 1;
    auto absentTimestamp = track(6);
    absentTimestamp.receivedAtMs = 0;
    auto corrupt = track(7);
    corrupt.speed = std::numeric_limits<float>::quiet_NaN();
    auto huge = track(8);
    huge.distance = std::numeric_limits<float>::max();
    auto nonfinite = track(9);
    nonfinite.distance = std::numeric_limits<float>::infinity();

    frame.tracks = {track(10), stale, valid, concern, lateTimestamp, absentTimestamp, corrupt,
                    huge, nonfinite, track(11), track(11), track(12)};
    frame.expiredIds = {12};
    const auto review = reviewObservations(frame, 13000);
    CHECK(review.rankedCount == 4 && review.expiredCount == 2);
    CHECK(review.observations[0].track.trackId == 2 && review.observations[0].rank == 1);
    CHECK(review.observations[0].reviewItems() == 4);
    CHECK(review.observations[1].track.trackId == 4 && review.observations[1].track.distance == 0);
    CHECK(review.observations[1].track.longitude == 42.0 && review.observations[1].track.azimuth == 360);
    CHECK(review.observations[2].track.trackId == 8 && review.observations[2].reviewItems() == 1);
    CHECK(review.observations[4].status == ObservationStatus::Expired && review.observations[4].ageMs == 13000);
    CHECK(review.observations[5].status == ObservationStatus::InvalidTime && !review.observations[5].ageMs);
    CHECK(review.observations[6].status == ObservationStatus::InvalidTime && !review.observations[6].ageMs);
    CHECK(review.observations[7].status == ObservationStatus::InvalidFields);
    CHECK(review.observations[8].status == ObservationStatus::InvalidFields);
    CHECK(review.observations[9].status == ObservationStatus::DuplicateId && !review.observations[9].rank);
    CHECK(review.observations[10].status == ObservationStatus::DuplicateId);
    CHECK(review.observations[11].status == ObservationStatus::Expired);
    CHECK(reviewObservations(frame, 0).rankedCount == 0);
    CHECK(reviewObservations({0, 13010, {valid}, {}}, 13000).rankedCount == 1);

    std::reverse(frame.tracks.begin(), frame.tracks.end());
    const auto reversed = reviewObservations(frame, 13000);
    for (std::size_t i = 0; i < review.rankedCount; ++i)
        CHECK(review.observations[i].track.trackId == reversed.observations[i].track.trackId);

    ReviewScenario first(drone::ScenarioKind::Crossing, 42, 8);
    ReviewScenario second(drone::ScenarioKind::Crossing, 42, 8);
    bool sawMissing = false, sawExpired = false, sawRemoved = false;
    for (int step = 0; step < 241; ++step) {
        const auto a = first.next();
        const auto b = second.next();
        CHECK(a && b && a->elapsedMs == step * kReviewStepMs && a->evaluatedAtMs == a->elapsedMs + 1);
        CHECK(a->tracks.size() == b->tracks.size() && a->expiredIds == b->expiredIds);
        for (std::size_t i = 0; i < a->tracks.size(); ++i) {
            CHECK(a->tracks[i].trackId == b->tracks[i].trackId);
            CHECK(a->tracks[i].distance == b->tracks[i].distance);
            CHECK(a->tracks[i].quality == b->tracks[i].quality);
            sawMissing |= a->tracks[i].lostCount > 0;
        }
        sawExpired |= !a->expiredIds.empty();
    }
    ReviewScenario entering(drone::ScenarioKind::InOutRange, 42, 8);
    std::size_t previousCount = 0;
    while (const auto next = entering.next()) {
        sawRemoved |= next->tracks.size() < previousCount;
        previousCount = next->tracks.size();
    }
    CHECK(sawMissing && sawExpired && sawRemoved && !first.next() && !second.next());
    try {
        ReviewScenario invalid(drone::ScenarioKind::Crossing, 42, kMaxReviewTargets + 1);
        CHECK(false);
    } catch (const std::invalid_argument &) {
    }
    std::cout << "PASS observation bounds, real TargetTrack field retention, clock, duplicates, lifecycle and seed\n";
    return 0;
}

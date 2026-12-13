#include "decision/review_grouping.h"

#include <algorithm>
#include <iostream>
#include <set>

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main() {
    using namespace radar::course;
    SimulatedReviewFrame frame;
    frame.evaluatedAtMs = 1;
    const auto empty = groupReviewWork(reviewObservations(frame, 1000), {2, 3});
    CHECK(empty.error == GroupingError::None && empty.groups.size() == 2 && empty.groups[0].memberIds.empty());
    for (std::uint16_t id = 1; id <= 4; ++id) {
        drone::TargetTrack track;
        track.trackId = id;
        track.receivedAtMs = 1;
        frame.tracks.push_back(track);
    }
    frame.tracks.back().lostCount = 2;
    frame.tracks.back().quality = 20;
    frame.tracks.back().trackPointType = drone::TrackPointType::Extrapolated;
    auto single = frame;
    single.tracks.resize(1);
    const auto one = groupReviewWork(reviewObservations(single, 1000), {kMaxReviewTargets, 1});
    CHECK(one.groups.size() == kMaxReviewTargets && one.groups.front().memberIds.size() == 1);

    const auto review = reviewObservations(frame, 1000);
    const auto result = groupReviewWork(review, {2, 2});
    CHECK(result.error == GroupingError::None && result.evaluatedAtMs == frame.evaluatedAtMs);
    CHECK(result.groups[0].id == 1 && result.groups[1].id == 2);
    CHECK(result.groups[0].reviewItems == 5 && result.groups[1].reviewItems == 2);
    CHECK(result.groups[0].memberIds == (std::vector<std::uint16_t>{4, 3}));
    CHECK(result.groups[1].memberIds == (std::vector<std::uint16_t>{1, 2}));
    CHECK(groupReviewWork(review, {1, 3}).error == GroupingError::InsufficientCapacity);
    CHECK(groupReviewWork(review, {0, 1}).error == GroupingError::InvalidConfiguration);
    CHECK(groupReviewWork(review, {1, -1}).error == GroupingError::InvalidConfiguration);
    CHECK(groupReviewWork(review, {kMaxReviewTargets + 1, 1}).error == GroupingError::InvalidConfiguration);

    std::reverse(frame.tracks.begin(), frame.tracks.end());
    const auto reordered = groupReviewWork(reviewObservations(frame, 1000), {2, 2});
    for (std::size_t i = 0; i < result.groups.size(); ++i)
        CHECK(reordered.groups[i].memberIds == result.groups[i].memberIds);
    std::set<std::uint16_t> ids;
    for (const auto &group : result.groups) {
        CHECK(group.memberIds.size() <= 2);
        for (auto id : group.memberIds) CHECK(ids.insert(id).second);
    }
    CHECK(ids.size() == review.rankedCount);

    frame.tracks.push_back(frame.tracks.front());
    frame.expiredIds = {3};
    auto incomplete = reviewObservations(frame, 1000);
    incomplete.observations.front().rank.reset();
    const auto rejected = groupReviewWork(incomplete, {2, 2});
    CHECK(rejected.excluded.size() == 4 && rejected.groups.size() == 2);
    CHECK(rejected.groups.front().memberIds == (std::vector<std::uint16_t>{2}));
    CHECK(std::count_if(rejected.excluded.begin(), rejected.excluded.end(), [](const auto &entry) {
        return entry.status == ObservationStatus::DuplicateId;
    }) == 2);
    std::cout << "PASS empty, limits, capacity, unique assignments, exclusions and deterministic balancing\n";
    return 0;
}

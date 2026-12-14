#include "decision/recording_metrics.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace radar::course;

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

RecordingRiskInput input(std::uint16_t id, double a, double b, double c) {
    RecordingRiskInput item;
    item.observation.track.trackId = id;
    item.observation.status = ObservationStatus::Valid;
    item.observation.ageMs = 0;
    item.features.values = {a, b, c};
    return item;
}

void scores() {
    const auto empty = assessRecordingRisk({});
    check(empty.error.empty() && empty.rows.empty(), "empty input");
    const auto single = assessRecordingRisk({input(1, 0.8, 0.7, 0.2)});
    check(std::abs(single.rows[0].score(RecordingMethod::Wsm).index - 100 * 1.7 / 3) < 1e-12,
          "single WSM");
    check(single.rows[0].score(RecordingMethod::Topsis).index == 50, "undefined ideals are neutral");
    check(single.rows[0].score(RecordingMethod::Rule).rank == 1, "singleton rank");
    const auto data = std::vector{input(3, 1, 1, 1), input(1, 0, 0, 0), input(2, 1, 1, 1)};
    const auto batch = assessRecordingRisk(data);
    for (const auto method : {RecordingMethod::Rule, RecordingMethod::Wsm, RecordingMethod::Topsis}) {
        check(batch.rows[0].score(method).rank == 3, "bottom rank");
        check(batch.rows[1].score(method).rank == 1 && batch.rows[2].score(method).rank == 2, "ID tie");
    }
    RecordingRiskConfig cost;
    cost.weights = {1, 0, 0};
    cost.higherMeansRisk[0] = false;
    check(assessRecordingRisk(data, cost).rows[0].score(RecordingMethod::Topsis).index == 100,
          "TOPSIS cost direction");
    for (const auto weight : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()}) {
        RecordingRiskConfig bad;
        bad.weights = {weight, 0, 0};
        check(!assessRecordingRisk(data, bad).error.empty(), "reject invalid weights");
    }
    const auto equal = assessRecordingRisk({input(5, 0, 0, 0), input(4, 0, 0, 0)});
    check(equal.rows[0].score(RecordingMethod::Topsis).index == 50 &&
          equal.rows[0].score(RecordingMethod::Topsis).rank == 1, "zero columns and complete tie");
}

void observations() {
    SimulatedReviewFrame frame;
    frame.evaluatedAtMs = 3001;
    frame.expiredIds = {2};
    for (std::uint16_t id = 1; id <= 10; ++id) {
        auto &track = frame.tracks.emplace_back();
        track.trackId = id;
        track.receivedAtMs = frame.evaluatedAtMs;
    }
    frame.tracks[2].receivedAtMs = -1;
    frame.tracks[3].distance = -1;
    frame.tracks[4].quality = 20;
    frame.tracks[4].lostCount = 3;
    frame.tracks[4].trackPointType = drone::TrackPointType::Extrapolated;
    frame.tracks.push_back(frame.tracks.back());
    std::vector<RecordingRiskInput> data;
    for (const auto &observation : reviewObservations(frame, 3000).observations) {
        auto &entry = data.emplace_back(RecordingRiskInput{observation, {{0.2, 0.4, 0.6}}});
        switch (observation.track.trackId) {
        case 6: entry.features.values[0] = std::nullopt; break;
        case 7: entry.features.values[0] = std::numeric_limits<double>::quiet_NaN(); break;
        case 8: entry.features.values[0] = std::numeric_limits<double>::infinity(); break;
        case 9: entry.features.values[0] = -0.1; break;
        default: break;
        }
    }
    const auto batch = assessRecordingRisk(data);
    check(batch.rows[1].observationStatus == ObservationStatus::Expired, "expired");
    check(batch.rows[2].observationStatus == ObservationStatus::InvalidTime, "negative time");
    check(batch.rows[3].observationStatus == ObservationStatus::InvalidFields, "negative distance");
    check(batch.rows[0].score(RecordingMethod::Wsm).index ==
          batch.rows[4].score(RecordingMethod::Wsm).index, "credibility stays independent");
    check(batch.rows[0].credibility > batch.rows[4].credibility && batch.rows[4].extrapolated,
          "extrapolated and lossy credibility");
    check(batch.rows[5].status == RecordingStatus::MissingSignal, "missing active signal");
    check(batch.rows[6].status == RecordingStatus::InvalidSignal &&
          batch.rows[7].status == RecordingStatus::InvalidSignal &&
          batch.rows[8].status == RecordingStatus::InvalidSignal, "non-finite and negative features");
    check(batch.rows[9].status == RecordingStatus::Duplicate &&
          batch.rows[10].status == RecordingStatus::Duplicate, "reject all occurrences");
    RecordingRiskConfig ablated;
    ablated.weights[0] = 0;
    check(assessRecordingRisk(data, ablated).rows[5].status == RecordingStatus::Ranked,
          "missing disabled feature");
}

void metricsAndScale() {
    const auto batch = assessRecordingRisk({input(1, 0, 0, 0), input(2, 0.5, 0.5, 0.5), input(3, 1, 1, 1)});
    const auto perfect = evaluateRecordingRisk(batch, RecordingMethod::Wsm, {{1, 0}, {2, 1}, {3, 2}}, 2);
    check(perfect.compared == 3 && perfect.spearman == 1 && perfect.kendallTauB == 1 &&
          perfect.ndcg == 1 && perfect.topKOverlap == 1, "perfect ranking metrics");
    const auto reversed = evaluateRecordingRisk(batch, RecordingMethod::Wsm, {{1, 2}, {2, 1}, {3, 0}}, 1);
    check(reversed.spearman == -1 && reversed.kendallTauB == -1 && reversed.ndcg == 0 &&
          reversed.topKOverlap == 0, "reversed ranking metrics");
    const auto tied = evaluateRecordingRisk(batch, RecordingMethod::Wsm, {{1, 0}, {2, 0}, {3, 0}}, 2);
    check(!tied.spearman && !tied.kendallTauB && !tied.ndcg, "undefined metrics remain missing");
    check(recordingTruth({42, 0}, 6, 1000).failedWrites ==
          recordingTruth({42, 1}, 6, 1000).failedWrites, "noise does not affect independent truth");
    std::vector<RecordingRiskInput> many;
    for (std::uint16_t id = 1; id <= 10000; ++id) {
        auto row = input(id, 0, 0, 0);
        row.features = recordingSignals({}, id, 2000);
        many.push_back(row);
    }
    const auto first = assessRecordingRisk(many);
    std::reverse(many.begin(), many.end());
    const auto second = assessRecordingRisk(many);
    check(first.rows.size() == 10000 && second.rows.size() == first.rows.size(), "large input");
    for (std::size_t i = 0; i < first.rows.size(); ++i) {
        check(first.rows[i].score(RecordingMethod::Topsis).rank ==
              second.rows[i].score(RecordingMethod::Topsis).rank, "input order independence");
    }
}
} // namespace

int main() {
    try {
        scores();
        observations();
        metricsAndScale();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

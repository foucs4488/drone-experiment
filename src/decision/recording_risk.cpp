#include "decision/recording_risk.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>

namespace radar::course {
namespace {

constexpr double kThreshold = 0.65;

double unit(std::mt19937 &random) {
    return static_cast<double>(random()) / 4294967296.0;
}

std::mt19937 stream(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs,
                    std::uint32_t domain) {
    if (id == 0 || elapsedMs < 0 || !std::isfinite(context.sensorNoise) ||
        context.sensorNoise < 0 || context.sensorNoise > 1) {
        throw std::invalid_argument("invalid fictional recorder context");
    }
    const auto step = static_cast<std::uint64_t>(elapsedMs / 2000);
    std::seed_seq key{context.seed, static_cast<std::uint32_t>(id),
                      static_cast<std::uint32_t>(step), static_cast<std::uint32_t>(step >> 32), domain};
    return std::mt19937(key);
}

RecordingValues conditions(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs) {
    auto random = stream(context, id, elapsedMs, 0);
    return {unit(random), unit(random), unit(random)};
}

} // namespace

RecordingSignals recordingSignals(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs) {
    const auto environment = conditions(context, id, elapsedMs);
    auto random = stream(context, id, elapsedMs, 1);
    RecordingSignals result;
    for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
        result.values[j] = std::clamp(environment[j] + (2 * unit(random) - 1) * context.sensorNoise,
                                      0.0, 1.0);
    }
    return result;
}

RecordingTruth recordingTruth(RecordingContext context, std::uint16_t id, std::int64_t elapsedMs) {
    const auto environment = conditions(context, id, elapsedMs);
    auto random = stream(context, id, elapsedMs, 2);
    RecordingTruth truth{id, 0};
    for (int write = 0; write < 32; ++write) {
        const bool schedulerMiss = unit(random) < 0.50 * environment[0] * environment[0];
        const bool queueFull = unit(random) < 0.55 * environment[1];
        const bool retriesExhausted = unit(random) < 0.30 * environment[2];
        truth.failedWrites += schedulerMiss || queueFull || retriesExhausted;
    }
    return truth;
}

RecordingRiskBatch assessRecordingRisk(const std::vector<RecordingRiskInput> &inputs,
                                       const RecordingRiskConfig &config) {
    RecordingRiskBatch result;
    double maxWeight = 0;
    for (const auto weight : config.weights) {
        if (!std::isfinite(weight) || weight < 0) {
            result.error = "weights must be finite and nonnegative";
            return result;
        }
        maxWeight = std::max(maxWeight, weight);
    }
    if (maxWeight == 0) {
        result.error = "at least one weight must be positive";
        return result;
    }
    RecordingValues weights = config.weights;
    for (auto &weight : weights) weight /= maxWeight;
    const auto total = std::accumulate(weights.begin(), weights.end(), 0.0);
    for (auto &weight : weights) weight /= total;

    std::vector<const RecordingRiskInput *> sorted;
    sorted.reserve(inputs.size());
    for (const auto &input : inputs) sorted.push_back(&input);
    const auto id = [](const RecordingRiskInput *input) { return input->observation.track.trackId; };
    std::stable_sort(sorted.begin(), sorted.end(), [&](auto a, auto b) { return id(a) < id(b); });

    RecordingValues normSquared{};
    result.rows.reserve(sorted.size());
    std::vector<std::size_t> ranked;
    for (std::size_t i = 0; i < sorted.size(); ++i) {
        const auto &input = *sorted[i];
        const auto &observation = input.observation;
        auto &row = result.rows.emplace_back();
        row.id = id(&input);
        row.observationStatus = observation.status;
        row.features = input.features;
        row.ageMs = observation.ageMs;
        row.quality = observation.track.quality;
        row.lostCount = observation.track.lostCount;
        row.extrapolated = observation.extrapolated;
        bool missing = false;
        bool invalid = false;
        std::size_t present = 0;
        for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
            const auto value = row.features.values[j];
            if (value && std::isfinite(*value) && *value >= 0 && *value <= 1) {
                ++present;
                row.oriented[j] = config.higherMeansRisk[j] ? *value : 1 - *value;
            } else if (config.weights[j] > 0) {
                missing |= !value.has_value();
                invalid |= value.has_value();
            }
        }
        row.completeness = double(present) / kRecordingFeatures;
        if (row.ageMs && *row.ageMs >= 0 && row.quality <= 100) {
            const double freshness = std::max(0.0, 1.0 - double(*row.ageMs) / 3000.0);
            row.credibility = 20 * (freshness + row.quality / 100.0 + 1.0 / (1.0 + row.lostCount)
                                   + (row.extrapolated ? 0.0 : 1.0) + row.completeness);
        }
        if ((i != 0 && id(sorted[i - 1]) == row.id) ||
            (i + 1 < sorted.size() && id(sorted[i + 1]) == row.id)) {
            row.status = RecordingStatus::Duplicate;
        } else if (row.id == 0 || observation.status != ObservationStatus::Valid) {
            row.status = RecordingStatus::InvalidObservation;
        } else if (invalid || missing) {
            row.status = invalid ? RecordingStatus::InvalidSignal : RecordingStatus::MissingSignal;
        } else {
            row.status = RecordingStatus::Ranked;
            ranked.push_back(i);
            for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
                normSquared[j] += row.oriented[j] * row.oriented[j];
            }
        }
    }

    RecordingValues best{};
    RecordingValues worst;
    worst.fill(std::numeric_limits<double>::infinity());
    RecordingValues factors{};
    const auto enabled = std::count_if(config.weights.begin(), config.weights.end(),
                                      [](double weight) { return weight > 0; });
    for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
        if (normSquared[j] > 0) factors[j] = weights[j] / std::sqrt(normSquared[j]);
    }
    for (const auto i : ranked) {
        auto &row = result.rows[i];
        for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
            const auto value = row.oriented[j];
            auto &rule = row.scores[0];
            auto &wsm = row.scores[1];
            if (config.weights[j] > 0 && value >= kThreshold) rule.contributions[j] = 100.0 / enabled;
            wsm.contributions[j] = 100 * weights[j] * value;
            rule.index += rule.contributions[j];
            wsm.index += wsm.contributions[j];
            const auto weighted = factors[j] * value;
            best[j] = std::max(best[j], weighted);
            worst[j] = std::min(worst[j], weighted);
        }
        row.scores[0].index = std::min(100.0, row.scores[0].index);
        row.scores[1].index = std::min(100.0, row.scores[1].index);
    }
    for (const auto i : ranked) {
        auto &row = result.rows[i];
        auto &topsis = row.scores[2];
        for (std::size_t j = 0; j < kRecordingFeatures; ++j) {
            const auto weighted = factors[j] * row.oriented[j];
            const auto fromBest = weighted - best[j];
            const auto fromWorst = weighted - worst[j];
            topsis.distanceFromBestSquared[j] = fromBest * fromBest;
            topsis.distanceFromWorstSquared[j] = fromWorst * fromWorst;
        }
        const auto length = [](const RecordingValues &squared) {
            return std::sqrt(std::accumulate(squared.begin(), squared.end(), 0.0));
        };
        const auto fromBest = length(topsis.distanceFromBestSquared);
        const auto fromWorst = length(topsis.distanceFromWorstSquared);
        topsis.index = fromBest + fromWorst == 0 ? 50 : 100 * (fromWorst / (fromBest + fromWorst));
    }
    for (std::size_t method = 0; method < kRecordingMethods && !ranked.empty(); ++method) {
        std::sort(ranked.begin(), ranked.end(), [&](std::size_t a, std::size_t b) {
            const auto first = result.rows[a].scores[method].index;
            const auto second = result.rows[b].scores[method].index;
            return first == second ? result.rows[a].id < result.rows[b].id : first > second;
        });
        for (std::size_t rank = 0; rank < ranked.size(); ++rank) {
            result.rows[ranked[rank]].scores[method].rank = rank + 1;
        }
    }
    return result;
}

} // namespace radar::course

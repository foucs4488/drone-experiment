#include "monitoring_demo.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {

using namespace a2::demo;
constexpr Tick now{10000};

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void near(std::optional<double> actual, double expected) {
    if (!actual || !(std::abs(*actual - expected) < 1e-10)) {
        std::cerr << "Expected " << expected << ", got ";
        if (actual) {
            std::cerr << *actual;
        } else {
            std::cerr << "no value";
        }
        std::cerr << '\n';
        throw std::runtime_error("numeric mismatch");
    }
}

Sample sample(std::uint32_t id = 1, double distance = 25.0, double speed = 10.0) {
    return {id, distance, speed, std::uint8_t{90}, std::uint8_t{0}, std::uint8_t{0},
            std::uint8_t{0}, Tick{9900}};
}

ThreatAssessmentResult one(const Sample& input, const Config& config = {}, Tick at = now) {
    const auto batch = assess({input}, config, at);
    const auto count = batch.ranked.size() + batch.partial.size() + batch.invalid.size();
    require(count == 1, "single input produces exactly one row");
    if (!batch.ranked.empty()) {
        return batch.ranked.front();
    }
    return batch.partial.empty() ? batch.invalid.front() : batch.partial.front();
}

bool has(const ThreatAssessmentResult& result, Warning warning) {
    const auto& warnings = result.warnings;
    return std::find(warnings.begin(), warnings.end(), warning) != warnings.end();
}

void verifyPartial(const ThreatAssessmentResult& result, std::uint8_t available) {
    require(result.status == Status::PartialFeatures && !result.riskScore && !result.rank &&
            result.threatLevel == Level::Unclassified && has(result, Warning::IncompleteFeatures),
            "incomplete sample has no complete score, grade or rank");
    require(result.coverage && result.coverage->available == available, "report required feature coverage");
    near(result.coverage->ratio(), static_cast<double>(available) / 2);
}

void scoring() {
    const auto result = one(sample());
    require(result.status == Status::Scored && result.threatLevel == Level::High && result.rank == 1 &&
            !result.partialScore && result.coverage && result.coverage->available == 2,
            "expected scored, High, and rank 1");
    near(result.distance.raw, 25.0);
    near(result.distance.weight, 1.0);
    near(result.distance.normalized, 0.75);
    near(result.distance.effectiveWeight, 0.5);
    near(result.distance.points, 37.5);
    near(result.speed.normalized, 0.5);
    near(result.speed.points, 25.0);
    near(result.riskScore, 62.5);

    Config config;
    config.distanceWeight = 0.0;
    config.thresholds = {25, 50, 75};
    require(one(sample(1, 0, 0), config).threatLevel == Level::Low, "below first threshold");
    require(one(sample(1, 0, 5), config).threatLevel == Level::Medium, "at first threshold");
    require(one(sample(1, 0, 10), config).threatLevel == Level::High, "at second threshold");
    require(one(sample(1, 0, 15), config).threatLevel == Level::VeryHigh, "at third threshold");
}

void sorting() {
    const auto batch = assess({sample(1, 50), sample(5, 50), sample(9, 49.9999), sample(7, 100)}, {}, now);
    const std::array<std::uint32_t, 4> expected{9, 1, 5, 7};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(batch.ranked.at(i).trackId == expected[i] && batch.ranked.at(i).rank == i + 1,
                "sort by full score then by ID");
    }
    auto unusable = sample(3);
    unusable.speed.reset();
    unusable.distance.reset();
    const auto zeroVsMissing = assess({unusable, sample(4, 100, 0)}, {}, now);
    require(zeroVsMissing.ranked.at(0).trackId == 4 && zeroVsMissing.ranked.at(0).riskScore == 0 &&
            !zeroVsMissing.partial.at(0).rank, "real zero ranks; missing score is kept separate");
}

void distances() {
    const auto origin = one(sample(1, 0));
    const auto nearPoint = one(sample(2, 20));
    const auto farPoint = one(sample(3, 75));
    near(origin.distance.normalized, 1.0);
    near(nearPoint.distance.normalized, 0.8);
    near(farPoint.distance.normalized, 0.25);
    near(one(sample(4, 100)).distance.normalized, 0.0);
    near(one(sample(5, 300)).distance.normalized, 0.0);
    require(origin.riskScore > nearPoint.riskScore && nearPoint.riskScore > farPoint.riskScore,
            "same speed and closer distance must rank higher before saturation");
}

void speeds() {
    const auto stopped = one(sample(1, 50, 0));
    const auto slow = one(sample(2, 50, 5));
    const auto fast = one(sample(3, 50, 15));
    near(stopped.speed.normalized, 0.0);
    near(slow.speed.normalized, 0.25);
    near(fast.speed.normalized, 0.75);
    near(one(sample(4, 50, 20)).speed.normalized, 1.0);
    near(one(sample(5, 50, std::numeric_limits<double>::max())).speed.normalized, 1.0);
    require(fast.riskScore > slow.riskScore && slow.riskScore > stopped.riskScore,
            "same distance and higher speed must rank higher before saturation");
}

void invalidValues() {
    const double infinity = std::numeric_limits<double>::infinity();
    for (double invalid : {-1.0, std::numeric_limits<double>::quiet_NaN(), infinity, -infinity}) {
        const auto distance = one(sample(1, invalid, 5));
        require(distance.distance.status == FeatureStatus::InvalidValue, "invalid distance explained");
        verifyPartial(distance, 1);
        near(distance.partialScore, 25);
        const auto speed = one(sample(1, 10, invalid));
        require(speed.speed.status == FeatureStatus::InvalidValue, "invalid speed explained");
        verifyPartial(speed, 1);
        near(speed.partialScore, 90);
        const auto both = one(sample(1, invalid, invalid));
        verifyPartial(both, 0);
        require(!both.partialScore && has(both, Warning::NoUsableFeatures),
                "invalid values do not produce a zero score");
    }
}

void partialFeatures() {
    auto input = sample();
    input.speed.reset();
    Config config;
    config.distanceWeight = 7;
    config.speedWeight = 3;
    const auto partial = one(input, config);
    verifyPartial(partial, 1);
    require(partial.speed.status == FeatureStatus::MissingValue, "missing speed explained");
    near(partial.distance.effectiveWeight, 1.0);
    near(partial.partialScore, 75.0);

    input.speed = 10;
    input.distance.reset();
    const auto other = one(input, config);
    verifyPartial(other, 1);
    require(other.distance.status == FeatureStatus::MissingValue, "missing distance explained");
    near(other.speed.effectiveWeight, 1.0);
    near(other.partialScore, 50.0);
    config.speedWeight = 0;
    const auto onlyZeroWeight = one(input, config);
    verifyPartial(onlyZeroWeight, 1);
    require(!onlyZeroWeight.partialScore && has(onlyZeroWeight, Warning::NoUsableFeatures),
            "zero weight still counts as coverage but provides no diagnostic score");
    input.speed.reset();
    const auto bothMissing = one(input, config);
    verifyPartial(bothMissing, 0);
    require(!bothMissing.partialScore && has(bothMissing, Warning::NoUsableFeatures), "both missing");
}

void mixedBatch() {
    auto noSpeed = sample(401, 10, 2);
    noSpeed.speed.reset();
    noSpeed.quality = std::uint8_t{12};
    auto noDistance = sample(402, 80, 16);
    noDistance.distance.reset();
    const std::vector<Sample> input{
        noSpeed, sample(11, 100, 0), sample(403), noDistance,
        sample(408), sample(12, 50, 10), sample(408, 80, 16),
    };
    const auto first = assess(input, {}, now);
    const auto repeated = assess(input, {}, now);
    require(first.ranked.size() == 3 && first.partial.size() == 2 && first.invalid.size() == 2,
            "partition every input exactly once");
    require(first.algorithmVersion == version && first.evaluatedAt == now &&
            first.configuration.distanceWeight == 1.0 && first.configuration.speedWeight == 1.0 &&
            first.configuration.thresholds == std::array{30.0, 55.0, 75.0} &&
            Config::calibrationStatus == "CourseSimulationDisplayUncalibrated", "report exact demo config");
    const std::array<std::uint32_t, 3> expected{403, 12, 11};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& row = first.ranked.at(i);
        const auto& repeat = repeated.ranked.at(i);
        require(row.trackId == expected[i] && row.rank == i + 1 && !row.partialScore &&
                row.algorithmVersion == version && row.evaluatedAt == now &&
                row.riskScore == repeat.riskScore && row.trackId == repeat.trackId && row.rank == repeat.rank,
                "complete ranks are contiguous and stable even with greater partial scores");
    }
    for (std::size_t i = 0; i < first.partial.size(); ++i) {
        const auto& row = first.partial[i];
        const auto& repeat = repeated.partial.at(i);
        verifyPartial(row, 1);
        require(row.inputIndex == repeat.inputIndex && row.trackId == repeat.trackId &&
                row.partialScore == repeat.partialScore && row.warnings == repeat.warnings,
                "partial list order and diagnostics are deterministic");
    }
    require(first.partial[0].trackId == 401 && first.partial[0].speed.status == FeatureStatus::MissingValue &&
            has(first.partial[0], Warning::LowQuality), "keep missing-speed reason and reliability warnings");
    near(first.partial[0].partialScore, 90);
    require(first.partial[1].trackId == 402 && first.partial[1].distance.status == FeatureStatus::MissingValue,
            "keep missing-distance reason");
    near(first.partial[1].partialScore, 80);
}

void references() {
    Config config;
    config.distanceReference.reset();
    auto row = one(sample(), config);
    require(row.distance.status == FeatureStatus::MissingReference, "missing distance reference");
    verifyPartial(row, 1);
    near(row.partialScore, 50);
    config = {};
    config.speedReference.reset();
    row = one(sample(), config);
    require(row.speed.status == FeatureStatus::MissingReference, "missing speed reference");
    verifyPartial(row, 1);
    near(row.partialScore, 75);
    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::infinity()}) {
        config.distanceReference = invalid;
        config.speedReference = invalid;
        row = one(sample(), config);
        verifyPartial(row, 0);
        require(!row.partialScore && row.distance.status == FeatureStatus::InvalidReference &&
                row.speed.status == FeatureStatus::InvalidReference, "invalid references explained");
    }
}

void config() {
    Config config;
    config.distanceWeight = config.speedWeight = 0;
    const auto zero = assess({sample()}, config, now);
    const auto& zeroRow = zero.invalid.at(0);
    require(zero.configErrors.empty() && zero.ranked.empty() && zeroRow.status == Status::NoUsableFeatures &&
            zeroRow.distance.status == FeatureStatus::ZeroWeight && !zeroRow.riskScore && !zeroRow.rank &&
            zeroRow.coverage && zeroRow.coverage->available == 2,
            "zero weights mean no usable features");

    const double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (double invalid : {-1.0, infinity, -infinity, nan}) {
        config.distanceWeight = invalid;
        const auto bad = assess({sample()}, config, now);
        require(bad.configErrors == std::vector{ConfigError::Weights} &&
                bad.invalid.at(0).status == Status::InvalidConfig && !bad.invalid.at(0).rank &&
                !bad.invalid.at(0).coverage,
                "reject invalid weight");
    }

    config.distanceWeight = config.speedWeight = std::numeric_limits<double>::max();
    near(one(sample(), config).riskScore, 62.5);
    for (const auto& invalid : std::array<std::array<double, 3>, 6>{{
             {-1, 40, 60}, {40, 40, 60}, {50, 40, 60}, {10, 20, 101}, {nan, 20, 70}, {0, 20, infinity}}}) {
        config.thresholds = invalid;
        const auto bad = assess({sample()}, config, now);
        require(bad.configErrors == std::vector{ConfigError::Thresholds} &&
                bad.invalid.at(0).threatLevel == Level::Unclassified && !bad.invalid.at(0).riskScore,
                "reject invalid or unordered thresholds");
    }
    config = {};
    config.staleAt = Tick::zero();
    config.lowQualityBelow = 101;
    require(assess({sample()}, config, now).configErrors ==
            std::vector{ConfigError::StaleAt, ConfigError::LowQualityBelow}, "report both invalid reliability settings");
}

void reliability() {
    auto input = sample();
    const auto normal = one(input);
    input.quality = std::uint8_t{12};
    auto row = one(input);
    require(row.riskScore == normal.riskScore && row.rank == normal.rank && has(row, Warning::LowQuality),
            "quality only generates warning");
    input.lostCount = std::uint8_t{4};
    row = one(input);
    require(row.riskScore == normal.riskScore && row.rank == normal.rank &&
            has(row, Warning::MissedSamples) && row.reliability.lostCount == 4,
            "loss only generates warning");
    input.pointKind = std::uint8_t{1};
    input.sourceMode = std::uint8_t{1};
    row = one(input);
    require(row.riskScore == normal.riskScore && has(row, Warning::EstimatedPoint) && row.reliability.sourceMode == 1,
            "source metadata does not affect score");
    input.quality = std::uint8_t{101};
    input.pointKind = std::uint8_t{2};
    input.sourceMode = std::uint8_t{255};
    row = one(input);
    require(!row.reliability.quality && !row.reliability.pointKind && !row.reliability.sourceMode &&
            has(row, Warning::InvalidQuality) && has(row, Warning::InvalidPointKind) &&
            has(row, Warning::InvalidSourceMode), "invalid metadata is suppressed with warnings");
    row = one(Sample{});
    require(has(row, Warning::MissingQuality) && has(row, Warning::MissingLostCount) &&
            has(row, Warning::MissingPointKind) && has(row, Warning::MissingSourceMode) &&
            has(row, Warning::MissingReceivedAt), "missing metadata is reported");
}

void reliabilityBatch() {
    std::vector<Sample> input{sample(20), sample(30, 75, 5), sample(10), sample(40, 10, 16)};
    const auto baseline = assess(input, {}, now);

    input[2].quality = std::uint8_t{12};
    input[2].lostCount = std::uint8_t{4};
    input[2].pointKind = std::uint8_t{1};
    input[2].sourceMode = std::uint8_t{1};
    input[2].receivedAt = Tick{6400};
    input[3].receivedAt = Tick{10001};
    const auto changed = assess(input, {}, now);

    const std::array<std::uint32_t, 4> expected{40, 10, 20, 30};
    require(baseline.ranked.size() == expected.size() && changed.ranked.size() == expected.size() &&
            changed.partial.empty() && changed.invalid.empty() && changed.configErrors.empty(),
            "reliability metadata preserves complete ranking eligibility");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& before = baseline.ranked[i];
        const auto& after = changed.ranked[i];
        require(before.trackId == expected[i] && after.trackId == before.trackId &&
                after.rank == before.rank && after.rank == i + 1 && after.riskScore &&
                after.riskScore == before.riskScore && after.threatLevel == before.threatLevel,
                "reliability metadata preserves scores, levels and relative ranks, including ties");
    }
    const auto& degraded = changed.ranked[1];
    require(baseline.ranked[1].warnings.empty() && has(degraded, Warning::LowQuality) &&
            has(degraded, Warning::MissedSamples) && has(degraded, Warning::EstimatedPoint) &&
            has(degraded, Warning::Stale) && degraded.reliability.age == Tick{3600},
            "degraded sample reports independent warnings and age");
    require(has(changed.ranked[0], Warning::InvalidTime) && !changed.ranked[0].reliability.age,
            "future timestamp is flagged without affecting the top-ranked sample");
}

void time() {
    auto input = sample();
    const auto fresh = one(input);
    const auto stale = one(input, {}, Tick{12900});
    require(fresh.reliability.age == Tick{100} && !has(fresh, Warning::Stale), "fresh observation");
    require(stale.reliability.age == Tick{3000} && stale.riskScore == fresh.riskScore &&
            stale.rank == fresh.rank && has(stale, Warning::Stale),
            "aged sample warns at threshold and keeps score");
    for (auto received : {Tick{-1}, Tick{10001}}) {
        input.receivedAt = received;
        const auto bad = one(input);
        require(!bad.reliability.age && has(bad, Warning::InvalidTime) && bad.riskScore == fresh.riskScore,
                "future and negative ticks do not produce age");
    }
    input.receivedAt = Tick{0};
    const auto extreme = assess({input}, {}, Tick::max());
    require(extreme.evaluatedAt == Tick::max() && extreme.ranked.at(0).reliability.age == Tick::max(),
            "maximum tick difference is safe");
}

void negativeEvaluationTime() {
    const std::vector<Sample> input{sample(8), sample(5, 10, 16)};
    const auto baseline = assess(input, {}, now);
    const Tick negativeTime{-1};
    const auto batch = assess(input, {}, negativeTime);
    require(batch.evaluatedAt == negativeTime && batch.configErrors.empty() &&
            batch.ranked.size() == input.size() && batch.partial.empty() && batch.invalid.empty(),
            "negative evaluation time leaves a valid scoring batch");
    for (std::size_t i = 0; i < batch.ranked.size(); ++i) {
        const auto& row = batch.ranked[i];
        const auto& before = baseline.ranked.at(i);
        require(row.evaluatedAt == negativeTime && !row.reliability.age && has(row, Warning::InvalidTime) &&
                row.trackId == before.trackId && row.riskScore && row.riskScore == before.riskScore &&
                row.threatLevel == before.threatLevel && row.rank == before.rank,
                "invalid evaluation time affects age and warnings only");
    }
}

void duplicate() {
    const auto batch = assess({sample(9), sample(2), sample(9, 1, 1)}, {}, now);
    require(batch.ranked.size() == 1 && batch.invalid.size() == 2 && batch.ranked[0].trackId == 2 &&
            batch.ranked[0].rank == 1, "keep unique sample ranked");
    for (const auto& row : batch.invalid) {
        require(row.trackId == 9 && row.status == Status::DuplicateId && !row.riskScore && !row.partialScore &&
                !row.rank && !row.coverage && row.distance.status == FeatureStatus::DuplicateId,
                "reject all duplicates");
    }
    require(batch.invalid[0].inputIndex == 0 && batch.invalid[1].inputIndex == 2, "preserve duplicate row order");
}

void invalidBatch() {
    Config config;
    config.staleAt = Tick::zero();
    config.lowQualityBelow = 101;
    auto incomplete = sample(4);
    incomplete.speed.reset();
    const std::vector<Sample> input{sample(9), sample(2), sample(9, 10, 16), incomplete};
    const auto batch = assess(input, config, now);

    require(batch.configErrors == std::vector{ConfigError::StaleAt, ConfigError::LowQualityBelow} &&
            batch.ranked.empty() && batch.partial.empty() && batch.invalid.size() == input.size(),
            "invalid reliability settings reject scoring for the whole batch");
    const std::array expected{Status::DuplicateId, Status::InvalidConfig,
                              Status::DuplicateId, Status::InvalidConfig};
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto& row = batch.invalid[i];
        const auto featureStatus = expected[i] == Status::DuplicateId
            ? FeatureStatus::DuplicateId : FeatureStatus::InvalidConfig;
        require(row.inputIndex == i && row.trackId == input[i].id && row.status == expected[i] &&
                row.distance.status == featureStatus && row.speed.status == featureStatus &&
                !row.riskScore && !row.partialScore && !row.rank && !row.coverage &&
                row.threatLevel == Level::Unclassified,
                "duplicate status wins per row and batch configuration errors remain available");
    }
}

void empty() {
    const auto batch = assess({}, {}, now);
    require(batch.ranked.empty() && batch.partial.empty() && batch.invalid.empty() &&
            batch.configErrors.empty() && batch.evaluatedAt == now, "empty input");
}

void large() {
    constexpr std::uint32_t count = 50000;
    std::vector<Sample> samples;
    samples.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        samples.push_back(sample(i, static_cast<double>(i % 128), static_cast<double>(i % 24)));
    }
    const auto first = assess(samples, {}, now);
    const auto repeat = assess(samples, {}, now);
    std::reverse(samples.begin(), samples.end());
    const auto reversed = assess(samples, {}, now);
    require(first.ranked.size() == count && repeat.ranked.size() == count && reversed.ranked.size() == count,
            "large batch keeps all samples");
    for (std::size_t i = 0; i < first.ranked.size(); ++i) {
        const auto& row = first.ranked[i];
        const auto& replayed = repeat.ranked[i];
        require(row.rank == i + 1 && row.trackId == replayed.trackId && row.riskScore == replayed.riskScore &&
                row.threatLevel == replayed.threatLevel && row.inputIndex == replayed.inputIndex &&
                row.distance.points == replayed.distance.points && row.speed.points == replayed.speed.points &&
                row.reliability.age == replayed.reliability.age &&
                row.warnings == replayed.warnings, "repeat is deterministic");
        require(row.trackId == reversed.ranked[i].trackId && row.riskScore == reversed.ranked[i].riskScore,
                "unique ranks do not depend on input order");
    }
}

void closingDisabled() {
    require(closingSpeedStatus == "DisabledUnconfirmedHeadingReference", "record disabled heading feature");
    require(categoryStatus == "DisabledUnconfiguredCategoryPrior", "record disabled category and size priors");
}

using Test = std::pair<std::string_view, void (*)()>;
constexpr Test tests[] = {
    {"scoring", scoring}, {"sorting", sorting}, {"distances", distances}, {"speeds", speeds},
    {"invalid_values", invalidValues}, {"references", references}, {"config", config},
    {"reliability", reliability}, {"time", time}, {"duplicate", duplicate}, {"empty", empty},
    {"large", large}, {"closing_disabled", closingDisabled},
    {"partial_features", partialFeatures}, {"mixed_batch", mixedBatch},
    {"reliability_batch", reliabilityBatch}, {"negative_evaluation_time", negativeEvaluationTime},
    {"invalid_batch", invalidBatch},
};

} // namespace

int main(int argc, char** argv) {
    for (const auto& test : tests) {
        if (argc == 2 && test.first == argv[1]) {
            try {
                test.second();
                return 0;
            } catch (const std::exception& error) {
                std::cerr << test.first << ": " << error.what() << '\n';
                return 1;
            }
        }
    }
    std::cerr << "Specify one known test name\n";
    return 2;
}

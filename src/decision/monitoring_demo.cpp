#include "monitoring_demo.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace a2::demo {
namespace {

bool finiteNonnegative(double value) {
    return std::isfinite(value) && value >= 0.0;
}

std::vector<ConfigError> checkConfig(const Config& config) {
    std::vector<ConfigError> errors;
    if (!finiteNonnegative(config.distanceWeight) || !finiteNonnegative(config.speedWeight)) {
        errors.push_back(ConfigError::Weights);
    }
    const auto& thresholds = config.thresholds;
    if (!finiteNonnegative(thresholds[0]) || !std::isfinite(thresholds[1]) ||
        !std::isfinite(thresholds[2]) || thresholds[2] > 100.0 ||
        !(thresholds[0] < thresholds[1] && thresholds[1] < thresholds[2])) {
        errors.push_back(ConfigError::Thresholds);
    }
    if (config.staleAt <= Tick::zero()) {
        errors.push_back(ConfigError::StaleAt);
    }
    if (config.lowQualityBelow > 100) {
        errors.push_back(ConfigError::LowQualityBelow);
    }
    return errors;
}

enum class Direction { Increasing, Decreasing };

Feature normalize(Feature feature, std::optional<double> reference, Direction direction) {
    if (!feature.raw) {
        feature.status = FeatureStatus::MissingValue;
    } else if (!finiteNonnegative(*feature.raw)) {
        feature.status = FeatureStatus::InvalidValue;
    } else if (!reference) {
        feature.status = FeatureStatus::MissingReference;
    } else if (!std::isfinite(*reference) || *reference <= 0.0) {
        feature.status = FeatureStatus::InvalidReference;
    } else {
        const double ratio = std::min(*feature.raw, *reference) / *reference;
        feature.normalized = direction == Direction::Increasing ? ratio : 1.0 - ratio;
        feature.status = feature.weight > 0.0 ? FeatureStatus::Used : FeatureStatus::ZeroWeight;
    }
    return feature;
}

Level classify(double score, const std::array<double, 3>& thresholds) {
    if (score < thresholds[0]) {
        return Level::Low;
    }
    if (score < thresholds[1]) {
        return Level::Medium;
    }
    return score < thresholds[2] ? Level::High : Level::VeryHigh;
}

void score(ThreatAssessmentResult& row, const Config& config) {
    row.distance = normalize(row.distance, config.distanceReference, Direction::Decreasing);
    row.speed = normalize(row.speed, config.speedReference, Direction::Increasing);
    row.coverage = FeatureCoverage{static_cast<std::uint8_t>(
        row.distance.normalized.has_value() + row.speed.normalized.has_value())};
    const bool complete = row.coverage->available == FeatureCoverage::required;
    if (!complete) {
        row.status = Status::PartialFeatures;
        row.warnings.push_back(Warning::IncompleteFeatures);
    }

    const auto usableWeight = [](const Feature& feature) {
        return feature.status == FeatureStatus::Used ? feature.weight : 0.0;
    };
    const double distance = usableWeight(row.distance);
    const double speed = usableWeight(row.speed);
    const double scale = std::max(distance, speed);
    if (scale == 0.0) {
        row.warnings.push_back(Warning::NoUsableFeatures);
        return;
    }

    // Scaling first avoids overflow even if both configured weights are DBL_MAX.
    const double total = distance / scale + speed / scale;
    double points = 0.0;
    for (Feature* feature : {&row.distance, &row.speed}) {
        if (feature->status == FeatureStatus::Used) {
            feature->effectiveWeight = (feature->weight / scale) / total;
            feature->points = 100.0 * (*feature->effectiveWeight * *feature->normalized);
            points += *feature->points;
        }
    }
    const double totalPoints = std::min(points, 100.0);
    if (complete) {
        row.status = Status::Scored;
        row.riskScore = totalPoints;
        row.threatLevel = classify(totalPoints, config.thresholds);
    } else {
        row.partialScore = totalPoints;
    }
}

std::optional<std::uint8_t> checkCode(std::optional<std::uint8_t> code, std::uint8_t max,
                                      Warning missing, Warning invalid, std::vector<Warning>& warnings) {
    if (!code) {
        warnings.push_back(missing);
    } else if (*code > max) {
        warnings.push_back(invalid);
        return std::nullopt;
    }
    return code;
}

Reliability checkReliability(const Sample& sample, const Config& config, Tick evaluatedAt,
                             std::vector<Warning>& warnings) {
    Reliability result;
    result.quality = checkCode(sample.quality, 100, Warning::MissingQuality,
                               Warning::InvalidQuality, warnings);
    if (result.quality && config.lowQualityBelow <= 100 && *result.quality < config.lowQualityBelow) {
        warnings.push_back(Warning::LowQuality);
    }
    result.lostCount = sample.lostCount;
    if (!result.lostCount) {
        warnings.push_back(Warning::MissingLostCount);
    } else if (*result.lostCount > 0) {
        warnings.push_back(Warning::MissedSamples);
    }
    result.pointKind = checkCode(sample.pointKind, 1, Warning::MissingPointKind,
                                 Warning::InvalidPointKind, warnings);
    if (result.pointKind == 1) {
        warnings.push_back(Warning::EstimatedPoint);
    }
    result.sourceMode = checkCode(sample.sourceMode, 1, Warning::MissingSourceMode,
                                  Warning::InvalidSourceMode, warnings);
    if (evaluatedAt < Tick::zero()) {
        warnings.push_back(Warning::InvalidTime);
    } else if (!sample.receivedAt) {
        warnings.push_back(Warning::MissingReceivedAt);
    } else if (*sample.receivedAt < Tick::zero() || *sample.receivedAt > evaluatedAt) {
        warnings.push_back(Warning::InvalidTime);
    } else {
        result.age = evaluatedAt - *sample.receivedAt;
        if (config.staleAt > Tick::zero() && *result.age >= config.staleAt) {
            warnings.push_back(Warning::Stale);
        }
    }
    return result;
}

} // namespace

ThreatAssessmentBatchResult assess(const std::vector<Sample>& samples, const Config& config,
                                   Tick evaluatedAt) {
    ThreatAssessmentBatchResult batch;
    batch.evaluatedAt = evaluatedAt;
    batch.configuration = config;
    batch.configErrors = checkConfig(config);
    std::unordered_map<std::uint32_t, std::size_t> counts;
    counts.reserve(samples.size());
    for (const auto& sample : samples) {
        ++counts[sample.id];
    }

    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto& sample = samples[i];
        ThreatAssessmentResult row;
        row.trackId = sample.id;
        row.inputIndex = i;
        row.evaluatedAt = evaluatedAt;
        row.distance.raw = sample.distance;
        row.distance.weight = config.distanceWeight;
        row.speed.raw = sample.speed;
        row.speed.weight = config.speedWeight;
        row.reliability = checkReliability(sample, config, evaluatedAt, row.warnings);

        if (counts.at(sample.id) > 1) {
            row.status = Status::DuplicateId;
            row.distance.status = row.speed.status = FeatureStatus::DuplicateId;
        } else if (!batch.configErrors.empty()) {
            row.status = Status::InvalidConfig;
            row.distance.status = row.speed.status = FeatureStatus::InvalidConfig;
        } else {
            score(row, config);
        }
        switch (row.status) {
        case Status::Scored:
            batch.ranked.push_back(std::move(row));
            break;
        case Status::PartialFeatures:
            batch.partial.push_back(std::move(row));
            break;
        default:
            batch.invalid.push_back(std::move(row));
            break;
        }
    }

    std::sort(batch.ranked.begin(), batch.ranked.end(), [](const auto& left, const auto& right) {
        if (left.riskScore != right.riskScore) {
            return left.riskScore > right.riskScore;
        }
        return left.trackId < right.trackId;
    });
    for (std::size_t i = 0; i < batch.ranked.size(); ++i) {
        batch.ranked[i].rank = static_cast<std::uint64_t>(i) + 1;
    }
    return batch;
}

} // namespace a2::demo

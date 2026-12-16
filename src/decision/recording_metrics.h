#pragma once

#include "decision/recording_risk.h"

namespace radar::course {

struct RankingEvaluation {
    std::size_t compared = 0;
    std::size_t topK = 0;
    std::optional<double> spearman;
    std::optional<double> kendallTauB;
    std::optional<double> ndcg;
    std::optional<double> topKOverlap;
};

// Joins ranked observations and unique truth by ID. Missing truth is excluded.
RankingEvaluation evaluateRecordingRisk(const RecordingRiskBatch &batch, RecordingMethod method,
                                        const std::vector<RecordingTruth> &truth, std::size_t k);

// Compares the scores on the common ranked IDs, with midranks for ties.
RankingEvaluation compareRecordingRanks(const RecordingRiskBatch &first, RecordingMethod method,
                                       const RecordingRiskBatch &second, std::size_t k);

} // namespace radar::course

#include "decision/recording_metrics.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>

namespace radar::course {
namespace {

struct Pair {
    std::uint16_t id;
    double prediction;
    double reference;
};

std::vector<std::size_t> order(const std::vector<Pair> &pairs, double Pair::*field) {
    std::vector<std::size_t> indices(pairs.size());
    std::iota(indices.begin(), indices.end(), 0);
    std::sort(indices.begin(), indices.end(), [&](std::size_t a, std::size_t b) {
        const auto &left = pairs[a];
        const auto &right = pairs[b];
        return left.*field == right.*field ? left.id < right.id : left.*field > right.*field;
    });
    return indices;
}

std::vector<double> midranks(const std::vector<Pair> &pairs, const std::vector<std::size_t> &indices,
                            double Pair::*field) {
    std::vector<double> ranks(pairs.size());
    for (std::size_t begin = 0; begin < indices.size();) {
        auto end = begin + 1;
        while (end < indices.size() && pairs[indices[begin]].*field == pairs[indices[end]].*field) ++end;
        const auto rank = (double(begin) + double(end) + 1) / 2;
        for (auto i = begin; i < end; ++i) ranks[indices[i]] = rank;
        begin = end;
    }
    return ranks;
}

RankingEvaluation evaluate(const std::vector<Pair> &pairs, std::size_t k, bool hasRelevance) {
    RankingEvaluation result;
    result.compared = pairs.size();
    result.topK = std::min(k, pairs.size());
    const auto predicted = order(pairs, &Pair::prediction);
    const auto expected = order(pairs, &Pair::reference);
    if (result.topK > 0) {
        std::set<std::size_t> idealTop(expected.begin(), expected.begin() + result.topK);
        double dcg = 0;
        double idealDcg = 0;
        std::size_t hits = 0;
        for (std::size_t i = 0; i < result.topK; ++i) {
            const double discount = std::log2(double(i) + 2);
            hits += idealTop.count(predicted[i]);
            dcg += pairs[predicted[i]].reference / discount;
            idealDcg += pairs[expected[i]].reference / discount;
        }
        result.topKOverlap = double(hits) / result.topK;
        if (hasRelevance && idealDcg > 0) result.ndcg = dcg / idealDcg;
    }
    if (pairs.size() < 2) return result;

    const auto x = midranks(pairs, predicted, &Pair::prediction);
    const auto y = midranks(pairs, expected, &Pair::reference);
    const auto mean = (double(pairs.size()) + 1) / 2;
    double xx = 0;
    double yy = 0;
    double xy = 0;
    std::int64_t concordance = 0;
    std::int64_t nonTiesX = 0;
    std::int64_t nonTiesY = 0;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        xx += (x[i] - mean) * (x[i] - mean);
        yy += (y[i] - mean) * (y[i] - mean);
        xy += (x[i] - mean) * (y[i] - mean);
        for (std::size_t j = 0; j < i; ++j) {
            const int dx = (x[i] > x[j]) - (x[i] < x[j]);
            const int dy = (y[i] > y[j]) - (y[i] < y[j]);
            concordance += dx * dy;
            nonTiesX += dx != 0;
            nonTiesY += dy != 0;
        }
    }
    if (xx > 0 && yy > 0) result.spearman = xy / std::sqrt(xx * yy);
    if (nonTiesX > 0 && nonTiesY > 0) {
        result.kendallTauB = double(concordance) / std::sqrt(double(nonTiesX) * double(nonTiesY));
    }
    return result;
}

RankingEvaluation compare(const RecordingRiskBatch &batch, RecordingMethod method,
                          const std::map<std::uint16_t, double> &references, std::size_t k,
                          bool hasRelevance) {
    std::vector<Pair> pairs;
    for (const auto &row : batch.rows) {
        if (row.status != RecordingStatus::Ranked) continue;
        const auto reference = references.find(row.id);
        if (reference != references.end()) {
            pairs.push_back({row.id, row.score(method).index, reference->second});
        }
    }
    return evaluate(pairs, k, hasRelevance);
}

} // namespace

RankingEvaluation evaluateRecordingRisk(const RecordingRiskBatch &batch, RecordingMethod method,
                                        const std::vector<RecordingTruth> &truth, std::size_t k) {
    std::map<std::uint16_t, double> references;
    std::set<std::uint16_t> duplicate;
    for (const auto &entry : truth) {
        if (!references.emplace(entry.id, entry.failedWrites).second) duplicate.insert(entry.id);
    }
    for (const auto id : duplicate) references.erase(id);
    return compare(batch, method, references, k, true);
}

RankingEvaluation compareRecordingRanks(const RecordingRiskBatch &first, RecordingMethod method,
                                       const RecordingRiskBatch &second, std::size_t k) {
    std::map<std::uint16_t, double> references;
    for (const auto &row : second.rows) {
        if (row.status == RecordingStatus::Ranked) references.emplace(row.id, row.score(method).index);
    }
    return compare(first, method, references, k, false);
}

} // namespace radar::course

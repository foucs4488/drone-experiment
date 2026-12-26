#pragma once
#include "services/observation_dataset.h"
#include <atomic>

namespace radar::course {

enum class GroupMethod { RoundRobin, Medoids };
enum class ScoreMethod { Weighted, Rules, Topsis };

struct Settings {
    double range = 1500, speed = 30, closing = 20;
    double nearWeight = .45, speedWeight = .20, trendWeight = .35;
    int capacity = 3;
    int windowMs = 5000;
    bool regression = false;
    bool normalizeSingle = false;
    int cut1 = 30, cut2 = 55, cut3 = 75;
    GroupMethod grouping = GroupMethod::RoundRobin;
    int groupCount = 0; // 0 = minimum feasible count
    double spatialWeight = .8;
    ScoreMethod scoring = ScoreMethod::Weighted;
};

struct Ranked {
    quint16 id;
    qsizetype index;
    double nearPoints, speedPoints, trendPoints;
    std::optional<double> closing;
    int group;
    double weighted = 0, rules = 0, topsis = 0;
    int level = 0, samples = 1;
    double result = 0;
    double score() const { return result; }
    int band() const { return level; }
};

struct Plan {
    Settings settings;
    QVector<Ranked> rows;
    int groups = 0;
    QString error;
    QString datasetId;
    int frame = -1, iterations = 0;
    QString generatedUtc;
};

bool acceptable(const Settings &settings);
QString cluster(Plan &plan, const observation::EvaluationDataset &data,
                const std::atomic_bool &canceled);
Plan evaluate(const observation::EvaluationDataset &data, int frame, Settings settings,
              const std::atomic_bool &canceled);
bool valid(const Plan &plan, const observation::EvaluationDataset &data, int frame);
bool move(Plan &plan, int rankIndex, int destination);
QString save(const QString &path, const observation::EvaluationDataset &data, int frame,
             const Plan &plan, const QStringList &events, const std::atomic_bool &canceled);
// Recompute against the caller's current source. Only group assignments may
// come from the file. A reopened plan must be checked and confirmed anew.
Plan reopen(const QString &path, const observation::EvaluationDataset &data,
            const std::atomic_bool &canceled);
}

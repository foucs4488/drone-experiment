#pragma once
#include "services/observation_dataset.h"
#include <atomic>

namespace radar::course {

struct Settings {
    double range = 1500, speed = 30, closing = 20;
    double nearWeight = .45, speedWeight = .20, trendWeight = .35;
    int capacity = 3;
};

struct Ranked {
    quint16 id;
    qsizetype index;
    double nearPoints, speedPoints, trendPoints;
    std::optional<double> closing;
    int group;
    double score() const { return nearPoints + speedPoints + trendPoints; }
    // Display bands retained from the A2 classroom demonstration.
    int band() const { return score() >= 75 ? 4 : score() >= 55 ? 3 : score() >= 30 ? 2 : 1; }
};

struct Plan {
    Settings settings;
    QVector<Ranked> rows;
    int groups = 0;
    QString error;
};

Plan evaluate(const observation::EvaluationDataset &data, int frame, Settings settings,
              const std::atomic_bool &canceled);
bool valid(const Plan &plan, const observation::EvaluationDataset &data, int frame);
bool move(Plan &plan, int rankIndex, int destination);
QString save(const QString &path, const observation::EvaluationDataset &data, int frame,
             const Plan &plan, const QStringList &events, const std::atomic_bool &canceled);
}

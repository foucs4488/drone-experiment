#include "services/history_csv.h"
#include "services/history_simulation_export.h"
#include "services/trajectory_filter.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <iostream>
#include <limits>
#include <random>

using namespace radar::history;
namespace {
double norm(QPointF p) {
    return std::hypot(p.x(), p.y());
}

struct Description {
    int tracks = 0;
    qsizetype samples = 0;
    qint64 duration = 0;
    double meanSpeed = 0;
    double maxSpeed = 0;
    double pathM = 0;
    double intervalMs = 0;
};

Description describe(const ImportResult &dataset) {
    Description result;
    result.tracks = int(dataset.trajectories);
    result.samples = dataset.rows.size();
    result.duration = dataset.rows.last().timeMs - dataset.rows.first().timeMs;
    QHash<QString, Record> previous;
    int speedCount = 0;
    int steps = 0;
    for (const auto &row : dataset.rows) {
        if (row.speedMps) {
            ++speedCount;
            result.meanSpeed += *row.speedMps;
            result.maxSpeed = std::max(result.maxSpeed, *row.speedMps);
        }
        const auto prior = previous.constFind(row.id);
        if (prior != previous.cend() && row.timeMs - prior->timeMs <= 2000) {
            result.pathM += norm(row.horizontal - prior->horizontal);
            result.intervalMs += row.timeMs - prior->timeMs;
            ++steps;
        }
        previous.insert(row.id, row);
    }
    if (speedCount) result.meanSpeed /= speedCount;
    if (steps) result.intervalMs /= steps;
    return result;
}

struct Trial {
    qint64 count = 0;
    qint64 speedCount = 0;
    qint64 maneuverCount = 0;
    qint64 resets = 0;
    double error = 0;
    double speedError = 0;
    double maneuverError = 0;
    double variation = 0;
    double processingUs = 0;
    int lagSamples = 0;
};

struct Sample {
    QPointF reference;
    QPointF observation;
    std::optional<double> speed;
    qint64 time;
};

struct TrialInput {
    QVector<QVector<Sample>> tracks;
};

// Fixed mt19937 bits and explicit Box-Muller transform for reproducibility.
QPointF noise(std::mt19937 &rng, double sigma) {
    const double u = (double(rng()) + 0.5) / 4294967296.0;
    const double v = (double(rng()) + 0.5) / 4294967296.0;
    const double radius = sigma * std::sqrt(-2.0 * std::log(u));
    const double angle = 2.0 * std::acos(-1.0) * v;
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

TrialInput makeTrial(const ImportResult &dataset, int stride, double sigma) {
    std::mt19937 rng(20261213);
    QHash<QString, int> rowWithinTrack;
    QHash<QString, int> indices;
    TrialInput result;
    for (const auto &row : dataset.rows) {
        if (rowWithinTrack[row.id]++ % stride) continue;
        if (!indices.contains(row.id)) {
            indices.insert(row.id, int(result.tracks.size()));
            result.tracks.append(QVector<Sample>{});
        }
        result.tracks[indices.value(row.id)].append({row.horizontal, row.horizontal + noise(rng, sigma),
                                                     row.speedMps, row.timeMs});
    }
    return result;
}

Trial evaluate(const TrialInput &input, bool filtered) {
    Trial trial;
    QVector<QVector<Estimate>> output;
    output.resize(input.tracks.size());
    for (qsizetype i = 0; i < input.tracks.size(); ++i) output[i].resize(input.tracks[i].size());
    const auto start = std::chrono::steady_clock::now();
    for (qsizetype track = 0; track < input.tracks.size(); ++track) {
        const auto &samples = input.tracks.at(track);
        TrajectoryFilter filter;
        for (qsizetype j = 0; j < samples.size(); ++j) {
            const auto &sample = samples.at(j);
            if (filtered) output[track][j] = filter.update(sample.time, sample.observation);
            else {
                QPointF speed;
                if (j > 0) {
                    const auto &prior = samples.at(j - 1);
                    speed = (sample.observation - prior.observation) * (1000.0 / (sample.time - prior.time));
                }
                output[track][j] = {sample.observation, speed, EstimateStatus::Updated};
            }
        }
    }
    trial.processingUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    double shiftError[7]{};
    qint64 shiftCount = 0;
    for (qsizetype track = 0; track < input.tracks.size(); ++track) {
        const auto &samples = input.tracks.at(track);
        for (qsizetype j = 0; j < samples.size(); ++j) {
            const auto &sample = samples.at(j);
            const auto &estimate = output.at(track).at(j);
            const auto err = estimate.position - sample.reference;
            trial.error += QPointF::dotProduct(err, err);
            ++trial.count;
            trial.resets += filtered && j > 0 && estimate.status != EstimateStatus::Updated;
            if (j > 0 && sample.speed) {
                const double dv = norm(estimate.velocity) - *sample.speed;
                trial.speedError += dv * dv;
                ++trial.speedCount;
            }
            if (j > 1) {
                const auto &prior = samples.at(j - 1);
                const auto &earlier = samples.at(j - 2);
                trial.variation += norm(estimate.position - 2.0 * output.at(track).at(j - 1).position +
                                        output.at(track).at(j - 2).position);
                if (prior.speed && earlier.speed && sample.speed &&
                    std::abs(*sample.speed - *prior.speed) * 1000.0 / (sample.time - prior.time) >= 1.0) {
                    trial.maneuverError += QPointF::dotProduct(err, err);
                    ++trial.maneuverCount;
                }
            }
            if (j >= 3 && j + 3 < samples.size()) {
                for (int shift = -3; shift <= 3; ++shift) {
                    const auto delta = estimate.position - samples.at(j + shift).reference;
                    shiftError[shift + 3] += QPointF::dotProduct(delta, delta);
                }
                ++shiftCount;
            }
        }
    }
    if (shiftCount)
        trial.lagSamples = 3 - int(std::min_element(std::begin(shiftError), std::end(shiftError)) - shiftError);
    return trial;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 3) return 2;
    QTemporaryDir directory;
    if (!directory.isValid()) return 1;
    const auto read = [](const QString &path) {
        const auto preview = previewCsv(path);
        return importCsv(path, preview.header, suggestMapping(preview.header));
    };
    const auto real = read(args.at(1));
    const auto simulationPath = directory.filePath("simulation.csv");
    drone::ScenarioConfig scenario;
    scenario.seed = 42;
    scenario.targetCount = 20;
    scenario.durationSeconds = 6;
    if (!exportSimulationCsv(simulationPath, scenario).error.isEmpty()) return 1;
    const auto simulated = read(simulationPath);
    if (!real.error.isEmpty() || real.rows.size() != 6189 || !simulated.error.isEmpty()) return 1;
    const auto base = args.at(2);
    QFile description(base + "/comparison.csv");
    QFile series(base + "/series.csv");
    QFile metrics(base + "/filter.csv");
    if (!description.open(QIODevice::WriteOnly) || !series.open(QIODevice::WriteOnly) ||
        !metrics.open(QIODevice::WriteOnly)) return 1;

    description.write("source,samples,tracks,duration_ms,mean_interval_ms,path_m,mean_speed_mps,max_speed_mps\n");
    series.write("source,relative_ms,track_id,x_m,y_m,speed_mps\n");
    for (int i = 0; i < 2; ++i) {
        const auto &data = i == 0 ? real : simulated;
        const QByteArray label = i == 0 ? "ngsim" : "simulation";
        const auto stat = describe(data);
        const auto n = [](double value) { return QByteArray::number(value, 'f', 6); };
        description.write(label + ',' + QByteArray::number(stat.samples) + ',' + QByteArray::number(stat.tracks) +
            ',' + QByteArray::number(stat.duration) + ',' + n(stat.intervalMs) + ',' + n(stat.pathM) +
            ',' + n(stat.meanSpeed) + ',' + n(stat.maxSpeed) + '\n');
        for (const auto &row : data.rows)
            series.write(label + ',' + QByteArray::number(row.timeMs - data.rows.first().timeMs) + ',' +
                row.id.toUtf8() + ',' + n(row.horizontal.x()) + ',' + n(row.horizontal.y()) + ',' +
                (row.speedMps ? n(*row.speedMps) : QByteArray()) + '\n');
    }

    metrics.write("sigma_m,interval_ms,method,samples,position_rmse_m,speed_samples,speed_rmse_mps,"
                  "sum_second_difference_m,lag_ms,acceleration_samples,acceleration_position_rmse_m,resets,us\n");
    for (double sigma : {0.5, 1.5, 3.0}) {
        for (int stride : {1, 2, 5}) {
            const auto input = makeTrial(real, stride, sigma);
            for (bool filtered : {false, true}) {
                const auto trial = evaluate(input, filtered);
                const auto n = [](double value) { return QByteArray::number(value, 'f', 6); };
                const auto rms = [&](double sum, qint64 count) { return count ? n(std::sqrt(sum / count)) : QByteArray(); };
                metrics.write(n(sigma) + ',' + QByteArray::number(stride * 100) + ',' +
                    (filtered ? "alpha_beta" : "raw") + ',' + QByteArray::number(trial.count) + ',' +
                    rms(trial.error, trial.count) + ',' + QByteArray::number(trial.speedCount) + ',' +
                    rms(trial.speedError, trial.speedCount) + ',' + n(trial.variation) + ',' +
                    QByteArray::number(trial.lagSamples * stride * 100) + ',' +
                    QByteArray::number(trial.maneuverCount) + ',' + rms(trial.maneuverError, trial.maneuverCount) +
                    ',' + QByteArray::number(trial.resets) + ',' + n(trial.processingUs) + '\n');
            }
        }
    }
    std::cout << "PASS imported NGSIM and simulation through radar_history_csv and ran 18 trials\n";
    return 0;
}

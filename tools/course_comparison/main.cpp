// Offline classroom experiment. No network, file imports or live data.
// Predictions see virtual 0..5 s only. Labels use the held-back 30 s observation.
#include "decision/course_plan.h"
#include <QDir>
#include <QElapsedTimer>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>

using namespace radar::course;
using namespace radar::observation;

static bool sample(QTextStream &out, int seed) {
    const auto full = builtInDataset(0, seed, 32);
    if (!full || full->snapshots.size() != 61) return false;
    QVector<double> future(33, -1);
    for (const auto &o : full->observations)
        if (o.timestampMs == 30000) future[o.trackId] = *o.value(Distance);
    EvaluationDataset input = *full;
    input.snapshots.resize(11);
    input.observations.resize(input.snapshots.last().end);
    std::atomic_bool stop{false};
    for (QString variant : {"weighted", "rules", "topsis", "no_trend", "no_speed", "no_range",
                            "range_3000", "regression", "noise", "medoids"}) {
        auto d = input;
        Settings s;
        s.capacity = 4;
        if (variant == "rules") s.scoring = ScoreMethod::Rules;
        if (variant == "topsis") s.scoring = ScoreMethod::Topsis;
        if (variant == "no_trend") { s.trendWeight = 0; s.nearWeight = 9./13; s.speedWeight = 4./13; }
        if (variant == "no_speed") { s.speedWeight = 0; s.nearWeight = .5625; s.trendWeight = .4375; }
        if (variant == "no_range") { s.nearWeight = 0; s.speedWeight = 4./11; s.trendWeight = 7./11; }
        if (variant == "range_3000") s.range = 3000;
        if (variant == "regression") s.regression = true;
        if (variant == "medoids") s.grouping = GroupMethod::Medoids;
        if (variant == "noise") {
            std::mt19937 rng(seed);
            for (auto &o : d.observations)
                o.set(Distance, *o.value(Distance) + int(rng() % 11) - 5);
        }
        const auto plan = evaluate(d, 10, s, stop);
        if (!valid(plan, d, 10) || plan.rows.size() != 32) return false;
        int rank = 0;
        for (const auto &r : plan.rows) {
            const auto &o = d.observations.at(r.index);
            if (future.at(r.id) < 0 || o.timestampMs != 5000 || !r.closing) return false;
            out << seed << ',' << variant << ',' << ++rank << ',' << r.id << ',' << r.score()
                << ',' << r.group << ',' << *o.value(Distance) << ',' << *o.value(Azimuth) << ','
                << *o.value(Elevation) << ',' << *o.value(Speed) << ',' << *r.closing << ',' << future.at(r.id) << '\n';
        }
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) { std::cerr << "usage: course_comparison OUTPUT_DIRECTORY\n"; return 2; }
    QDir dir(QString::fromLocal8Bit(argv[1]));
    if (!dir.mkpath(".")) return 1;
    QSaveFile raw(dir.filePath("predictions.csv")), times(dir.filePath("runtime.csv"));
    if (!raw.open(QIODevice::WriteOnly) || !times.open(QIODevice::WriteOnly)) return 1;
    QTextStream out(&raw), timing(&times);
    out.setRealNumberPrecision(17);
    out << "seed,variant,rank,id,score,group,distance,azimuth,elevation,speed,closing,future_distance\n";
    for (int seed : {7, 42, 76, 125, 2026}) if (!sample(out, seed)) return 1;
    timing << "targets,algorithm,repeat,microseconds\n";
    std::atomic_bool stop{false};
    for (int n : {32, 100, 500, 1000, 5000, 10000}) {
        EvaluationDataset d;
        d.snapshots = {{0,0,n}};
        for (int i = 0; i < n; ++i) {
            Observation o;
            o.trackId = quint16(i);
            o.set(Distance, (i * 41) % 2000);
            o.set(Speed, (i * 19) % 40);
            o.set(Azimuth, (i * 17) % 360);
            d.observations.append(o);
        }
        for (const auto method : {GroupMethod::RoundRobin, GroupMethod::Medoids}) {
            if (method == GroupMethod::Medoids && n > 2000) continue;
            Settings s;
            s.grouping = method;
            s.capacity = 8;
            for (int j = 0; j < 20; ++j) {
                QElapsedTimer timer;
                timer.start();
                const auto p = evaluate(d, 0, s, stop);
                const auto elapsed = timer.nsecsElapsed() / 1000;
                if (!valid(p,d,0)) return 1;
                timing << n << ',' << (method == GroupMethod::Medoids ? "medoids" : "round_robin")
                       << ',' << j << ',' << elapsed << '\n';
            }
        }
    }
    out.flush();
    timing.flush();
    return raw.commit() && times.commit() ? 0 : 1;
}

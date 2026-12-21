#include "decision/course_plan.h"
#include <cmath>
#include <iostream>
#include <limits>
#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << " " #test "\n"; return 1; } } while(false)

int main() {
    using namespace radar::course;
    using namespace radar::observation;
    EvaluationDataset d;
    auto add = [&](int time, quint16 id, double distance, double speed, int quality) {
        Observation o;
        o.timestampMs = time;
        o.trackId = id;
        o.set(Distance, distance);
        o.set(Speed, speed);
        o.set(Quality, quality);
        d.observations.append(o);
    };
    add(0, 1, 751, 15, 100);
    add(500, 1, 755, 15, 100);
    add(1000, 1, 750, 15, 0);
    add(1000, 0, 0, 80, 0);
    add(1000, 65535, 0, 80, 100);
    add(1000, 3, 2000, 0, 20);
    d.snapshots = {{0,0,1}, {500,1,2}, {1000,2,6}};
    std::atomic_bool token{false};
    Settings s;
    s.capacity = 2;
    CHECK(!evaluate(d, -1, s, token).error.isEmpty());
    CHECK(!evaluate({}, 0, s, token).error.isEmpty());
    CHECK(!evaluate(d, 0, s, token).rows.first().closing);
    CHECK(evaluate(d, 1, s, token).rows.first().trendPoints == 0);
    auto p = evaluate(d, 2, s, token);
    CHECK(valid(p,d,2) && p.rows.size() == 4 && p.groups == 3);
    CHECK(p.rows[0].id == 0 && p.rows[1].id == 65535 && p.rows[1].score() == 65);
    CHECK(p.rows[2].id == 1 && p.rows[2].closing == 10 && p.rows[2].score() == 50);
    CHECK(p.rows[3].score() == 0);
    const auto again = evaluate(d, 2, s, token);
    for (int i = 0; i < 4; ++i) {
        CHECK(again.rows[i].id == p.rows[i].id && again.rows[i].group == 1 + i % 2);
    }
    CHECK(!move(p, 0, 2) && !move(p, 0, 4) && !move(p, -1, 2));
    CHECK(move(p, 0, 3) && valid(p,d,2));
    p.rows[0].group = 2;
    CHECK(!valid(p,d,2));
    p.rows[0] = p.rows[2];
    CHECK(!valid(p,d,2));
    s.capacity = 0;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    s.capacity = 1;
    CHECK(evaluate(d,2,s,token).groups == 5);
    s.speedWeight = .5;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    s = {};
    s.closing = 10;
    CHECK(evaluate(d,2,s,token).rows.first().score() == 67.5);
    s = {};
    s.regression = true;
    auto regression = evaluate(d, 2, s, token);
    CHECK(valid(regression,d,2));
    const auto &trend = regression.rows.at(2);
    CHECK(trend.id == 1 && trend.samples == 3 && trend.closing && std::abs(*trend.closing - 1.) < 1e-10);
    s.windowMs = 499;
    CHECK(!evaluate(d, 2, s, token).rows.at(2).closing);
    s.normalizeSingle = true;
    const auto first = evaluate(d, 2, s, token);
    CHECK(std::abs(first.rows.first().score() - 100) < 1e-10);
    CHECK(first.rows.first().band() == 4);
    CHECK(!valid(first,d,0));
    auto other = d;
    other.id = "replacement";
    CHECK(!valid(first,other,2));
    s.cut1 = 55;
    CHECK(!acceptable(s));
    s = {};
    s.groupCount = 1;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    s.groupCount = 5;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    s.groupCount = 2;
    s.grouping = GroupMethod::Medoids;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    for (auto &row : other.observations) row.set(Azimuth, row.trackId % 2 ? 270 : 90);
    s.capacity = 2;
    for (const auto method : {ScoreMethod::Weighted, ScoreMethod::Rules, ScoreMethod::Topsis}) {
        s.scoring = method;
        const auto a = evaluate(other, 2, s, token), b = evaluate(other, 2, s, token);
        CHECK(valid(a,other,2) && valid(b,other,2) && a.iterations > 0 && a.iterations <= 20);
        for (int i = 0; i < 4; ++i) {
            CHECK(a.rows[i].id == b.rows[i].id && a.rows[i].group == b.rows[i].group);
            CHECK(a.rows[i].score() >= 0 && a.rows[i].score() <= 100);
        }
    }
    s = {};
    auto near = d;
    near.observations[2].set(Distance, 740);
    CHECK(evaluate(near,2,s,token).rows.at(0).score() > 50);
    near.observations[2].set(Speed, 30);
    CHECK(evaluate(near,2,s,token).rows.at(0).score() > 75);
    near.observations[2].set(Quality, 100);
    const auto high = evaluate(near, 2, s, token);
    near.observations[2].set(Quality, 0);
    CHECK(high.rows.first().score() == evaluate(near, 2, s, token).rows.first().score());
    auto invalid = high;
    invalid.rows.first().result = std::numeric_limits<double>::quiet_NaN();
    CHECK(!valid(invalid,near,2));
    CHECK(!builtInDataset(0, 0, 0) && !builtInDataset(-1, 42, 8));
    for (int kind = 0; kind < 3; ++kind) {
        const auto sim = builtInDataset(kind, 76, 32);
        CHECK(sim && sim->uniqueTracks == 32);
        s.grouping = GroupMethod::Medoids;
        CHECK(valid(evaluate(*sim, 0, s, token), *sim, 0));
    }
    s = {};
    d.observations.last().trackId = 1;
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    d.observations.last().set(Speed, std::numeric_limits<double>::infinity());
    CHECK(!evaluate(d,2,s,token).error.isEmpty());
    token = true;
    CHECK(evaluate(d,2,s,token).rows.isEmpty());
    return 0;
}

#include "course_plan.h"
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace radar::course {
using namespace observation;

QString cluster(Plan &p, const EvaluationDataset &data, const std::atomic_bool &stop) {
    const int n = int(p.rows.size());
    const auto &s = p.settings;
    if (!n || !acceptable(s)) return QStringLiteral("请检查快照和参数。");
    const int k = s.groupCount ? s.groupCount : (n + s.capacity - 1) / s.capacity;
    if (k > n || qint64(k) * s.capacity < n)
        return QStringLiteral("组数不能超过目标数，总容量须覆盖全部目标。可将组数设为自动。");
    p.groups = k + 1; // Reserved for manual changes only.
    if (s.grouping == GroupMethod::RoundRobin) {
        for (int i = 0; i < n; ++i) p.rows[i].group = 1 + i % k;
        return {};
    }
    if (n > 2000)
        return QStringLiteral("空间聚类每帧最多 2000 个目标，请选择轮转编组。");

    // Use the same horizontal radar plane as the plot. Scale before subtracting
    // so even finite distances close to DBL_MAX cannot overflow the norm.
    struct Point { double x, y, score; };
    QVector<Point> points;
    double radius = 1;
    for (const auto &r : std::as_const(p.rows)) {
        if (r.index < 0 || r.index >= data.observations.size()) return QStringLiteral("观测索引无效。");
        const auto &o = data.observations.at(r.index);
        const auto az = o.value(Azimuth);
        const auto el = o.value(Elevation).value_or(0);
        const auto d = o.value(Distance);
        if (!az || !(*az >= 0 && *az < 360) || !(std::abs(el) <= 90) || !d || !std::isfinite(*d) || *d < 0)
            return QStringLiteral("空间聚类要求有效的方位、距离和可选俯仰。");
        const double h = *d * std::cos(qDegreesToRadians(el));
        radius = std::max(radius, h);
        points.append({h * std::sin(qDegreesToRadians(*az)), h * std::cos(qDegreesToRadians(*az)), r.score() / 100.});
    }
    for (auto &v : points) { v.x /= radius; v.y /= radius; }
    const auto cost = [&](int i, int j) {
        const auto &a = points.at(i), &b = points.at(j);
        return s.spatialWeight * .5 * std::hypot(a.x - b.x, a.y - b.y)
             + (1 - s.spatialWeight) * std::abs(a.score - b.score);
    };

    // Seed from rank one, then take the farthest unseeded point. Rank breaks ties.
    QVector<int> centers;
    QVector<double> nearest(n, std::numeric_limits<double>::infinity());
    int next = 0;
    for (int g = 0; g < k; ++g) {
        if (stop) return QStringLiteral("已取消");
        centers.append(next);
        nearest[next] = -1;
        for (int i = 0; i < n; ++i) nearest[i] = std::min(nearest.at(i), cost(i, next));
        next = int(std::max_element(nearest.cbegin(), nearest.cend()) - nearest.cbegin());
    }
    for (int pass = 1; pass <= 20; ++pass) {
        p.iterations = pass;
        QVector<QVector<int>> members(k);
        QVector<int> assigned(n, -1), order;
        QVector<double> margin(n);
        for (int g = 0; g < k; ++g) {
            assigned[centers.at(g)] = g;
            members[g].append(centers.at(g));
        }
        // Reserve the medoids, then give points with few good alternatives priority.
        for (int i = 0; i < n; ++i) {
            if (stop) return QStringLiteral("已取消");
            if (assigned.at(i) >= 0) continue;
            double best = 2, second = 2;
            for (int center : std::as_const(centers)) {
                const auto d = cost(i, center);
                if (d < best) { second = best; best = d; }
                else second = std::min(second, d);
            }
            margin[i] = second - best;
            order.append(i);
        }
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return margin.at(a) > margin.at(b); });
        for (int i : std::as_const(order)) {
            if (stop) return QStringLiteral("已取消");
            double best = 2;
            int chosen = -1;
            for (int g = 0; g < k; ++g) {
                if (members.at(g).size() >= s.capacity) continue;
                const double d = cost(i, centers.at(g));
                if (d < best) { best = d; chosen = g; }
            }
            if (chosen < 0) return QStringLiteral("分组容量不足。");
            members[chosen].append(i);
            assigned[i] = chosen;
        }
        bool stable = true;
        for (int g = 0; g < k; ++g) {
            double best = std::numeric_limits<double>::infinity();
            int medoid = centers.at(g);
            for (int i : members.at(g)) {
                if (stop) return QStringLiteral("已取消");
                double sum = 0;
                for (int j : members.at(g)) sum += cost(i, j);
                if (sum < best || (sum == best && i < medoid)) { best = sum; medoid = i; }
            }
            stable &= medoid == centers.at(g);
            centers[g] = medoid;
        }
        for (int i = 0; i < n; ++i) p.rows[i].group = assigned.at(i) + 1;
        if (stable) break;
    }
    return {};
}
} // namespace radar::course

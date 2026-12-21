"""Summarize course_comparison outputs using only the Python standard library."""
import csv
import math
import sys
from collections import Counter, defaultdict
from itertools import combinations
from pathlib import Path
from statistics import mean, median, pstdev


def read(folder, name):
    with (folder / name).open(encoding="utf-8", newline="") as stream:
        yield from csv.DictReader(stream)


def save(folder, name, data):
    with (folder / name).open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, list(data[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(data)


def ranks(rows, reference):
    # Compare final ranks, including the software's unsigned-ID tie break.
    n = len(rows)
    ideal = sorted(rows, key=lambda r: (float(r["future_distance"]), int(r["id"])))
    idx = {row["id"]: i for i, row in enumerate(ideal)}
    order = [idx[row["id"]] for row in rows]
    assert len(idx) == n == 32 and sorted(order) == list(range(n))
    rho = 1 - 6 * sum((i - j) ** 2 for i, j in enumerate(order)) / (n * (n*n - 1))
    tau = 1 - 4 * sum(a > b for a, b in combinations(order, 2)) / (n * (n-1))
    dcg = lambda seq: sum((n-j) / math.log2(i+2) for i, j in enumerate(seq[:5]))
    top = {r["id"] for r in rows[:5]}
    return dict(spearman=rho, kendall=tau, ndcg5=dcg(order)/dcg(list(range(n))),
                top5=sum(j < 5 for j in order[:5])/5, overlap_weighted=len(top & reference)/5)


def center(points):
    return tuple(map(mean, zip(*points)))


def kmeans(points):
    # Deterministic farthest-first, no capacity constraint, retain empty centers.
    centers = [points[0]]
    while len(centers) < 8:
        centers.append(max(points, key=lambda p: min(math.dist(p, c) for c in centers)))
    for _ in range(50):
        labels = [min(range(8), key=lambda i: math.dist(p, centers[i])) for p in points]
        new = [center([p for p, label in zip(points, labels) if label == i])
               if i in labels else centers[i] for i in range(8)]
        if new == centers:
            break
        centers = new
    return labels


def grouping(points, labels, reference):
    groups = defaultdict(list)
    for point, label in zip(points, labels):
        groups[label].append(point)
    centers = {k: center(v) for k, v in groups.items()}
    scatter = {k: mean(math.dist(centers[k], p) for p in v) for k, v in groups.items()}
    db = mean(max((scatter[a] + scatter[b]) / math.dist(centers[a], centers[b])
                  for b in groups if a != b) for a in groups)
    silhouette = []
    for p, label in zip(points, labels):
        size = len(groups[label])
        if size == 1:
            silhouette.append(0)
            continue
        a = sum(math.dist(p, q) for q in groups[label]) / (size-1)
        b = min(mean(math.dist(p, q) for q in group) for k, group in groups.items() if k != label)
        silhouette.append((b-a)/max(a,b) if max(a,b) else 0)
    count = lambda seq: sum(math.comb(v, 2) for v in Counter(seq).values())
    expected = count(labels) * count(reference) / math.comb(len(labels), 2)
    ari = (count(zip(labels, reference)) - expected) / ((count(labels)+count(reference))/2 - expected)
    sizes = list(map(len, groups.values())) + [0]*(8-len(groups))
    return dict(silhouette=mean(silhouette), db=db, cv=pstdev(sizes)/mean(sizes),
                ari_vs_round_robin=ari, excess=sum(max(0, s-4) for s in sizes))


def main(folder):
    records = defaultdict(list)
    for row in read(folder, "predictions.csv"):
        records[row["seed"], row["variant"]].append(row)
    assert len(records) == 50
    scores, clusters, memberships = [], [], []
    for (seed, variant), rows in records.items():
        reference = {r["id"] for r in records[seed, "weighted"][:5]}
        scores.append(dict(seed=seed, variant=variant, **ranks(rows, reference)))
        if variant != "weighted":
            continue
        points = []
        for row in rows:
            h = float(row["distance"]) * math.cos(math.radians(float(row["elevation"])))
            a = math.radians(float(row["azimuth"]))
            points.append((h*math.sin(a), h*math.cos(a)))
        rr = [int(r["group"]) for r in rows]
        medoids = {r["id"]: int(r["group"]) for r in records[seed, "medoids"]}
        methods = {"round_robin": rr, "greedy_fill": [i//4 + 1 for i in range(len(rows))],
                   "kmeans": [i+1 for i in kmeans(points)], "medoids": [medoids[r["id"]] for r in rows]}
        for name, labels in methods.items():
            clusters.append(dict(seed=seed, method=name, **grouping(points, labels, rr)))
        for i, row in enumerate(rows):
            memberships.append(dict(seed=seed, id=row["id"], **{k: v[i] for k, v in methods.items()}))
    save(folder, "ranking.csv", scores)
    save(folder, "clusters.csv", clusters)
    save(folder, "membership.csv", memberships)
    for data in (scores, clusters):
        fields = list(data[0])
        print(*fields[1:])
        for key in dict.fromkeys(row[fields[1]] for row in data):
            subset = [row for row in data if row[fields[1]] == key]
            print(key, *(round(mean(row[f] for row in subset), 4) for f in fields[2:]))
    times = defaultdict(list)
    for row in read(folder, "runtime.csv"):
        times[row["targets"], row["algorithm"]].append(int(row["microseconds"]))
    for key, values in times.items():
        assert len(values) == 20
        print(*key, "median_us", median(values), "p95_us", sorted(values)[18])


if __name__ == "__main__":
    main(Path(sys.argv[1]))

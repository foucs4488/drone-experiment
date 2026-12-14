"""Compare matched experiment runs and plot the classroom recording results."""

import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import statistics

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def read(directory, name):
    with (directory / name).open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def verify(before, after):
    for exact in ("scenario-truth.csv", "ranking-scores.csv", "ranking-summary.csv", "grouping-members.csv"):
        if (before / exact).read_bytes() != (after / exact).read_bytes():
            raise ValueError(f"Result mismatch after optimization: {exact}")
    left = read(before, "grouping-summary.csv")
    right = read(after, "grouping-summary.csv")
    if len(left) != len(right):
        raise ValueError("Grouping experiment row counts differ")
    numeric = {"silhouette", "davies_bouldin", "load_cv", "within_distance", "between_distance", "ari_vs_default"}
    for previous, current in zip(left, right):
        for field, value in previous.items():
            if field == "elapsed_ms" or value == current[field]:
                continue
            if not (field in numeric and value and current[field] and
                    math.isclose(float(value), float(current[field]), rel_tol=2e-12, abs_tol=2e-12)):
                raise ValueError(f"Grouping metric mismatch: {field}")
    prior_perf = read(before, "performance-summary.csv")
    this_perf = read(after, "performance-summary.csv")
    keys = ("algorithm", "n", "k", "capacity", "seed", "input_sha256", "runs", "max_iterations", "converged_runs", "status")
    if [tuple(row[key] for key in keys) for row in prior_perf] != [tuple(row[key] for key in keys) for row in this_perf]:
        raise ValueError("Performance benchmark inputs, correctness or iteration counts differ")
    for row in (*right, *this_perf):
        digest = row["input_sha256"]
        if hashlib.sha256((after / f"{digest}.csv").read_bytes()).hexdigest() != digest:
            raise ValueError(f"Input hash mismatch: {digest}")
    return {"ranking_rows": len(read(after, "ranking-summary.csv")), "grouping_rows": len(right),
            "performance_cases": len(this_perf), "matched_grouping_assignment": True, "matched_ranking_bytes": True}


def make_chart(before, after, output):
    figure, axes = plt.subplots(1, 3, figsize=(13, 4.2), layout="constrained")
    ranking = read(after, "ranking-summary.csv")
    grouping = read(after, "grouping-summary.csv")
    for axis, rows, names, y, title in (
        (axes[0], ranking, ["rule", "wsm", "topsis"], "ndcg_at_k", "Ranking · NDCG@10"),
        (axes[1], grouping, ["greedy", "kmeans", "kmedoids"], "silhouette", "Grouping · silhouette"),
    ):
        samples = [[float(row[y]) for row in rows if row["case"] == "default" and row["method"] == name]
                   for name in names]
        axis.bar(names, [statistics.mean(values) for values in samples],
                 yerr=[statistics.stdev(values) for values in samples], capsize=4,
                 color=("#6288ad", "#2a9d8f", "#e49b54"))
        axis.set_title(title)
        axis.axhline(0, color="#303840", linewidth=0.8)
        for index, values in enumerate(samples):
            axis.scatter([index] * len(values), values, color="#182630", s=13, zorder=3)
    axis = axes[2]
    for directory, label, marker in ((before, "Before", "o"), (after, "After", "s")):
        rows = [row for row in read(directory, "performance-summary.csv") if row["algorithm"] == "kmedoids"]
        axis.plot([int(row["n"]) for row in rows], [float(row["p95_ms"]) for row in rows], marker=marker, label=label)
    axis.set(xscale="log", yscale="log", xlabel="Observations", ylabel="P95 (ms)", title="Exact K-Medoids metrics")
    axis.legend(frameon=False)
    for axis in axes:
        axis.grid(axis="y", alpha=0.24)
        axis.set_axisbelow(True)
    figure.suptitle("Synthetic recorder fixture · three quality seeds, five repetitions per scale")
    figure.savefig(output, dpi=160)
    plt.close(figure)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print(json.dumps(verify(args.before, args.after), indent=2))
    make_chart(args.before, args.after, args.output)


if __name__ == "__main__":
    main()

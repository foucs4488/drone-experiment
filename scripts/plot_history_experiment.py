"""Render the trajectory and residual comparison from the C++ experiment CSVs."""

import argparse
import csv
from collections import defaultdict
from pathlib import Path

import matplotlib.pyplot as plt


def render(folder: Path) -> None:
    tracks = defaultdict(list)
    with (folder / "series.csv").open(encoding="utf-8", newline="") as source:
        for row in csv.DictReader(source):
            tracks[row["source"], row["track_id"]].append((float(row["x_m"]), float(row["y_m"])))
    with (folder / "filter.csv").open(encoding="utf-8", newline="") as source:
        metrics = list(csv.DictReader(source))

    plt.rcParams.update({"font.family": "DejaVu Sans", "axes.spines.top": False, "axes.spines.right": False})
    fig, axes = plt.subplots(1, 2, figsize=(9.7, 4.2), layout="constrained")
    for axis, data, title, color in zip(
        axes, ["ngsim", "simulation"],
        ["US-101 video-derived trajectories", "Built-in simulation (seed 42)"], ["#007969", "#245caa"]
    ):
        for (source, _track), points in tracks.items():
            if source != data:
                continue
            x, y = zip(*points)
            axis.plot(x, y, linewidth=1, alpha=0.35, marker=".", markersize=2, color=color)
        axis.set(title=title, xlabel="Local horizontal X (m)", ylabel="Local horizontal Y (m)", aspect="equal")
        axis.grid(alpha=0.2)
    fig.suptitle("Trajectory projections | independent axis scales")
    fig.savefig(folder / "trajectories.png", dpi=170)
    plt.close(fig)

    fig, axes = plt.subplots(1, 3, figsize=(10, 3.4), sharey=True, layout="constrained")
    for axis, interval in zip(axes, [100, 200, 500]):
        for method, label, color in [("raw", "Raw observations", "#617582"), ("alpha_beta", "Alpha-beta", "#007969")]:
            points = [row for row in metrics if int(row["interval_ms"]) == interval and row["method"] == method]
            axis.plot([float(row["sigma_m"]) for row in points], [float(row["position_rmse_m"]) for row in points],
                      marker="o", color=color, label=label)
        axis.set(title=f"{interval} ms sampling", xlabel="Injected noise SD per axis (m)")
        axis.grid(alpha=0.2)
    axes[0].set_ylabel("Position RMSE (m)")
    axes[-1].legend(loc="upper left", frameon=False, fontsize=8)
    fig.suptitle("NGSIM position reference | fixed-seed measurement noise")
    fig.savefig(folder / "position-rmse.png", dpi=170)
    plt.close(fig)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    render(parser.parse_args().folder)

"""Convert the UZH-FPV indoor_forward_3 optical reference to a history CSV."""

import argparse
import csv
from dataclasses import dataclass
from datetime import datetime
import hashlib
import io
import json
import math
from pathlib import Path
import statistics
import zipfile

SOURCE = "https://rpg.ifi.uzh.ch/datasets/uzh-fpv-newer-versions/raw/indoor_forward_3.zip"
ARCHIVE_SHA256 = "a180ad4f956132010df1c4c0ac049069904f7a86092664422943b9041ba07f21"
MEMBER = "indoor_forward_3/leica.txt"
GAP_MS = 500


@dataclass(frozen=True)
class Point:
    time: datetime
    position: tuple[float, float, float]


def parse(text: str) -> tuple[list[Point], int, list[dict]]:
    points = []
    ignored = 0
    rejected = []
    for line_number, line in enumerate(text.splitlines(), 1):
        if not line.startswith("3,"):
            ignored += 1
            continue
        try:
            fields = next(csv.reader([line], strict=True))
            if len(fields) != 18 or fields[2:4] != ["%R1Q", "2082"] or fields[7:9] != ["%R1P", "0"]:
                raise ValueError("Unrecognized Leica measurement")
            request_id, command = fields[4].split(":", 1)
            response_id, code = fields[9].split(":", 1)
            if request_id != response_id or command != "10000" or code not in {"0", "1284"}:
                raise ValueError("Unmatched request or unsupported Leica result")
            timestamp = datetime.fromisoformat(fields[1])
            if timestamp.tzinfo is not None:
                raise ValueError("Unexpected timezone in Leica logger time")
            xyz = tuple(map(float, fields[10:13]))
            if not all(map(math.isfinite, xyz)) or not any(xyz):
                raise ValueError("No valid Leica position")
            if points and timestamp <= points[-1].time:
                raise ValueError("Non-increasing measurement time")
            points.append(Point(timestamp, xyz))
        except (ValueError, csv.Error) as error:
            rejected.append({"line": line_number, "reason": str(error)})
    return points, ignored, rejected


def elapsed_ms(value: datetime, origin: datetime) -> int:
    delta = value - origin
    return (delta.days * 86400 + delta.seconds) * 1000 + delta.microseconds // 1000


def convert(points: list[Point]) -> tuple[bytes, dict]:
    if not points:
        raise ValueError("The source contains no usable optical positions")
    stream = io.StringIO(newline="")
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(("elapsed_ms", "track_id", "x_m", "y_m", "altitude_m", "speed_mps", "heading_deg"))
    origin = points[0].time
    track = 1
    intervals = []
    speeds = []
    errors = []
    segment_index = 0
    distances = 0.0
    for i, point in enumerate(points):
        speed = heading = None
        elapsed = elapsed_ms(point.time, origin)
        if i:
            previous = points[i - 1]
            dt = elapsed_ms(point.time, previous.time)
            if dt <= 0:
                raise ValueError("Two positions map to one millisecond")
            if dt > GAP_MS:
                track += 1
                segment_index = 0
            else:
                intervals.append(dt)
                dx, dy, dz = (a - b for a, b in zip(point.position, previous.position))
                segment_distance = math.hypot(dx, dy, dz)
                distances += segment_distance
                speed = 1000 * segment_distance / dt
                speeds.append(speed)
                if dx or dy:
                    heading = math.degrees(math.atan2(dx, dy)) % 360.0
                if segment_index % 2 == 1 and i + 1 < len(points):
                    following = points[i + 1]
                    after = elapsed_ms(following.time, point.time)
                    if 0 < after <= GAP_MS:
                        fraction = dt / (dt + after)
                        predicted = tuple(a + fraction * (b - a) for a, b in zip(previous.position, following.position))
                        errors.append(math.dist(predicted, point.position))
        values = (*point.position, speed, heading)
        writer.writerow((elapsed, f"uzh-leica-{track:02}", *("" if v is None else format(v, ".9f") for v in values)))
        segment_index += 1
    return stream.getvalue().encode(), {
        "tracks": track,
        "duration_ms": elapsed_ms(points[-1].time, origin),
        "gap_threshold_ms": GAP_MS,
        "within_track_step_median_ms": statistics.median(intervals) if intervals else None,
        "within_track_max_speed_mps": max(speeds, default=None),
        "within_track_distance_m": distances,
        "linear_interpolation_holdout_count": len(errors),
        "linear_interpolation_holdout_rmse_m": math.sqrt(statistics.mean(e * e for e in errors)) if errors else None,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path, help="New directory for the CSV and validation report")
    args = parser.parse_args()
    try:
        archive_bytes = args.archive.read_bytes()
        if hashlib.sha256(archive_bytes).hexdigest() != ARCHIVE_SHA256:
            raise ValueError("The original archive does not match the documented source snapshot")
        with zipfile.ZipFile(io.BytesIO(archive_bytes)) as archive:
            original = archive.read(MEMBER)
        points, ignored, rejected = parse(original.decode("utf-8"))
        converted, evaluation = convert(points)
        report = dict(evaluation, source=SOURCE, license="CC BY-NC-SA 3.0",
                      archive_sha256=ARCHIVE_SHA256, member=MEMBER,
                      member_sha256=hashlib.sha256(original).hexdigest(),
                      csv_sha256=hashlib.sha256(converted).hexdigest(),
                      rows=len(points), ignored_non_measurements=ignored, rejected=rejected)
        args.output.mkdir()
        (args.output / "uzh-leica-indoor-forward-3.csv").write_bytes(converted)
        with (args.output / "conversion.json").open("w", encoding="utf-8", newline="\n") as stream:
            json.dump(report, stream, ensure_ascii=False, indent=2)
            stream.write("\n")
    except (OSError, ValueError, zipfile.BadZipFile, KeyError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()

"""Check conversion semantics and byte reproducibility for the bundled UZH sample."""

from datetime import datetime, timedelta
import csv
import hashlib
import io
import json
from pathlib import Path
import sys
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from convert_uzh_leica import ARCHIVE_SHA256, MEMBER, Point, convert, parse


class LeicaConversionTest(unittest.TestCase):
    def test_units_time_heading_and_gap(self):
        t = datetime(2018, 10, 29, 14, 37, 12)
        points = [Point(t, (1.0, 2.0, -3.0)),
                  Point(t + timedelta(milliseconds=100), (1.3, 2.0, -2.6)),
                  Point(t + timedelta(milliseconds=200), (1.6, 2.0, -2.2)),
                  Point(t + timedelta(milliseconds=800), (2.0, 2.0, -2.2))]
        payload, report = convert(points)
        first, second, _, final = csv.DictReader(io.StringIO(payload.decode()))
        self.assertEqual(first["elapsed_ms"], "0")
        self.assertEqual(first["speed_mps"], "")
        self.assertEqual(float(first["altitude_m"]), -3.0)
        self.assertEqual(second["elapsed_ms"], "100")
        self.assertAlmostEqual(float(second["speed_mps"]), 5.0)
        self.assertEqual(float(second["heading_deg"]), 90.0)
        self.assertEqual(final["track_id"], "uzh-leica-02")
        self.assertEqual(final["speed_mps"], "")
        self.assertEqual(report["tracks"], 2)
        self.assertAlmostEqual(report["linear_interpolation_holdout_rmse_m"], 0.0)

    def test_official_bytes_and_record_accounting(self):
        directory = ROOT / "data" / "samples" / "uzh-fpv"
        archive = (directory / "uzh-indoor-forward-3.zip").read_bytes()
        self.assertEqual(hashlib.sha256(archive).hexdigest(), ARCHIVE_SHA256)
        with zipfile.ZipFile(io.BytesIO(archive)) as sample:
            original = sample.read(MEMBER)
        manifest = json.loads((directory / "conversion.json").read_text(encoding="utf-8"))
        self.assertEqual(hashlib.sha256(original).hexdigest(), manifest["member_sha256"])
        points, ignored, rejected = parse(original.decode())
        self.assertEqual((len(points), ignored, len(rejected)), (1545, 5, 117))
        self.assertEqual(rejected, manifest["rejected"])
        payload, report = convert(points)
        self.assertEqual(hashlib.sha256(payload).hexdigest(), manifest["csv_sha256"])
        self.assertEqual(payload, (directory / "uzh-leica-indoor-forward-3.csv").read_bytes())
        self.assertEqual(report["tracks"], 8)


if __name__ == "__main__":
    unittest.main()

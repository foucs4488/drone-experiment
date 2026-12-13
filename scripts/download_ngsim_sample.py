"""Fetch the exact documented public NGSIM sample from FHWA's portal."""

import argparse
import csv
import hashlib
import io
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.parse import urlencode
from urllib.request import urlopen

ENDPOINT = "https://data.transportation.gov/resource/8ect-6jqj.csv"
SHA256 = "4d4182319990ee13f3c9ded6793abab8488d629db716fc7428c42870c3c1d8de"
QUERY = {
    "$select": "vehicle_id,frame_id,global_time,local_x,local_y,v_vel,v_acc,v_class,location",
    "$where": "location = 'us-101' AND global_time >= 1118847015000 AND global_time < 1118847021000",
    "$order": "global_time,vehicle_id,frame_id,:id",
    "$limit": "20000",
}


def download(output: Path) -> None:
    with urlopen(f"{ENDPOINT}?{urlencode(QUERY)}", timeout=60) as response:
        payload = response.read(2 * 1024 * 1024 + 1)
    digest = hashlib.sha256(payload).hexdigest()
    if digest != SHA256:
        raise ValueError(f"Official response differs from the recorded snapshot: {digest}")
    with io.StringIO(payload.decode("utf-8"), newline="") as stream:
        rows = sum(1 for _ in csv.DictReader(stream))
    if rows != 6189:
        raise ValueError(f"Unexpected record count: {rows}")
    with NamedTemporaryFile(dir=output.parent, delete=False) as stream:
        temporary = Path(stream.name)
        stream.write(payload)
    try:
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)
    print(f"{rows} records; SHA-256 {digest}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()
    try:
        download(arguments.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")

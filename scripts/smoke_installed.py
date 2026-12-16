"""Start the installed radar and GUI together and verify loopback reception."""

import argparse
import socket
import subprocess
import time
from pathlib import Path


def allocate_port_pair():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as radar:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as center:
            radar.bind(("127.0.0.1", 0))
            center.bind(("127.0.0.1", 0))
            return radar.getsockname()[1], center.getsockname()[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bin_dir", type=Path)
    parser.add_argument("screenshot", type=Path)
    args = parser.parse_args()
    args.screenshot.parent.mkdir(parents=True, exist_ok=True)
    radar_port, center_port = allocate_port_pair()
    ports = ["--radar-port", str(radar_port), "--center-port", str(center_port)]
    processes = []
    try:
        center = subprocess.Popen(
            [str(args.bin_dir / "CommandCenter"), *ports, "--allow-multiple", "--exit-after-ms", "4900",
             "--screenshot", str(args.screenshot)],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding="utf-8",
        )
        processes.append(center)
        time.sleep(0.4)
        radar = subprocess.Popen(
            [str(args.bin_dir / "RadarSimulator"), *ports, "--exit-after-ms", "3900"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding="utf-8",
        )
        processes.append(radar)
        center_output, center_errors = center.communicate(timeout=15)
        radar_output, radar_errors = radar.communicate(timeout=10)
    finally:
        for process in processes:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=5)
    print(center_output + center_errors + radar_output + radar_errors, end="")
    if (center.returncode != 0 or radar.returncode != 0 or
            "STATUS_RECEIVED 1" not in center_output or not radar_output.startswith("READY ") or
            not args.screenshot.is_file()):
        raise SystemExit("Installed apps did not complete the UDP smoke test")


if __name__ == "__main__":
    main()

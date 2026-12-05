#!/usr/bin/env python3
"""Stage the ESP-Claw firmware images for the HTTPS web flasher.

The flasher page lives in docs/public/flasher and is served at /flasher/ by the
docs site. This script copies the current build's partition images next to the
page and stamps the manifests with the git describe version.

Usage:
    python tools/web_flasher/package.py
    python tools/web_flasher/package.py --build-dir application/edge_agent/build
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUILD_DIR = REPO_ROOT / "application" / "edge_agent" / "build"
DEFAULT_OUT_DIR = REPO_ROOT / "docs" / "public" / "flasher"

IMAGES = {
    "bootloader/bootloader.bin": "bootloader.bin",
    "partition_table/partition-table.bin": "partition-table.bin",
    "ota_data_initial.bin": "ota_data_initial.bin",
    "edge_agent.bin": "edge_agent.bin",
    "system.bin": "system.bin",
    "storage.bin": "storage.bin",
}


def git_version() -> str:
    try:
        return subprocess.check_output(
            ["git", "describe", "--tags", "--always", "--dirty"],
            cwd=REPO_ROOT,
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        return "dev"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    args = parser.parse_args()

    firmware_dir = args.out_dir / "firmware"
    firmware_dir.mkdir(parents=True, exist_ok=True)

    missing = [src for src in IMAGES if not (args.build_dir / src).is_file()]
    if missing:
        print("Missing build artifacts under", args.build_dir)
        for src in missing:
            print("  -", src)
        print("Build the firmware first: cd application/edge_agent && idf.py build")
        return 1

    for src, dst in IMAGES.items():
        shutil.copy2(args.build_dir / src, firmware_dir / dst)
        size = (firmware_dir / dst).stat().st_size
        print(f"{dst:26} {size:>9,} bytes")

    version = git_version()
    for name in ("manifest.json", "manifest-full.json"):
        path = args.out_dir / name
        manifest = json.loads(path.read_text(encoding="utf-8"))
        manifest["version"] = version
        path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    (firmware_dir / "version.txt").write_text(version + "\n", encoding="utf-8")
    print("Version:", version)
    print("Flasher ready:", args.out_dir)
    print("Deploy the docs site (HTTPS) and open /flasher/ on a desktop Chrome/Edge.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

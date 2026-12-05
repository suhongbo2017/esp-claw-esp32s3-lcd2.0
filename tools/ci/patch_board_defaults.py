#!/usr/bin/env python3
"""Force the generated board defaults to the 16 MB flash layout for CI.

`idf.py bmgr` regenerates components/gen_bmgr_codes/board_manager.defaults
from the board template (32 MB). The project runs on N16R8 boards, so replace
the flash-size/partition entries before CMake configures the project.
"""

from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULTS = REPO_ROOT / "application" / "edge_agent" / "components" / "gen_bmgr_codes" / "board_manager.defaults"


def main() -> int:
    if not DEFAULTS.is_file():
        print(f"missing: {DEFAULTS}")
        return 1

    lines = []
    for line in DEFAULTS.read_text(encoding="utf-8").splitlines():
        if line.startswith("CONFIG_ESPTOOLPY_FLASHSIZE_"):
            continue
        if line.startswith("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="):
            line = 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_16MB.csv"'
        lines.append(line)
    if "CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y" not in lines:
        lines.append("CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y")

    DEFAULTS.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"patched {DEFAULTS}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

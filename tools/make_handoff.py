#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the UI handoff ZIP in dist/ from the repository and a built kbm_probe.

usage: make_handoff.py KBM_PROBE
"""
import json
import re
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FILES = ["LICENSE", "docs/UI-CONTRACT.md", "CHANGELOG.md", "fixtures/default.cfg", "ui/keyglyph-map.json"]


def main(probe):
    version = re.search(r"VERSION (\d+\.\d+\.\d+)", (ROOT / "CMakeLists.txt").read_text())[1]
    entries = {name: (ROOT / name).read_bytes() for name in FILES}
    # The whole include tree: ui.hpp includes the others, so a subset would not compile.
    for header in sorted((ROOT / "include" / "kbm").glob("*.hpp")):
        entries[str(header.relative_to(ROOT))] = header.read_bytes()
    for replay in sorted((ROOT / "fixtures").glob("*.replay")):
        output = subprocess.run([probe, "--fps", "60", "--ui"], check=True, capture_output=True,
                                input=replay.read_bytes()).stdout
        for line in output.splitlines():
            json.loads(line)
        entries[replay.stem + ".jsonl"] = output

    target = ROOT / "dist" / f"kbm-ui-handoff-{version}.zip"
    target.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in sorted(entries.items()):
            # A fixed date makes the archive reproducible.
            info = zipfile.ZipInfo(f"kbm-ui-handoff-{version}/{name}", (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            archive.writestr(info, data)
    print(target)
    for name in sorted(entries):
        print(f"  {name} ({len(entries[name])} bytes)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(str(Path(sys.argv[1]).resolve()))

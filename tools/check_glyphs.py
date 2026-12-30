#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check ui/keyglyph-map.json against the input core and the KeyGlyph pack.

usage: check_glyphs.py KBM_PROBE   (reads the repository it lives in; writes nothing)
"""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACK = ROOT / "assets" / "KeyGlyph"


def run(probe, *options):
    return subprocess.run([probe, *options], check=True, capture_output=True, text=True).stdout


def default_bindings(text):
    """Yield (section, action, key name) from the default configuration."""
    section = ""
    for line in text.splitlines():
        line = line.removeprefix("# ")  # Inherited bindings in version 2.
        if line.startswith("["):
            section = line.strip("[]")
        elif section.startswith("bindings.") and " = " in line:
            action, keys = line.split(" = ")
            for key in keys.split(", "):
                # LCtrl+E:hold needs artwork for both physical keys.
                for part in key.partition(":")[0].split("+"):
                    if part != "none":
                        yield section.removeprefix("bindings."), action, part


def main(probe):
    errors = []
    mapping = json.loads((ROOT / "ui" / "keyglyph-map.json").read_text())
    manifest = json.loads((PACK / "manifest.json").read_text())
    glyphs, unmapped = mapping["glyphs"], mapping["unmapped"]
    keys = dict(line.split("\t") for line in run(probe, "--list-keys").splitlines())

    if mapping["asset_version"] != manifest["version"]:
        errors.append(f"map is for pack {mapping['asset_version']}, found {manifest['version']}")
    if set(glyphs) & set(unmapped):
        errors.append("a glyph is both mapped and unmapped")
    if set(glyphs) | set(unmapped) != set(keys.values()):
        errors.append(f"map and core disagree on: {sorted((set(glyphs) | set(unmapped)) ^ set(keys.values()))}")

    # Flight and lean need dedicated keypad legends even when the probe
    # prints a compact layout. Number-row icons would give the wrong hint.
    for digit in range(4, 10):
        key, glyph = f"Kp{digit}", f"kp{digit}"
        if keys.get(key) != glyph or glyphs.get(glyph) != f"numpad_{digit}":
            errors.append(f"{key}: expected a distinct keypad asset for {glyph}")

    for glyph, asset in glyphs.items():
        icon = manifest["icons"].get(asset)
        if icon is None:
            errors.append(f"{glyph}: {asset} is not in the manifest")
            continue
        files = [f"{state}/{icon[kind]}" for state in ("idle", "pressed") for kind in ("svg", "png")]
        for name in [*files, icon["hold"]]:
            path = PACK / name
            if not path.is_file() or path.stat().st_size == 0:
                errors.append(f"{glyph}: missing {name}")

    configs = {"standard": run(probe, "--print-default-config")}
    # Older probes expose only a single layout.
    if "[keyboard]" in configs["standard"]:
        configs["compact"] = run(probe, "--print-default-config", "compact")
    counts = {}
    for layout, config in configs.items():
        counts[layout] = 0
        for context, action, key in default_bindings(config):
            counts[layout] += 1
            if keys.get(key) not in glyphs:
                errors.append(f"{layout}: default binding {context}.{action} = {key} has no asset")
        if not counts[layout]:
            errors.append(f"{layout}: no default bindings found")

    for error in errors:
        print("error:", error, file=sys.stderr)
    print(f"{len(glyphs)} glyphs mapped, {len(unmapped)} without an asset, {counts} default bindings checked")
    if not errors and (ROOT / "tools/check_prompt_map.py").is_file():
        from check_prompt_map import check
        check(probe)
    return 1 if errors else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))

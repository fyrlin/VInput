#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Flatten the local KeyGlyph SVGs into an experimental 64 px rectangle grid."""
import json
import re
import struct
import sys
import tempfile
import zlib
from collections import Counter
from itertools import groupby
from pathlib import Path

sys.dont_write_bytecode = True
import svg  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "assets/KeyGlyph"
SIZE, SCALE = 64, 4
STATES = {"idle": None, "pressed": None, "half": 0.5, "complete": 1.0}


def distance(a, b):
    return sum((x-y)**2 for x, y in zip(a, b))


def palette(pixels):
    """Farthest-first seeds, followed by weighted colour means."""
    weights = Counter(c for line in pixels for c in line if c is not None)
    if not weights:
        raise ValueError("Empty artwork")
    centers = [max(weights, key=weights.get)]
    for _ in range(min(3, len(weights))-1):
        centers.append(max(weights, key=lambda c: min(distance(c, p) for p in centers)))
    for _ in range(16):
        groups = {c: min(centers, key=lambda p: distance(c, p)) for c in weights}
        updated = []
        for center in centers:
            group = [c for c in weights if groups[c] == center]
            total = sum(weights[c] for c in group)
            updated.append(tuple(round(sum(c[i]*weights[c] for c in group)/total) for i in range(3)))
        if updated == centers:
            break
        centers = updated
    return {c: min(centers, key=lambda p: distance(c, p)) for c in weights}


def flatten(pixels):
    """Run-length encode each scanline, extending aligned runs vertically."""
    colors = palette(pixels)
    layers = {color: [] for color in sorted(set(colors.values()))}
    previous = {}
    for y, line in enumerate(pixels):
        current, x = {}, 0
        for color, group in groupby(map(colors.get, line)):
            end = x + sum(1 for _ in group)
            if color:
                key = (color, x, end)
                rect = previous.get(key)
                if rect is None:
                    rect = [x, y, end-x, 1]
                    layers[color].append(rect)
                else:
                    rect[3] += 1
                current[key] = rect
            x = end
        previous = current
    return [{"color": "#" + bytes(k).hex(), "rects": v} for k, v in layers.items()]


def expand(layers, size):
    """Decode and validate the shape data before measuring the preview."""
    if not 1 <= len(layers) <= 3:
        raise ValueError("Expected one to three layers")
    pixels = [[None] * size for _ in range(size)]
    for layer in layers:
        color = svg.rgb(layer["color"])
        for x, y, w, h in layer["rects"]:
            if min(x, y) < 0 or min(w, h) <= 0 or x+w > size or y+h > size:
                raise ValueError("Rectangle outside the cell")
            for line in pixels[y:y+h]:
                if any(line[x:x+w]):
                    raise ValueError("Overlapping rectangles")
                line[x:x+w] = [color] * w
    return pixels


def preview(pixels, scale=SCALE):
    """Box-filter to straight RGBA. Count transparent samples in alpha only."""
    size = len(pixels)
    result = []
    for y in range(0, size, scale):
        lines = pixels[y:y+scale]
        for x in range(0, size, scale):
            samples = [c for line in lines for c in line[x:x+scale] if c is not None]
            if samples:
                result.append((*[round(sum(v)/len(samples)) for v in zip(*samples)],
                               round(255*len(samples)/(scale*scale))))
            else:
                result.append((0, 0, 0, 0))
    return result


def compare(before, after):
    """RGB error weighted by coverage, in 8-bit channel units."""
    if len(before) != len(after) or not before:
        raise ValueError("Unequal or empty previews")
    total = coverage = peak = above = 0
    diff = []
    for a, b in zip(before, after):
        if a[3] != b[3]:
            raise ValueError("Flattening changed the silhouette")
        err = [abs(a[i]-b[i]) for i in range(3)]
        if a[3]:
            coverage += a[3]
            total += sum(err)*a[3]
            peak = max(peak, *err)
            above += max(err) > 8
        diff.append((*[min(255, v*8) for v in err], a[3]))
    return {"mae": round(total/(3*coverage), 3), "peak": peak, "over8": above}, diff


def png(rgba, width=SIZE):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name+data))
    header = struct.pack(">IIBBBBB", width, len(rgba)//width, 8, 6, 0, 0, 0)
    raw = b"".join(b"\0" + b"".join(map(bytes, rgba[i:i+width])) for i in range(0, len(rgba), width))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


def save(directory, name, content):
    """Never follow a pre-existing output link or truncate a hard-linked source."""
    if Path(name).name != name or name in (".", ".."):
        raise ValueError("Expected a single filename")
    if directory.name == ".." or directory.parent != ROOT / "build":
        raise ValueError("Only build/ output is allowed")
    if directory.parent.is_symlink() or directory.is_symlink():
        raise ValueError("Refusing a linked output directory")
    directory.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=directory, delete=False) as tmp:
        tmp.write(content if isinstance(content, bytes) else content.encode("utf-8"))
    Path(tmp.name).replace(directory / name)


def convert(name, spec, output, padding):
    if not re.fullmatch(r"[a-zA-Z0-9_]+", name):
        raise ValueError("Invalid asset ID")
    images = {s: svg.parse((PACK / s / spec["svg"]).read_text()) for s in ("idle", "pressed")}
    ring = svg.parse((PACK / spec["hold"]).read_text())
    width, height = spec["width"], spec["height"]
    for icon in images.values():
        if svg.box(icon) != (0, 0, width/2, height/2):
            raise ValueError(f"{name} face does not match manifest")
    if svg.box(ring) != (-padding/2, -padding/2, width/2+padding, height/2+padding):
        raise ValueError(f"{name} ring does not fit")
    grid = SIZE*SCALE
    states, reports = {}, []
    for state, progress in STATES.items():
        overlay = ring if progress is not None else None
        icon = images.get(state, images["pressed"])
        source = svg.draw(icon, grid, overlay, progress or 0)
        layers = flatten(source)
        states[state] = layers
        a, b = preview(source), preview(expand(layers, grid))
        metrics, delta = compare(a, b)
        for suffix, image in (("source", a), ("flat", b), ("diff", delta)):
            save(output, f"{name}-{state}-{suffix}.png", png(image))
        _, _, w, h = svg.box(overlay if overlay is not None else icon)
        reports.append(dict(asset=name, state=state, colors=len(layers),
                            rectangles=sum(len(layer["rects"]) for layer in layers),
                            fit_px=[round(SIZE*d/max(w, h), 1) for d in (w, h)], **metrics))
    save(output, name + ".json", json.dumps(dict(version=1, grid=grid, states=states), separators=(",", ":"))+"\n")
    return reports


def page(reports):
    sections = ['''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>KeyGlyph at 64 px</title>
<style>
:root{color-scheme:dark;font:15px/1.5 system-ui;background:#191720;color:#fffaf0}
body{max-width:980px;margin:2em auto;padding:0 16px} h1{font-size:2rem;margin:0}
a{color:#ffb5d5}p{max-width:74ch;color:#d9d3dd}table{border-collapse:collapse;width:100%;
font-variant-numeric:tabular-nums}thead{position:sticky;top:0;background:#191720}
th,td{text-align:right;padding:8px}th:first-child{text-align:left}
tbody tr{border-top:1px solid #494054}tbody tr:hover{background:#302734}
img{display:block;width:64px;height:64px;margin:auto}td:nth-child(5){background:#100f15}
</style><h1>KeyGlyph at 64 px</h1>
<p>Inspect the sampled SVG, decoded flat shapes and absolute colour error amplified eight times.
Start with wide keys, mouse details and the progress ring at 100% zoom. The full list follows in order of mean error.
Select a name to read its shape data.</p>
<p><a href="#review">Detail checks</a> · <a href="#all">All states</a> · <a href="report.json">Measurement data</a></p>''']
    header = '''<table><thead><tr><th>Key</th><th>State</th><th>Source</th><th>Flat</th><th>8× diff</th>
<th>Fit (px)</th><th>Colours</th><th>Rects</th><th>Mean</th><th>Peak</th></tr></thead><tbody>'''

    def line(row):
        name, state = row["asset"], row["state"]
        imgs = ''.join(f'<td><img loading="lazy" src="{name}-{state}-{kind}.png" alt="{name} {state} {kind}"></td>'
                       for kind in ("source", "flat", "diff"))
        size = " × ".join(map(str, row["fit_px"]))
        return (f'<tr><th><a href="{name}.json">{name}</a></th><td>{state}</td>{imgs}<td>{size}</td>'
                f'<td>{row["colors"]}</td><td>{row["rectangles"]}</td>'
                f'<td>{row["mae"]:.3f}</td><td>{row["peak"]}</td></tr>')

    focus = [("space", "idle"), ("space", "half"), ("numpad_8", "half"), ("page_up", "complete"),
             ("mouse_wheel_down", "half"), ("mouse_side_1", "pressed"), ("mouse_middle", "complete")]
    cells = {(r["asset"], r["state"]): r for r in reports}
    sections.extend(['<h2 id="review">Detail checks</h2>', header])
    sections.extend(line(cells[k]) for k in focus if k in cells)
    sections.extend(['</tbody></table>', '<h2 id="all">All states</h2>', header])
    sections.extend(line(r) for r in sorted(reports, key=lambda r: -r["mae"]))
    return "\n".join(sections) + "</tbody></table></html>\n"


def main():
    manifest = json.loads((PACK / "manifest.json").read_text())
    output = ROOT / "build/glyph_shapes"
    reports = []
    for name, spec in manifest["icons"].items():
        reports.extend(convert(name, spec, output, manifest["hold_padding_px"]))
    save(output, "report.json", json.dumps(reports, indent=2)+"\n")
    save(output, "index.html", page(reports))
    worst = max(reports, key=lambda r: r["mae"])
    print(f'{len(reports)} previews. Largest mean RGB error {worst["mae"]}/255 on {worst["asset"]} {worst["state"]}.')
    print(output / "index.html")


if __name__ == "__main__":
    main()

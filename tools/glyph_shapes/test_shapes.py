#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic artwork only. Run from the repository with python3 -B tools/glyph_shapes/test_shapes.py."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
import convert  # noqa: E402
import svg  # noqa: E402


def drawing(content, view="0 0 16 16"):
    return svg.parse(f'<svg viewBox="{view}">{content}</svg>')


WHITE = (255, 255, 255)
DARK = (17, 34, 51)


class Shapes(unittest.TestCase):
    def test_runs_preserve_transparency_and_join_only_equal_widths(self):
        pixels = [[None, WHITE, WHITE], [None, WHITE, WHITE], [DARK, WHITE, None]]
        layers = convert.flatten(pixels)
        self.assertIn([1, 0, 2, 2], layers[1]["rects"])
        self.assertEqual(convert.expand(layers, 3), pixels)
        self.assertEqual(convert.flatten(pixels), layers)

    def test_wide_key_and_curve_counter(self):
        root = drawing('''<rect width="32" height="16" rx="4" fill="#112233"/>
            <g fill="#ffffff" transform="translate(8 0) scale(2)">
            <path d="M1 4 Q1 0 4 0 Q7 0 7 4 V7 H1Z M3 3 V5 H5 V3Z"/></g>''', "0 0 32 16")
        pixels = svg.draw(root, 32)
        self.assertIsNone(pixels[7][16])
        self.assertIsNone(pixels[8][0])
        self.assertEqual(pixels[16][16], DARK)
        self.assertEqual(pixels[16][12], WHITE)
        self.assertEqual(pixels[23][16], DARK)
        self.assertIsNone(pixels[24][16])
        self.assertEqual(convert.expand(convert.flatten(pixels), 32), pixels)

    def test_thin_mouse_detail_rotation_and_two_subpaths(self):
        root = drawing('''<g transform="rotate(180 8 8)">
            <path fill="none" stroke="#112233" stroke-width="1" stroke-linecap="round"
            d="M2.5 2.5 4.5 2.5 M2.5 4.5 V8.5"/></g>''')
        p = svg.draw(root, 16)
        self.assertEqual(p[13][12], DARK)
        self.assertEqual(p[9][13], DARK)
        self.assertIsNone(p[12][13])
        self.assertIsNone(p[2][3])

    def test_palette_limit_and_measured_loss(self):
        root = drawing('''<defs><linearGradient id="t" x1="0%" y1="0%" x2="0%" y2="100%">
          <stop stop-color="#eeeeee"/><stop offset="1" stop-color="#ffffff"/>
          </linearGradient></defs>
          <rect width="16" height="16" fill="url(#t)"/>
          <rect width="3" height="15" fill="#112233"/>
          <rect x="5" width="2" height="15" fill="#ff00ff"/>''')
        p = svg.draw(root, 64)
        layers = convert.flatten(p)
        self.assertEqual(len(layers), 3)
        q = convert.expand(json.loads(json.dumps(layers)), 64)
        before, after = convert.preview(p), convert.preview(q)
        stats, _ = convert.compare(before, after)
        self.assertGreater(stats["mae"], 0)
        self.assertLess(stats["peak"], 12)
        self.assertEqual(convert.compare(before, before)[0]["mae"], 0)
        self.assertEqual(q[12][21], (255, 0, 255))
        self.assertEqual(q[12][5], DARK)
        self.assertEqual(convert.preview([[None, None], [WHITE, DARK]], 2), [(136, 144, 153, 128)])

    def test_ring_uses_distance_and_completion_colour(self):
        icon = drawing('<rect width="16" height="16" fill="#112233"/>')
        ring = drawing('''<path fill="none" class="progress" pathLength="100"
            stroke="#ff00ff" stroke-width="2" stroke-linecap="round" stroke-dasharray="100"
            d="M0 -2 H16 a2 2 0 0 1 2 2 V16 a2 2 0 0 1 -2 2 H0 a2 2 0 0 1 -2 -2 V0 a2 2 0 0 1 2 -2 Z"/>''',
                       "-4 -4 24 24")
        half = svg.draw(icon, 24, ring, .5)
        self.assertEqual(half[2][12], (255, 0, 255))
        self.assertIsNone(half[22][12])
        self.assertEqual(half[12][12], DARK)
        self.assertEqual(svg.draw(icon, 24, ring, 1)[22][12], (255, 253, 247))
        self.assertIsNone(svg.draw(icon, 24, ring, 0)[2][12])
        self.assertEqual(svg.prefix([0j, 2+0j, 2+6j], .5)[-1], 2+2j)

    def test_reject_unsupported_geometry_and_invalid_layers(self):
        for bad in ['<image/>', '<path d="M0 0 C0 1 2 3 4 5"/>',
                    '<g transform="skewX(5)"/>', '<rect opacity="0.5" width="1" height="2"/>',
                    '<path d="M0 0 a1 2 0 0 1 2 1"/>']:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                svg.draw(drawing(bad), 32)
        for rects in ([[0, 0, 5, 1]], [[0, 0, 0, 2]], [[0, 0, 2, 2], [1, 0, 2, 2]]):
            with self.assertRaises(ValueError):
                convert.expand([dict(color="#ffffff", rects=rects)], 4)
        with self.assertRaises(ValueError):
            convert.compare([(0, 0, 0, 0)], [(0, 0, 0, 1)])

    def test_file_round_trip_and_output_boundary(self):
        build = convert.ROOT / "build"
        if build.is_symlink():
            self.fail("Refusing a linked build directory")
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as temp:
            root = Path(temp)
            out = root / "build/experiment"
            pack = root / "synthetic"
            original = '<svg viewBox="0 0 16 16"><rect width="16" height="16" fill="#112233"/></svg>'
            for state in ("idle", "pressed"):
                (pack / state).mkdir(parents=True)
                (pack / state / "example.svg").write_text(original)
            (pack / "ring.svg").write_text('''<svg viewBox="-4 -4 24 24">
                <path d="M0 -2 H16" fill="none" stroke="#ffffff" stroke-width="2"
                stroke-linecap="round" pathLength="100" class="progress" stroke-dasharray="100"/></svg>''')
            with patch.object(convert, "ROOT", root), patch.object(convert, "PACK", pack):
                spec = dict(svg="example.svg", width=32, height=32, hold="ring.svg")
                reports = convert.convert("made_up", spec, out, 8)
                self.assertEqual(len(reports), 4)
                self.assertEqual(set(json.loads((out / "made_up.json").read_text())["states"]), set(convert.STATES))
                raw = (out / "made_up-idle-flat.png").read_bytes()
                self.assertEqual(struct.unpack(">II", raw[16:24]), (64, 64))
                for directory, name in [(pack, "oops"), (out, "../oops"), (out.parent / "..", "oops")]:
                    with self.assertRaises(ValueError):
                        convert.save(directory, name, "oops")
                linked = root / "build/link"
                linked.symlink_to(pack, target_is_directory=True)
                with self.assertRaises(ValueError):
                    convert.save(linked, "oops", "oops")
                self.assertEqual((pack / "idle/example.svg").read_text(), original)


if __name__ == "__main__":
    unittest.main()

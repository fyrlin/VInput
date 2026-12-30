# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic recordings only. Run with python3 -B tests/stress/check_watch_test.py."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_watch import SECOND, check, read_watch


def event(kind, at, **fields):
    return dict(diag=1, type=kind, time_us=int(at * SECOND), **fields)


def recording():
    rows = [event("hello", 0, mode="watch", version="example", seconds=120, system="simulated")]
    for i in (1, 2):
        rows.append(event("device", 0, id=i, usable=True, vendor=1, product=i, path="fake", interfaces=[]))
        rows.append(event("taken", 0, id=i, ok=True, refused=0, system_driver=False))
    for t in range(1, 120):
        for i in (1, 2):
            rows.append(event("input", t, id=i, keys=[], motion=[t if i == 2 else 0, 0],
                              wheel=0, reports=1000*t, lost=0))
            rows.append(event("status", t, id=i, reports=1000*t, lost=0, failed=0, stalled=0,
                              not_understood=0, rate_hz=1000, longest_gap_us=50000, system_driver=False))
    rows.extend(event("returned", 123, id=i, ok=True, system_driver=True) for i in (1, 2))
    rows.append(event("end", 123, reason="time"))
    return rows


def encoded(rows):
    return io.BytesIO(b"".join(json.dumps(r).encode() + b"\n" for r in rows))


def verdict(rows, **kwargs):
    output = io.StringIO()
    with redirect_stdout(output):
        ok = check(read_watch(encoded(rows)), **kwargs)
    return ok, output.getvalue()


class WatchChecks(unittest.TestCase):
    def test_limit_inclusive_and_missing_end(self):
        rows = recording()
        for end, expected in [(119999999, False), (120000000, True), (125000000, True), (125000001, False)]:
            for r in rows[-3:]:
                r["time_us"] = end
            self.assertEqual(verdict(rows)[0], expected)
        ok, text = verdict(rows[:-1])
        self.assertFalse(ok)
        self.assertIn("Incomplete", text)
        self.assertNotIn("17 passed", text)

    def test_mixed_uses_worst_device_and_counts_98(self):
        def without(times):
            return [r for r in recording() if not (r["type"] == "status" and r["id"] == 2
                                                   and r["time_us"] // SECOND in times)]
        self.assertTrue(verdict(without([10, 12]), trial=True)[0])
        self.assertFalse(verdict(without([10, 11]), trial=True)[0])
        self.assertFalse(verdict(without([10, 12, 14]), trial=True)[0])
        self.assertFalse(verdict(without(range(105, 120)), trial=True)[0])

    def test_counters_and_missing_activity(self):
        for counter in ("lost", "failed", "stalled", "not_understood"):
            rows = recording()
            rows[-4][counter] = 1
            self.assertFalse(verdict(rows, trial=True)[0])
        rows = [r for r in recording() if r["type"] != "input" or r["id"] == 1]
        self.assertFalse(verdict(rows, trial=True)[0])

    def test_rate_needs_ten_consecutive_intervals(self):
        rows = recording()
        windows = [r for r in rows if r["type"] == "status" and r["id"] == 2][5:15]
        windows[0]["rate_hz"] = 799
        windows[1]["rate_hz"] = 1200
        self.assertTrue(verdict(rows, hz=1000)[0])
        windows[1]["rate_hz"] += 1
        self.assertFalse(verdict(rows, hz=1000)[0])
        windows[1]["rate_hz"] = 800
        windows[2]["longest_gap_us"] += 1
        self.assertFalse(verdict(rows, hz=1000)[0])
        rows.remove(windows[2])
        self.assertFalse(verdict(rows, hz=1000)[0])

    def test_rate_needs_new_motion(self):
        rows = recording()
        for r in rows:
            if r["type"] == "input" and r["id"] == 2 and r["time_us"] == 8*SECOND:
                r["motion"] = [7, 0]
        self.assertFalse(verdict(rows, hz=1000)[0])

    def test_no_assumption_from_restart_or_unknown_driver(self):
        for field, value in (("system_driver", None), ("system_driver", False), ("ok", False)):
            rows = recording()
            rows[-2][field] = value
            self.assertFalse(verdict(rows)[0])
        rows = recording()
        rows[2]["refused"] = 1
        self.assertFalse(verdict(rows)[0])

    def test_escape_repeated_state_does_not_restart_clock_or_print_keys(self):
        rows = recording()
        for r in rows:
            if r["type"] == "input" and r["id"] == 1 and r["time_us"] >= 118*SECOND:
                r["keys"] = ["Esc", "sensitive"]
        rows[-1]["reason"] = "escape"
        ok, text = verdict(rows)
        self.assertTrue(ok)
        self.assertIn("5.000000 s", text)
        self.assertNotIn("sensitive", text)
        self.assertNotIn("16 passed", text)

    def test_escape_too_late_and_driver_uncertain(self):
        rows = recording()
        rows[-1]["reason"] = "escape"
        rows[-5]["keys"] = ["Esc"]
        for r in rows[-3:]:
            r["time_us"] = 126 * SECOND
        self.assertIn("failed or incomplete", verdict(rows)[1])
        self.assertFalse(verdict(rows)[0])
        rows = recording()
        rows[-2]["system_driver"] = None
        ok, text = verdict(rows, trial=True)
        self.assertFalse(ok)
        self.assertIn("one mixed run log criteria met", text)
        self.assertIn("1/2 restart", text)

    def test_wheel_and_button_pollute_motion_rate(self):
        for key, value in (("wheel", 1), ("keys", ["LMB"])):
            rows = recording()
            sample = next(r for r in rows if r["type"] == "input" and r["id"] == 2 and r["time_us"] == 7 * SECOND)
            sample[key] = value
            self.assertFalse(verdict(rows, hz=1000)[0])

    def test_invalid_evidence(self):
        rows = recording()
        for bad in ([], rows[1:], rows[:5]+rows, rows+[rows[-1]],
                    rows[:5]+[event("gone", 0, id=1)]+rows[5:]):
            with self.assertRaises(ValueError):
                read_watch(encoded(bad))
        rows[9]["reports"] = 0
        with self.assertRaises(ValueError):
            read_watch(encoded(rows))
        with self.assertRaises(ValueError):
            read_watch(io.BytesIO(b"{bad json\n"))


if __name__ == "__main__":
    unittest.main()

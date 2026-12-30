#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check local watch recordings. Never connects, sends, or prints input text."""
import argparse
import json
from pathlib import Path
import sys

from diag_view import MAX_LINE, Session, invalid_constant

SECOND = 1_000_000
ERRORS = ("lost", "failed", "stalled", "not_understood")


def read_watch(src):
    """Reuse the viewer schema, but refuse gaps in the evidence from bad lines."""
    session = Session()
    rows = []
    counters = {}
    last_status = {}
    while line := src.readline(MAX_LINE + 1):
        try:
            if len(line) > MAX_LINE:
                raise ValueError
            row = json.loads(line.decode("utf-8"), parse_constant=invalid_constant)
            if not isinstance(row, dict) or (row.get("type") == "hello") != (not rows):
                raise ValueError
            state = session.devices.get(row.get("id")) if type(row.get("id")) is int else None
            if row.get("type") == "gone" and state != "active":
                raise ValueError
            if row.get("type") == "returned" and state not in ("active", "gone", "failed"):
                raise ValueError
            if not session.accept(row):
                raise ValueError
            if row["type"] in ("status", "input"):
                previous = counters.setdefault(row["id"], {})
                for key in ("reports", *ERRORS):
                    if key in row:
                        if row[key] < previous.get(key, 0):
                            raise ValueError
                        previous[key] = row[key]
            if row["type"] == "status":
                if last_status.get(row["id"]) == row["time_us"]:
                    raise ValueError
                last_status[row["id"]] = row["time_us"]
        except (ValueError, RecursionError):
            raise ValueError(f"invalid or out-of-order record at line {len(rows)+1}") from None
        rows.append(row)
    if not rows or rows[0]["mode"] != "watch" or not rows[0]["seconds"]:
        raise ValueError("expected a watch hello with a positive time limit")
    return rows


def mixed(rows, ids, start):
    """One trial only. Use status counters bracketing seconds 5 through 105."""
    if len(ids) != 2 or any(r["type"] == "gone" for r in rows):
        return False
    lo, hi = start + 5 * SECOND, start + 105 * SECOND
    ok = True
    for device in ids:
        status = [r for r in rows if r["type"] == "status" and r["id"] == device]
        times = [r["time_us"] for r in status]
        within = [t for t in times if lo < t <= hi]
        left = max((t for t in times if t <= lo), default=None)
        right = next((t for t in times if t >= hi), None)
        if left is None or right is None:
            print(f"  ID {device} lacks status coverage of seconds 5–105")
            return False
        stamps = [left, *within, right]
        gap = max(b-a for a, b in zip(stamps, stamps[1:]))
        active = any(r["type"] == "input" and r["id"] == device and lo <= r["time_us"] <= hi for r in rows)
        print(f"  ID {device}  {len(within)} status records, max gap {gap} us, input seen {active}")
        ok &= active and len(within) >= 98 and gap <= 2 * SECOND
    return ok


def rate(rows, ids, start, hz):
    """Take ten consecutive reporting intervals after the five-second warmup."""
    motion = {}
    moving = {}
    for r in rows:
        if r["type"] == "input":
            i = r["id"]
            if r["motion"] != motion.get(i, [0, 0]):
                moving.setdefault(i, []).append(r["time_us"])
            motion[i] = r["motion"]
    if len(moving) != 1 or not set(moving) <= set(ids):
        return False
    mouse = next(iter(moving))
    windows = [r for r in rows if r["type"] == "status" and r["id"] == mouse
               and r["time_us"] >= start + 5 * SECOND][:11]
    if len(windows) != 11 or windows[0]["time_us"] >= start + 7 * SECOND:
        return False
    for a, b in zip(windows, windows[1:]):
        if not SECOND <= b["time_us"] - a["time_us"] < 2 * SECOND:
            return False
        if not any(a["time_us"] < t <= b["time_us"] for t in moving[mouse]):
            return False
    if any(r["type"] == "input" and windows[0]["time_us"] < r["time_us"] <= windows[-1]["time_us"]
           and (r["keys"] or r["wheel"]) for r in rows):
        return False
    hits = sum(4 * hz <= 5 * r["rate_hz"] <= 6 * hz for r in windows[1:])
    gap = max(r["longest_gap_us"] for r in windows[1:])
    print(f"  ID {mouse}  {hits}/10 rates in range, longest gap {gap} us")
    return hits >= 9 and gap <= 50_000


def check(rows, *, trial=False, hz=None):
    hello, end = rows[0], rows[-1]
    elapsed = end["time_us"] - hello["time_us"]
    taken = [r for r in rows if r["type"] == "taken" and r["ok"]]
    ids = [r["id"] for r in taken]
    gone = {r["id"] for r in rows if r["type"] == "gone"}
    live = set(ids) - gone
    returned = {r["id"] for r in rows if r["type"] == "returned" and r["ok"] and r["system_driver"] is True}
    samples = [r for r in rows if r["type"] in ("status", "input")]
    total = sum(max((r["reports"] for r in samples if r["id"] == i), default=0) for i in ids)
    faults = [key for key in ERRORS if any(r.get(key, 0) for r in samples)]
    errors = sum(r["type"] == "error" for r in rows)
    print(f"  {elapsed/SECOND:.6f} s observed, {total} reports, {errors} errors, nonzero counters {', '.join(faults) or 'none'}")
    if gone:
        print(f"  15  gone IDs {sorted(gone)}, taken IDs {ids}. Verify removal, timing and the other device.")
    if end["type"] != "end":
        print("  Incomplete recording. No end. Check system input independently.")
        return False
    ok = bool(ids) and not (faults or errors) and all(
        r["ok"] and r.get("refused") == 0 and r["system_driver"] is not True
        for r in rows if r["type"] == "taken")
    if not ok:
        print("  Review acquisition and error counters.")
    if end["reason"] == "time":
        limit = hello["seconds"] * SECOND
        timed = limit <= elapsed <= limit + 5 * SECOND
        print("  17", "passed" if timed else "failed")
        ok &= timed
    elif end["reason"] == "escape":
        held = {}
        for r in rows:
            if r["type"] == "input" and "Esc" in r["keys"]:
                held.setdefault(r["id"], r["time_us"])
            elif r["type"] in ("input", "gone"):
                held.pop(r["id"], None)
        delay = end["time_us"] - min(held.values()) if held else None
        in_range = delay is not None and 2 * SECOND <= delay <= 6 * SECOND
        print("  16  Esc to end", f"{delay/SECOND:.6f} s" if held else "unknown",
              "within limits" if in_range else "failed or incomplete")
        ok &= in_range
    else:
        print("  Other end reason. Review the stop manually.")
        ok = False
    print(f"  18  {len(returned & live)}/{len(live)} restart and driver confirmations. Check function separately.")
    if any(r["type"] == "status" and r["system_driver"] is True for r in samples):
        print("  Driver present during watch. Review ownership.")
        ok = False
    ok &= bool(live) and live <= returned
    start = max((r["time_us"] for r in taken), default=0)
    if trial:
        covered = mixed(rows, ids, start) and not (faults or errors)
        print("  12  one mixed run", "log criteria met" if covered else "failed or incomplete")
        ok &= covered
    if hz:
        measured = not gone and rate(rows, ids, start, hz)
        print("  13  rate run", "log criteria met" if measured else "failed or incomplete")
        ok &= measured
    return ok


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--mixed", action="store_true", help="check each 100 s trial separately")
    mode.add_argument("--hz", type=int, help="independently verified mouse rate")
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    if args.hz is not None and args.hz <= 0:
        parser.error("--hz must be positive")
    success = True
    for path in args.logs:
        print(ascii(path.name))
        try:
            with path.open("rb") as src:
                success &= check(read_watch(src), trial=args.mixed, hz=args.hz)
        except (OSError, ValueError) as error:
            print("  Cannot assess", ascii(str(error)))
            success = False
    return int(not success)


if __name__ == "__main__":
    sys.exit(main())

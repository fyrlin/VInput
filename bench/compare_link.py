#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare two local kbm_link_bench builds in alternating order on this PC."""
import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess


def run(exe):
    rows = subprocess.check_output([exe.resolve()], text=True, timeout=60).splitlines()
    result = {}
    for row in csv.DictReader(rows):
        key = (int(row["hz"]), row["stream"], int(row["reports"]))
        if key in result:
            raise ValueError("duplicate benchmark row")
        result[key] = tuple(int(row[k]) for k in ("p50_ns", "p99_ns", "max_ns"))
    if len(result) != 4:
        raise ValueError("expected four benchmark rows")
    return result


def summarize(runs, key):
    p50, p99, maxima = zip(*(r[key] for r in runs))
    return median(p50), median(p99), max(maxima)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    exes = (args.baseline, args.candidate)
    results = ([], [])
    for i in range(8):
        for j in (i % 2, 1 - i % 2):
            data = run(exes[j])
            if results[0] and data.keys() != results[0][0].keys():
                raise ValueError("different workloads")
            results[j].append(data)
    print("hz,stream,reports_per_run,old_p50_ns,old_p99_ns,old_max_ns,new_p50_ns,new_p99_ns,new_max_ns,p99_higher_pairs")
    for key in results[0][0]:
        slower = sum(b[key][1] > a[key][1] for a, b in zip(*results))
        print(*key, *summarize(results[0], key), *summarize(results[1], key), slower, sep=",")


if __name__ == "__main__":
    main()

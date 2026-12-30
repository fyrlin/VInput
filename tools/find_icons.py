#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Look for the game's button pictures with kbm_icons.elf and say in plain words what was found.

usage: find_icons.py HOST:PORT kbm_icons.elf LOG.jsonl
"""
import json
import os
import socket
import sys

FACE = {30: "Cross", 31: "Circle", 32: "Square", 33: "Triangle"}


def summary(records, broken=0):
    """The conclusion, as lines, from what the console sent."""
    kinds = {}
    for r in records:
        kinds.setdefault(r.get("type"), []).append(r)
    if "error" in kinds:
        return ["The game was not found. Start GTA VI, load your save, and try again."]
    if "hello" not in kinds:
        return ["The console sent no answer. Is the payload loader running, and are the address and port right?"]
    if "end" not in kinds:
        return ["The search stopped before it was finished, so this says nothing either way. Send me the log."]
    end, out = kinds["end"][0], []
    movies = kinds.get("movie", [])
    good = [m for m in movies if m["verdict"] == "icons"]
    odd = [m for m in movies if m["verdict"] == "unreadable"]
    if good:
        best = max(good, key=lambda m: sum(i["replaceable"] for i in m["icon_list"]))
        usable = [i["number"] for i in best["icon_list"] if i["replaceable"]]
        out.append(f"FOUND: the button pictures are there, as on Xbox: {len(best['icon_list'])} icons, {len(usable)} of them can be redrawn.")
        missing = [name for number, name in FACE.items() if number not in usable]
        out.append("Cross, Circle, Square and Triangle can all be redrawn." if not missing else "Not redrawable: " + ", ".join(missing) + ".")
        out.append(f"{len(good)} {'copy' if len(good) == 1 else 'copies'} in memory.")
    elif odd:
        out.append("PARTLY: the button pictures are there, but built differently than on Xbox.")
    else:
        series = [s for s in kinds.get("series", []) if "icon" in s["text"].lower()]
        if series:
            out.append("TRACES: the picture file itself is gone from memory, but the names of its icons are still there.")
        elif end.get("series") or end.get("files"):
            out.append("NOT FOUND: not the picture file. There are other names in memory that I have to look at.")
        else:
            out.append("NOT FOUND: neither the picture file nor its names.")
        out.append(f"Other menu files: {end['movies']}, compressed ones: {end['compressed']}, names of menu files: {end.get('files', 0)}.")
    if not end["complete"] or broken or any(not m["complete"] for m in kinds.get("memory", [])) or end["failed"]:
        out.append("Part of the memory could not be searched.")
    return out


def main():
    if len(sys.argv) != 4 or ":" not in sys.argv[1]:
        sys.exit(__doc__.strip())
    host, _, port = sys.argv[1].rpartition(":")
    records, broken = [], 0
    with open(sys.argv[2], "rb") as program, os.fdopen(os.open(sys.argv[3], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as log, \
            socket.create_connection((host, int(port)), timeout=10) as sock:
        sock.sendfile(program)
        sock.shutdown(socket.SHUT_WR)
        sock.settimeout(120)
        print("Searching. This can take a few minutes; the game may stutter a little.", flush=True)
        try:
            for line in sock.makefile("rb"):
                log.write(line)
                try:
                    r = json.loads(line)
                except ValueError:
                    r = None
                if not isinstance(r, dict) or r.get("icons") != 1:
                    broken += line.startswith(b'{"icons"')
                    continue
                records.append(r)
                if r["type"] == "progress":
                    print(f"\r{100 * r['done'] // max(r['total'], 1)} %", end="", flush=True)
                if r["type"] == "end":
                    break
        except (TimeoutError, ConnectionError):
            pass
    print("\n" + "\n".join(summary(records, broken)))
    print(f"Log: {sys.argv[3]}")


if __name__ == "__main__":
    try:
        main()
    except FileExistsError:
        sys.exit("That log already exists. Use a new name.")
    except OSError as error:
        sys.exit(f"find_icons: {error}")

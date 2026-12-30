#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""List the menus GTA VI has loaded, with kbm_menus.elf, for one minute. It changes nothing in the game.

usage: list_menus.py HOST:PORT kbm_menus.elf LOG.jsonl
"""
import json
import os
import socket
import sys

STEPS = {0: "Just play. If you can, stand where a button prompt shows, such as next to a car.",
         15: "Open the pause menu and leave it open.",
         30: "Close it, and open the phone.",
         45: "Close it, and hold the weapon wheel open."}


def summary(records, broken=0):
    """The conclusion, as lines, from what the console sent."""
    kinds = {}
    for r in records:
        kinds.setdefault(r.get("type"), []).append(r)
    if "error" in kinds:
        if kinds["error"][0].get("text") == "no_image":
            return ["The game was found, but not where its program starts. Send me the log."]
        return ["The game was not found. Start GTA VI, load your save, and try again."]
    if "hello" not in kinds:
        return ["The console sent no answer. Is the payload loader running, and are the address and port right?"]
    if "addresses" not in kinds or "list" not in kinds:
        return ["It stopped before it could look, so this says nothing either way. Send me the log."]
    check = kinds["addresses"][0]
    fits = check["slot"] and check["functions"] == check["of"]
    names = {m["name"] for m in kinds.get("open", []) if m["name"]}
    out = []
    if fits and names:
        out.append(f"MATCH: the published addresses fit your game. {len(names)} different menus seen.")
    elif names or fits or check["slot"]:
        out.append(f"PARTLY: some of it fits your game, some does not. {len(names)} different menus seen.")
    else:
        out.append("NO MATCH: the published addresses do not fit your game.")
    if "end" not in kinds or not kinds["end"][0]["complete"] or broken:
        out.append("It stopped early, so some menus may be missing.")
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
        sock.settimeout(20)
        print("Watching for one minute. Do what it says here, with the controller.", flush=True)
        try:
            for line in sock.makefile("rb"):
                log.write(line)
                try:
                    r = json.loads(line)
                except ValueError:
                    r = None
                if not isinstance(r, dict) or r.get("menus") != 1:
                    broken += line.startswith(b'{"menus"')
                    continue
                records.append(r)
                if r["type"] == "second":
                    due = [s for s in STEPS if s <= r["at"]]
                    for s in due:
                        print(f"\n>> {STEPS.pop(s)}", flush=True)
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
        sys.exit(f"list_menus: {error}")

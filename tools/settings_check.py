#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sends kbm_settings_check.elf to the console and shows each step. usage: settings_check.py ADDRESS[:PORT] ELF LOG"""
import json
import socket
import sys


def text(r):
    kind = r.get("type")
    if kind == "result":
        return f'{r["step"]}. {r["name"]}: {"ok" if r["ok"] else "FAILED"} ({r["us"] / 1000:.1f} ms) {r["note"]}'.rstrip()
    if kind == "stopped":
        return f'STOPPED in step {r["step"]}: {r["why"]}'
    if kind == "end":
        return "RESULT: ALL STEPS WORK" if r["ok"] else "RESULT: AT LEAST ONE STEP FAILED"


def main(args):
    if len(args) != 3:
        sys.exit(__doc__)
    host, _, port = args[0].partition(":")
    with open(args[1], "rb") as src:
        program = src.read()
    if program[:4] != b"\x7fELF":
        sys.exit("This is not a program for the console.")
    begun = ended = None
    try:
        with open(args[2], "xb") as log, socket.create_connection((host, int(port or 9021)), timeout=10) as sock:
            sock.sendall(program)
            sock.shutdown(socket.SHUT_WR)
            sock.settimeout(40)
            for line in sock.makefile("rb"):
                log.write(line)
                log.flush()
                try:
                    r = json.loads(line)
                    shown = text(r) if isinstance(r, dict) and r.get("settings_check") == 1 else None
                except (ValueError, KeyError, TypeError):
                    continue
                if shown:
                    print(shown, flush=True)
                if isinstance(r, dict) and r.get("type") == "begin":
                    begun = r
                if isinstance(r, dict) and r.get("type") in ("end", "stopped"):
                    ended = r
                    break
    except (OSError, ValueError) as error:
        print(f"Connection: {error}")
    if not ended:
        print(f'RESULT: NO END. The last step begun was {begun["step"]}. {begun["name"]}' if begun else "RESULT: NO ANSWER from the console.")
    return 0 if ended and ended.get("ok") else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

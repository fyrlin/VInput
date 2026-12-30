#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy the memory behind the open menus of your running GTA VI, step by step, with kbm_snapshot.elf.

It changes nothing in the game. The copies are yours alone: keep them private, never upload them.
usage: menu_snapshot.py HOST:PORT kbm_snapshot.elf NEW_FOLDER
"""
import json
import os
import socket
import struct
import sys

from copy_code import exactly, in_repository

HEAD = struct.Struct("<4sIQ")
PAGE = 0x1000
MOST_PAGES = 8192
STEPS = [
    ("pause", "Open the pause menu. Then touch nothing."),
    ("pause-still", "Touch nothing in the game, only press Enter here again."),
    ("pause-down", "Press DOWN once."),
    ("pause-down2", "Press DOWN once more."),
    ("pause-up", "Press UP once."),
    ("settings", "Open Settings, and in it a page with a list, such as Audio or Display."),
    ("settings-down", "Press DOWN once."),
    ("settings-down2", "Press DOWN once more."),
    ("settings-up", "Press UP once."),
    ("settings-page", "Go to the next page of Settings (R1 or E)."),
]
ERRORS = {"no_game": "The game was not found. Start GTA VI and load your save.",
          "no_image": "The game was found, but not where its program starts. Tell Claude."}


def receive(stream, out):
    """Write one copy: a line of JSON, then address and bytes of each page. The line to show, and whether it is complete."""
    begin = None
    while begin is None:
        line = stream.readline(262144)
        if not line:
            return "The console sent no answer. Is the payload loader running, and are the address and port right?", False
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if not isinstance(r, dict) or r.get("snapshot") != 1:
            continue
        if r.get("type") == "error":
            return ERRORS.get(r.get("text"), "Tell Claude: " + str(r.get("text"))), False
        if r.get("type") == "begin":
            begin = r
    pages = begin.get("pages")
    kinds = {"pages": int, "slot": bool, "functions": int, "state": str, "menus": list, "objects": int}
    if any(type(begin.get(k)) is not kind for k, kind in kinds.items()) or not 0 <= pages <= MOST_PAGES:
        return "The copy was disturbed on the way.", False
    out.write(json.dumps(begin).encode() + b"\n")
    done = 0
    try:
        while True:
            head = exactly(stream, HEAD.size)
            mark, length, at = HEAD.unpack(head)
            if mark != b"KBMS" or length not in (0, PAGE) or (length and done >= pages):
                return "The copy was disturbed on the way.", False
            if not length:
                break
            out.write(head + exactly(stream, PAGE))
            done += 1
    except EOFError:
        return f"It stopped early, after {done} of {pages} pages.", False
    if done != pages or at != pages:
        return f"It stopped early, after {done} of {pages} pages.", False
    if begin["functions"] != 5:  # the slot is another one while our icons are on, which does no harm here
        return "The version of the game looks different. Tell Claude.", False
    if begin["state"] != "ok" or not begin["menus"]:
        return "No open menu was found.", False
    if begin["objects"] < 1:
        return "The menus were found, but not what is in them. Tell Claude.", False
    return f"copied, {pages * PAGE / 2**20:.0f} MB, {begin['objects']} objects in {len(begin['menus'])} menus", True


def snapshot(address, program, path):
    """One copy into a new file. A copy that is not complete is not kept."""
    part = path + ".part"
    with open(program, "rb") as elf:
        handle = os.open(part, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        try:
            with os.fdopen(handle, "wb") as out:
                text, ok = fetch(address, elf, out)
            if ok:
                os.link(part, path)  # only once it is written and closed, and never over a file that is there
        finally:
            os.remove(part)  # made above
    return text, ok


def fetch(address, elf, out):
    try:
        sock = socket.create_connection(address, timeout=10)
    except OSError as error:
        return f"No connection: {error}", False
    with sock:
        try:
            sock.sendfile(elf)
            sock.shutdown(socket.SHUT_WR)
            sock.settimeout(30)
            return receive(sock.makefile("rb"), out)
        except (TimeoutError, ConnectionError):
            return "The connection was lost.", False


def note(folder, text):
    """What happened, for Claude to read."""
    with os.fdopen(os.open(os.path.join(folder, "log.txt"), os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600), "w") as log:
        log.write(text + "\n")


def walk(folder, take, ask=input, say=print):
    """All steps; how many were copied."""
    copied = 0
    for i, (name, text) in enumerate(STEPS, 1):
        say(f"\n{i} of {len(STEPS)}: {text}")
        while True:
            answer = ask("   Then press Enter on the PC (s = skip, q = stop): ").strip().lower()
            if answer in ("q", "quit"):
                return copied
            if answer not in ("", "s"):
                say("   Only Enter, s or q.")
                continue
            if answer == "s":
                break
            line, ok = take(os.path.join(folder, f"{i:02}-{name}.bin"))
            say("   " + line)
            note(folder, f"{i} {name}: {line}")
            if ok:
                copied += 1
                break
            say("   Not copied. Try this step again, or skip it.")
    return copied


def main():
    if len(sys.argv) != 4 or ":" not in sys.argv[1]:
        sys.exit(__doc__.strip())
    host, _, port = sys.argv[1].rpartition(":")
    folder = os.path.abspath(sys.argv[3])
    if in_repository(folder):
        sys.exit("Keep the copies outside the project, for example in your home folder.")
    try:
        os.mkdir(folder, 0o700)
    except FileExistsError:
        sys.exit("That folder already exists. Use a new name.")
    print("Use the controller or the keyboard, and wait a second after each move. This only looks, it changes nothing in the game.\n"
          "The copies are private: keep them on this PC, never upload them.")
    try:
        walk(folder, lambda path: snapshot((host, int(port)), sys.argv[2], path))
    except (KeyboardInterrupt, EOFError):
        print()
    copied = len([n for n in os.listdir(folder) if n.endswith(".bin")])
    print(f"\nDONE: {copied} of {len(STEPS)} steps copied.\nFolder: {folder}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(f"menu_snapshot: {error}")

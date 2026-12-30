#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy the program code of your running GTA VI to this PC, with kbm_code.elf. It changes nothing in the game.

The copy is yours alone: keep it private, never upload it.
usage: copy_code.py HOST:PORT kbm_code.elf NEW_FILE
"""
import json
import os
import socket
import struct
import subprocess
import sys
import time

HEAD = struct.Struct("<4sIQQ")
PAGE = 0x4000


def exactly(stream, size):
    data = stream.read(size)
    if len(data) != size:
        raise EOFError
    return data


def receive(stream, out, tell=lambda done, size: None):
    """Write the copy; the lines to show, and whether it is complete."""
    begin = None
    while begin is None:
        line = stream.readline(65536)
        try:
            r = json.loads(line)
        except ValueError:
            r = None
        if not line:
            return ["The console sent no answer. Is the payload loader running, and are the address and port right?"], False
        if not isinstance(r, dict) or r.get("code") != 1:
            continue
        if r["type"] == "error":
            return [{"no_game": "The game was not found. Start GTA VI, load your save, and try again."}.get(
                r["text"], "The game was found, but not where its program starts. Tell Claude: " + str(r["text"]))], False
        if r["type"] == "begin":
            begin = r
    size, done, missing = begin["size"], 0, 0
    try:
        while True:
            mark, length, at, readable = HEAD.unpack(exactly(stream, HEAD.size))
            if mark == b"KBMC" and not length:
                break  # also when the game was closed
            if mark != b"KBMC" or at != done or length > size - done:
                return ["The copy was disturbed on the way. Please try again."], False
            out.write(exactly(stream, length))
            missing += sum(not readable >> i & 1 for i in range(length // PAGE))
            done += length
            tell(done, size)
    except EOFError:
        pass
    if done != size:
        return [f"It stopped early, after {done >> 20} of {size >> 20} MB. Please try again."], False
    version = "" if begin["slot"] and begin["functions"] == 5 else " The version of the game looks different, tell Claude."
    return [f"COPIED: {done >> 20} MB, {missing} of {done // PAGE} pages could not be read.{version}"], True


def in_repository(path):
    folder = os.path.dirname(os.path.abspath(path))
    try:
        return subprocess.run(["git", "-C", folder, "rev-parse", "--git-dir"], capture_output=True, check=False).returncode == 0
    except OSError:
        return False


def main():
    if len(sys.argv) != 4 or ":" not in sys.argv[1]:
        sys.exit(__doc__.strip())
    if in_repository(sys.argv[3]):
        sys.exit("Keep the copy outside the project, for example in your home folder.")
    host, _, port = sys.argv[1].rpartition(":")
    last = [0.0]

    def tell(done, size):
        if time.monotonic() - last[0] > 1 or done == size:
            last[0] = time.monotonic()
            print(f"\r{done >> 20} of {size >> 20} MB ", end="", flush=True)

    with open(sys.argv[2], "rb") as program, os.fdopen(os.open(sys.argv[3], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as out, \
            socket.create_connection((host, int(port)), timeout=10) as sock:
        sock.sendfile(program)
        sock.shutdown(socket.SHUT_WR)
        sock.settimeout(30)
        try:
            lines, _ = receive(sock.makefile("rb"), out, tell)
        except (TimeoutError, ConnectionError):
            lines = ["The connection was lost. Please try again."]
    print("\n" + "\n".join(lines) + f"\nFile: {sys.argv[3]}")


if __name__ == "__main__":
    try:
        main()
    except FileExistsError:
        sys.exit("That file already exists. Use a new name.")
    except OSError as error:
        sys.exit(f"copy_code: {error}")

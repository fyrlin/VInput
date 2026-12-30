#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/find_icons.py against a pretend console. usage: find_icons_test.py"""
import json
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools" / "find_icons.py"
HELLO = {"type": "hello", "version": "x"}
MEMORY = {"type": "memory", "data": 100, "read_only": 0, "code": 1, "device": 1, "complete": True}


def end(**changes):
    return {"type": "end", "complete": True, "done": 100, "failed": 0, "movies": 0, "icon_movies": 0, "compressed": 0, **changes}


def movie(verdict, numbers=()):
    return {"type": "movie", "verdict": verdict, "icon_list": [{"number": n, "shapes": 2, "replaceable": n != 33} for n in numbers]}


class Finder(unittest.TestCase):
    def run_with(self, *records, raw=b""):
        server = socket.create_server(("127.0.0.1", 0))
        got = []

        def console():
            peer, _ = server.accept()
            with peer:
                while data := peer.recv(65536):
                    got.append(data)
                for r in records:
                    peer.sendall(json.dumps({"icons": 1, **r}, separators=(",", ":")).encode() + b"\n")
                peer.sendall(raw)

        thread = threading.Thread(target=console)
        thread.start()
        with tempfile.TemporaryDirectory() as folder, server:
            program, log = Path(folder, "a.elf"), Path(folder, "log")
            program.write_bytes(b"\x7fELF" + bytes(200000))
            command = [sys.executable, "-B", TOOL, f"127.0.0.1:{server.getsockname()[1]}", program, log]
            result = subprocess.run(command, capture_output=True, text=True, timeout=20)
            thread.join(5)
            self.assertEqual((result.returncode, result.stderr), (0, ""))
            self.assertEqual(b"".join(got), program.read_bytes())
            self.assertEqual(log.stat().st_mode & 0o777, 0o600)
            self.assertEqual(len(log.read_bytes().splitlines()), len(records) + raw.count(b"\n"))
            again = subprocess.run(command, capture_output=True, text=True, timeout=20)
            self.assertIn("already exists", again.stderr)
        return result.stdout

    def test_found(self):
        out = self.run_with(HELLO, MEMORY, {"type": "progress", "done": 50, "total": 100}, movie("other_movie"),
                            movie("icons", range(4, 40)), movie("icons", range(4, 40)), end(movies=3, icon_movies=2))
        self.assertIn("FOUND: the button pictures are there, as on Xbox: 36 icons, 35 of them", out)
        self.assertIn("Not redrawable: Triangle.", out)
        self.assertIn("2 copies in memory", out)
        self.assertNotIn("could not be searched", out)

    def test_other_answers(self):
        self.assertIn("NOT FOUND: neither", self.run_with(HELLO, MEMORY, end(movies=5)))
        self.assertIn("Other menu files: 5", self.run_with(HELLO, MEMORY, end(movies=5)))
        names = {"type": "series", "text": "ui.icon", "address": 1, "numbers": 15 << 30}
        self.assertIn("TRACES", self.run_with(HELLO, MEMORY, names, end(series=1)))
        self.assertIn("other names", self.run_with(HELLO, MEMORY, {**names, "text": "bone"}, end(series=1)))
        self.assertIn("compressed ones: 3", self.run_with(HELLO, MEMORY, end(compressed=3)))
        self.assertIn("PARTLY", self.run_with(HELLO, MEMORY, movie("unreadable"), end(movies=1)))
        self.assertIn("could not be searched", self.run_with(HELLO, MEMORY, end(failed=4096)))
        self.assertIn("Start GTA VI", self.run_with(HELLO, {"type": "error", "text": "no_game"}))
        self.assertIn("says nothing either way", self.run_with(HELLO, MEMORY))
        self.assertIn("no answer", self.run_with(raw=b"something else\n"))


if __name__ == "__main__":
    unittest.main()

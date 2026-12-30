#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/list_menus.py against a pretend console. usage: list_menus_test.py"""
import json
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools" / "list_menus.py"
HELLO = {"type": "hello", "version": "x"}
FITS = {"type": "addresses", "slot": True, "functions": 5, "of": 5}
LIST = {"type": "list", "ms": 0, "state": "ok", "count": 2, "empty": 0, "broken": 0, "named": 2}
END = {"type": "end", "complete": True, "looks": 300}


def menu(name):
    return {"type": "open", "ms": 0, "name": name, "object": 1, "movie": 2, "object_kind": 3, "movie_kind": 4}


class Menus(unittest.TestCase):
    def run_with(self, *records, raw=b""):
        server = socket.create_server(("127.0.0.1", 0))
        got = []

        def console():
            peer, _ = server.accept()
            with peer:
                while data := peer.recv(65536):
                    got.append(data)
                for r in records:
                    peer.sendall(json.dumps({"menus": 1, **r}, separators=(",", ":")).encode() + b"\n")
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

    def test_match_and_steps(self):
        out = self.run_with(HELLO, FITS, LIST, menu("a"), menu("b"), menu("a"), *({"type": "second", "at": s} for s in (0, 1, 16, 30, 45)), END)
        self.assertIn("MATCH: the published addresses fit your game. 2 different menus", out)
        for step in ("Just play", "pause menu", "open the phone", "weapon wheel"):
            self.assertEqual(out.count(step), 1)
        self.assertNotIn("stopped early", out)

    def test_other_answers(self):
        wrong = {**FITS, "slot": False, "functions": 0}
        self.assertIn("NO MATCH", self.run_with(HELLO, wrong, {**LIST, "state": "no_list"}, END))
        self.assertIn("PARTLY", self.run_with(HELLO, FITS, {**LIST, "state": "implausible"}, END))
        self.assertIn("PARTLY", self.run_with(HELLO, wrong, LIST, menu("a"), END))
        self.assertIn("stopped early", self.run_with(HELLO, FITS, LIST, menu("a")))
        self.assertIn("says nothing either way", self.run_with(HELLO, FITS))
        self.assertIn("Start GTA VI", self.run_with(HELLO, {"type": "error", "text": "no_game"}))
        self.assertIn("Send me the log", self.run_with(HELLO, {"type": "error", "text": "no_image"}))
        self.assertIn("no answer", self.run_with(raw=b"something else\n"))


if __name__ == "__main__":
    unittest.main()

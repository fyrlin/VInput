#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""The start script of a release, laid out as players get it, against a pretend loader on this computer."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from diagnostic_test import ROOT, diag_view, event
from play_view_test import END, play_start

HOST, PORT = "127.0.0.2", 9021
ELF = b"\x7fELF" + bytes(range(256)) * 900


def prompts(**fields):
    return (json.dumps(dict(prompts=1, **fields)) + "\n").encode()


class Start(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name) / "VInput 1.0"  # with a space, as people have it
        (self.root / "tools").mkdir(parents=True)
        shutil.copy(ROOT / "tools/start.py", self.root)
        for name in ("diag_view.py", "prompt_keys.py"):
            shutil.copy(ROOT / "tools" / name, self.root / "tools")
        shutil.copytree(ROOT / "ui/web", self.root / "ui/web")
        (self.root / "vinput-1.0.10.elf").write_bytes(ELF)
        (self.root / "vinput-1.0.9.elf").write_bytes(b"an older one, unpacked before")
        self.env = dict(os.environ, HOME=self.tmp.name, XDG_CONFIG_HOME=self.tmp.name, BROWSER="true")

    @contextmanager
    def loader(self, *args, typed=None):
        with socket.create_server((HOST, PORT)) as server:
            server.settimeout(6)
            with subprocess.Popen([sys.executable, "-B", str(self.root / "start.py"), *args], env=self.env, cwd="/",
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
                try:
                    if typed is not None:
                        proc.stdin.write(typed)
                        proc.stdin.flush()
                    peer, _ = server.accept()
                    with peer:
                        peer.settimeout(6)
                        got = b""
                        while len(got) < len(ELF):
                            got += peer.recv(65536)
                        self.assertEqual(got, ELF)
                        yield proc, peer
                finally:
                    proc.kill()

    def refused(self, *args):
        return subprocess.run([sys.executable, "-B", str(self.root / "start.py"), *args], env=self.env, cwd="/", stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=10)

    def test_sends_the_program_tells_what_matters_and_keeps_one_log(self):
        with self.loader(HOST) as (proc, peer):
            peer.sendall(play_start(0) + prompts(type="hello", version="1") + prompts(type="link") + prompts(type="installed") +
                         prompts(type="tab", ok=True, why="") + prompts(type="time", left=1, drawn=2) + END)
            peer.shutdown(socket.SHUT_WR)
            told = b""
            while b"no tab" not in told and b"is there" not in told:
                told += proc.stdout.readline()
            self.assertIn(b"Your keys show on the next button prompt", told)
            self.assertIn(b'"VInput" is there', told)
            self.assertNotIn(b"while the PC is connected", told)
            errors = b""
            while b"Input ended" not in errors:
                errors += proc.stderr.readline()
            self.assertRegex(errors, rb"http://127\.0\.0\.1:\d+/#token=[0-9a-f]+")
        log, = (self.root / "logs").iterdir()
        kinds = [json.loads(l)["type"] for l in log.read_text().splitlines()]
        self.assertLessEqual({"pad_hello", "installed", "tab", "pad_end"}, set(kinds))
        self.assertEqual((self.root / "ps5-address.txt").read_text(), HOST + "\n")

    def test_asks_for_the_address_and_offers_the_last_one(self):
        (self.root / "ps5-address.txt").write_text(HOST + "\n")
        with self.loader(typed=b"\n") as (proc, _):
            self.assertIn(f"Address of your PS5 [{HOST}]: ".encode(), os.read(proc.stdout.fileno(), 200))

    def test_says_what_to_do_when_the_mod_is_on_or_the_game_is_not(self):
        for where, words in (("already_running", "Press F10 on the PS5 keyboard"), ("no_game", "Start it, load your save")):
            with self.subTest(where), self.loader(HOST) as (proc, peer):
                peer.sendall(event("error", 1, where=where, errno=0, text="x"))
                peer.shutdown(socket.SHUT_WR)
                errors = b""
                while words.encode() not in errors:
                    part = proc.stderr.readline()
                    self.assertTrue(part, errors)
                    errors += part
                self.assertNotIn(b"diagnostic", errors.lower())

    def test_wrong_address_missing_file_and_no_loader(self):
        for bad in ("192.168.1.500", "1.2", "http://x", "-h; ls", "a b"):
            self.assertIn(b"not an address", self.refused(bad).stderr)
        out = self.refused(HOST)  # nobody listens
        self.assertEqual(out.returncode, 1)
        self.assertIn(b"does not answer", out.stderr)
        self.assertNotIn(b"Traceback", out.stderr)
        for old in self.root.glob("vinput-*.elf"):
            old.unlink()
        self.assertIn(b"vinput-VERSION.elf is missing", self.refused(HOST).stderr)

    def test_carried_prompts_that_did_not_start(self):
        said = []
        carried = diag_view.Carried(say=said.append)
        self.assertTrue(carried.line(dict(prompts=1, type="not_started", errno=111)))
        self.assertTrue(carried.line(dict(prompts=1, type="refused", why="no_room")))
        self.assertTrue(carried.line(dict(prompts=1, type="refused", why="new\x1b[2J")))
        self.assertFalse(carried.line(dict(prompts=1, type="icon")))
        self.assertIn("Playing works", said[0])
        self.assertIn("no free room", said[1])
        self.assertNotIn("\x1b", said[2])

    def test_commands_reach_the_mod_where_the_system_has_no_dontwait(self):  # Windows
        ours, theirs = socket.socketpair()
        with ours, theirs:
            ours.settimeout(1)
            with patch.object(diag_view, "socket", wraps=socket) as fake:
                del fake.MSG_DONTWAIT
                fake.fromfd = socket.fromfd
                control = diag_view.PlayControl(ours, None, None)
                self.assertTrue(control.stop())
                self.assertEqual(json.loads(theirs.recv(4096))["op"], "stop")
                while control.send(b"x" * 65536):  # full: refused at once, never waited for
                    pass


if __name__ == "__main__":
    unittest.main()

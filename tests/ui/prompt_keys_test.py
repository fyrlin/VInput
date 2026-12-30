#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise tools/prompt_keys.py with a synthetic program, private settings and loopback only."""
import json
import os
from pathlib import Path
import select
import signal
import socket
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[2] / "tools" / "prompt_keys.py"
MARK = b"KBM-OWN-KEYS-01:"
ROOM = 16384 - len(MARK)
PROGRAM = b"prefix" + MARK + bytes(ROOM) + b"suffix"
HELLO = {"type": "hello", "version": "test"}
READY = {"type": "ready"}
START = (HELLO, READY, {"type": "installed"}, {"type": "memory", "ok": True})
END = {"type": "end", "back": True, "stuck": False, "gone": False}
KEYS = {"gameplay": {"interact": ["T"], "reload": []}, "vehicle": {"handbrake": ["Q", "P"]}}


def icon(button, key, took):
    return dict(type="icon", button=button, key=key, ok=True, took=took)


def line(record):
    if isinstance(record, bytes):
        return record
    return json.dumps({"prompts": 1, **record}, separators=(",", ":")).encode() + b"\n"


def read_until(pipe, marker):
    data = b""
    while marker not in data:
        if not select.select([pipe], [], [], 5)[0]:
            raise TimeoutError(f"waiting for {marker!r}, got {data!r}")
        chunk = os.read(pipe.fileno(), 4096)
        if not chunk:
            raise EOFError(f"waiting for {marker!r}, got {data!r}")
        data += chunk
    return data


class PromptKeys(unittest.TestCase):
    def run_with(self, *records, program=PROGRAM, keys=None, expected=None, interrupt=False,
                 reject=False, existing=False, sensitivity=False, wait_for_eof=False):
        with tempfile.TemporaryDirectory() as tmp, socket.create_server(("127.0.0.1", 0)) as server:
            server.settimeout(5)
            root = Path(tmp).resolve()
            settings = root / "kbm-workbench"
            settings.mkdir()
            env = dict(os.environ, XDG_CONFIG_HOME=str(root), HOME=str(root))
            if keys is not None:
                (settings / "play-keys.json").write_text(json.dumps(keys))
            if sensitivity:
                (settings / "play-sensitivity.json").write_text('{"normal":2,"aim":0.5}')
            source, log = root / "synthetic.bin", root / "events.log"
            source.write_bytes(program)
            command = [sys.executable, "-B", TOOL, f"127.0.0.1:{server.getsockname()[1]}", source, log]
            if reject or existing:
                if existing:
                    log.write_bytes(b"keep this")
                result = subprocess.run(command, env=env, capture_output=True, timeout=5)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(b"already exists" if existing else b"keys do not fit", result.stderr)
                self.assertFalse(select.select([server], [], [], 0)[0], "unexpected connection")
                if existing:
                    self.assertEqual(log.read_bytes(), b"keep this")
                else:
                    self.assertFalse(log.exists())
                return

            stream = b"".join(map(line, records))
            output = b""
            # A shell running the suite in the background may pass SIG_IGN through exec.
            if interrupt and signal.getsignal(signal.SIGINT) == signal.SIG_IGN:
                signal.signal(signal.SIGINT, signal.default_int_handler)
                self.addCleanup(signal.signal, signal.SIGINT, signal.SIG_IGN)
            with subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as child:
                try:
                    peer, _ = server.accept()
                    with peer:
                        peer.settimeout(5)
                        with peer.makefile("rb") as upload:
                            sent = upload.read() if wait_for_eof else upload.read(len(program))
                            self.assertEqual(sent, program if expected is None else expected)
                        peer.sendall(stream)
                        if interrupt:
                            # Wait for the receive loop to print a record before sending SIGINT.
                            output += read_until(child.stdout, b"now shows" if READY in records else b"0 drawn")
                            child.send_signal(signal.SIGINT)
                            if not wait_for_eof:
                                output += read_until(child.stdout, b"Ending, and waiting")
                                if READY not in records:
                                    self.assertFalse(select.select([peer], [], [], .2)[0])
                                    stream += line(READY)
                                    peer.sendall(line(READY))
                                with peer.makefile("rb") as commands:
                                    self.assertEqual(json.loads(commands.readline()), {"prompts": 1, "op": "stop"})
                        if not wait_for_eof:
                            peer.shutdown(socket.SHUT_WR)
                        rest, errors = child.communicate(timeout=5)
                finally:
                    if child.poll() is None:
                        child.kill()
                self.assertEqual((child.returncode, errors), (0, b""))
            self.assertEqual(source.read_bytes(), program)
            self.assertEqual(log.stat().st_mode & 0o777, 0o600)
            self.assertEqual(log.read_bytes(), stream)
            return (output + rest).decode()

    def test_saved_keys_replace_only_the_reserved_bytes(self):
        text = b"version = 2\n[bindings.gameplay]\ninteract = T\nreload = none\n[bindings.vehicle]\nhandbrake = Q, P\n"
        expected = b"prefix" + MARK + text.ljust(ROOM, b"\0") + b"suffix"
        out = self.run_with(*START, icon(33, "T", 10), END, keys=KEYS, sensitivity=True, expected=expected)
        self.assertIn("3 changed by you", out)
        self.assertIn("Triangle now shows T", out)

    def test_no_saved_keys_leaves_program_unchanged(self):
        for keys in (None, {}, {"gameplay": {"interact": ["invalid binding"]}}):
            with self.subTest(keys=keys):
                out = self.run_with(*START, END, keys=keys, sensitivity=True)
                self.assertIn("0 changed by you", out)

    def test_last_byte_is_reserved_for_the_terminator(self):
        # Both sets fit the page's JSON limit. The second leaves no room for a trailing NUL.
        actions = {"key_" + a + b: ["A" * 20] * 7 for a in "abcdefghij" for b in "abcdefghij"}
        actions["end"] = ["B" * 20] * 5 + ["X" * 18]
        text = "version = 2\n[bindings.gameplay]\n" + "".join(
            f"{name} = {', '.join(keys)}\n" for name, keys in actions.items())
        self.assertEqual(len(text), ROOM - 1)
        expected = b"prefix" + MARK + text.encode() + b"\0suffix"
        self.run_with(*START, END, keys={"gameplay": actions}, expected=expected)
        actions["end"][-1] += "X"
        self.assertLess(len(json.dumps({"gameplay": actions})), 32768)
        self.run_with(keys={"gameplay": actions}, reject=True)

    def test_missing_or_duplicate_mark_refuses_before_connecting(self):
        for program in (b"no key marker", PROGRAM + MARK):
            with self.subTest(size=len(program)):
                self.run_with(keys=KEYS, program=program, reject=True)

    def test_existing_log_is_never_replaced(self):
        self.run_with(existing=True)

    def test_live_and_final_counts_names_times_and_missing_pictures(self):
        out = self.run_with(*START, icon(33, "E", 37), icon(30, "Space", 7), icon(33, "E", 12),
                            dict(type="icon", button=33, key="E", ok=False),
                            dict(type="icon", button=9, key=""),
                            dict(type="time", left=125000, drawn=3, full=False, watching=True),
                            dict(type="hidden", hidden=3, left=0), END)
        self.assertIn("Running", out)
        self.assertEqual(out.count("Triangle now shows E"), 1)
        self.assertIn("\r3 drawn ", out)
        self.assertNotIn(" left,", out)
        self.assertIn("DRAWN: 3 times. Shown at some time: Cross = Space, Triangle = E", out)
        self.assertIn("usually 12 ms, at most 37 ms", out)
        self.assertIn("Did not work at least once: Triangle", out)
        self.assertIn("Kept the game's picture", out)
        self.assertIn("picture 9", out)
        self.assertIn("The game is back as it was.\n", out)
        self.assertNotIn("stopped looking for new prompts", out)

    def test_return_to_original_picture_is_neither_a_drawing_nor_a_failure(self):
        out = self.run_with(*START, icon(33, "", 500), END)
        self.assertIn("NO KEYS SHOWN", out)
        self.assertNotIn("now shows", out)
        self.assertNotIn("DRAWN", out)
        self.assertNotIn("Did not work", out)
        out = self.run_with(*START, icon(33, "", 500), icon(33, "E", 12), icon(33, "", 900), END)
        self.assertEqual(out.count("Triangle now shows"), 1)
        self.assertIn("Triangle now shows E", out)
        self.assertIn("DRAWN: 1 ", out)
        self.assertIn("Shown at some time: Triangle = E", out)
        self.assertIn("usually 12 ms, at most 12 ms", out)
        self.assertNotIn("Did not work", out)

    def test_empty_and_unsuccessful_sessions(self):
        self.assertIn("no answer", self.run_with(b"unrelated output\n"))
        self.assertIn("NOT FOUND", self.run_with(*START, END))
        self.assertIn("FOUND, NOT DRAWN", self.run_with(*START, dict(type="icon", button=30, ok=False), END))
        for failure in (dict(type="memory", ok=False), dict(type="no_text")):
            with self.subTest(failure=failure):
                self.assertIn("NOT WORKING", self.run_with(HELLO, failure, END))
        for fields in (dict(full=True), dict(watching=False)):
            with self.subTest(fields=fields):
                out = self.run_with(*START, dict(type="time", left=1, drawn=0, **fields), END)
                self.assertIn("stopped looking for new prompts", out)

    def test_cleanup_outcomes_and_loss_of_contact(self):
        for flags in (dict(back=False), dict(stuck=True)):
            with self.subTest(flags=flags):
                out = self.run_with(*START, dict(END, **flags))
                self.assertIn("RESTART THE GAME", out)
                self.assertNotIn("back as it was", out)
        closed = self.run_with(*START, dict(END, gone=True, back=False, stuck=True))
        self.assertIn("THE GAME CLOSED", closed)
        self.assertNotIn("RESTART THE GAME", closed)
        self.assertIn("may still show a key", self.run_with(*START, dict(type="hidden", left=1), END))
        self.assertIn("ended early", self.run_with(*START))

    def test_all_refusals(self):
        reasons = {"no_game": "not found", "in_use": "already uses", "other_version": "not supported",
                   "not_playing": "normal play", "no_room": "no free room", "bad_keys": "not understood"}
        for why in ("unreadable", "bad_code", "no_mmap", "stopped", "write_failed", "unknown"):
            reasons[why] = why
        for why, phrase in reasons.items():
            with self.subTest(why=why):
                out = self.run_with(HELLO, dict(type="refused", why=why))
                self.assertIn("NOT STARTED", out)
                self.assertIn(phrase, out)
                self.assertIn("The game was not changed.", out)
        out = self.run_with(HELLO, dict(type="refused", why="write_failed", back=False))
        self.assertIn("RESTART THE GAME", out)
        self.assertNotIn("was not changed", out)

    def test_damaged_records_do_not_hide_the_final_result(self):
        for bad in (b'{"prompts":1,"type":\n', {}, dict(type=[]), dict(type="refused"),
                    dict(type="time", left=True, drawn=2), dict(type="memory", ok=1),
                    dict(type="icon", button=33, ok=True, key="E"), dict(type="hidden", left="1"),
                    dict(type="end", back=True), dict(END, stuck=0), dict(END, gone="false"),
                    dict(type="refused", why="no_game", back="false"),
                    dict(type="time", left=5, drawn=1, full="false"),
                    dict(type="time", left=5, drawn=1, watching=1)):
            with self.subTest(bad=bad):
                out = self.run_with(*START, bad, icon(33, "E", 7), END)
                self.assertIn("damaged", out)
                self.assertIn("Triangle now shows E", out)
                self.assertIn("The game is back as it was.", out)
                self.assertNotIn("stopped looking for new prompts", out)

    def test_ctrl_c_after_an_icon_does_not_claim_restoration(self):
        out = self.run_with(*START, icon(33, "E", 9), interrupt=True)
        self.assertIn("You ended it", out)
        self.assertIn("At most 45 seconds", out)
        self.assertIn("not certain", out)
        self.assertNotIn("The game is back as it was.", out)
        self.assertNotIn("ended early", out)

    def test_ctrl_c_before_ready_waits_to_send_stop(self):
        out = self.run_with(HELLO, dict(type="time", left=100, drawn=0), interrupt=True)
        self.assertIn("You ended it", out)

    def test_loaders_waiting_for_eof(self):
        out = self.run_with(*START, icon(33, "E", 9), END, wait_for_eof=True)
        self.assertIn("Triangle now shows E", out)
        self.assertIn("The game is back as it was.", out)
        out = self.run_with(*START, icon(33, "E", 9), wait_for_eof=True, interrupt=True)
        self.assertIn("You ended it", out)
        self.assertNotIn("back as it was", out)


if __name__ == "__main__":
    unittest.main()

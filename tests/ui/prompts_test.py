#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""The PC viewer and its second connection, with synthetic programs and loopback peers only."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, redirect_stdout, redirect_stderr
import io
import json
import os
from pathlib import Path
import queue
import select
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

from diagnostic_test import PROGRAM as VIEW, diag_view, event
from play_view_test import START as PLAY, END as FINISH, play_start, request
from prompt_keys_test import PROGRAM, HELLO, READY, END, KEYS, line, read_until
from prompt_keys import Prompts

CAMERA = dict(type="pad_camera", game=True, hook="installed")
KEY_TEXT = ("version = 2\n[keyboard]\neach_vehicle = true\nlayout = compact\n[bindings.gameplay]\ninteract = T\n"
            "reload = none\n[bindings.vehicle]\nhandbrake = Q, P\n")


class Loopback(unittest.TestCase):
    def setUp(self):
        self.server = socket.create_server(("127.0.0.1", 0))
        self.addCleanup(self.server.close)
        self.server.settimeout(4)
        self.address = self.server.getsockname()

    def accept(self, program=PROGRAM):
        peer, _ = self.server.accept()
        self.addCleanup(peer.close)
        peer.settimeout(4)
        reader = peer.makefile("rb")
        self.addCleanup(reader.close)
        self.assertEqual(reader.read(len(program)), program)
        return peer, reader

    def expect(self, reader, op, **fields):
        data = reader.readline()
        self.assertTrue(data.endswith(b"\n"), data)
        self.assertEqual(json.loads(data), dict(prompts=1, op=op, **fields))

    def quiet(self, sock):
        self.assertFalse(select.select([sock], [], [], .2)[0], "unexpected connection, command or EOF")


class LivePrompts(Loopback):
    def start(self, address=None):
        self.messages = queue.Queue()
        self.worker = Prompts(address or self.address, PROGRAM, None, say=self.messages.put, pause=.05)
        self.addCleanup(self.worker.stop, .2)
        self.worker.start()
        self.event = self.worker.event

    def ready(self):
        self.start()
        self.event(CAMERA)
        peer, reader = self.accept()
        peer.sendall(line(HELLO) + line(READY))
        self.expect(reader, "keys", text="version = 2\n[keyboard]\neach_vehicle = true\n")
        self.expect(reader, "now", context=None, layer="")
        return peer, reader

    def finish(self, peer, reader):
        self.event(dict(type="pad_end"))
        self.expect(reader, "stop")
        peer.sendall(line(END))
        self.assertEqual(reader.read(), b"")
        self.worker.stop(1)
        self.assertIn("back as it was", self.messages.get(timeout=1))

    def test_wait_for_game_and_ready_then_send_latest_keys_and_context(self):
        self.start()
        self.event(dict(type="pad_keys", own={}, layout="standard"))
        self.event(dict(type="pad_live", context="menu"))
        for camera in (dict(CAMERA, game=False), dict(CAMERA, hook="none"), dict(CAMERA, hook="removed")):
            self.event(camera)
            self.quiet(self.server)
        self.event(dict(CAMERA, hook="adopted"))
        peer, reader = self.accept()
        peer.sendall(line(HELLO))
        self.event(dict(type="pad_keys", own=KEYS, layout="compact"))
        self.event(dict(type="pad_live", context="vehicle", layers=["radio"]))
        self.quiet(peer)
        peer.sendall(line(READY))
        self.expect(reader, "keys", text=KEY_TEXT)
        self.expect(reader, "now", context="vehicle", layer="radio")
        self.event(dict(type="pad_keys", own=KEYS, layout="standard"))
        self.expect(reader, "keys", text=KEY_TEXT.replace("compact", "standard"))
        self.event(dict(type="pad_keys", own={"gameplay": {"interact": ["G"]}}, layout="standard"))
        self.expect(reader, "keys", text="version = 2\n[keyboard]\neach_vehicle = true\nlayout = standard\n[bindings.gameplay]\ninteract = G\n")
        self.finish(peer, reader)

    def test_context_and_layer_clear_on_each_kind_of_uncertainty(self):
        peer, reader = self.ready()
        for unknown in (dict(context=None), dict(context="vehicle", confirmed=False),
                        dict(context="vehicle", layers=["unknown"]), dict(context="gameplay", layers=["aiming", "weapon_wheel"]),
                        dict(context="vehicle", layers=["weapon_wheel", "radio"])):
            with self.subTest(unknown=unknown):
                self.event(dict(type="pad_live", context="gameplay", layers=["weapon_wheel"]))
                self.expect(reader, "now", context="gameplay", layer="weapon_wheel")
                self.event(dict(type="pad_live", **unknown))
                self.expect(reader, "now", context=None, layer="")
        self.event(dict(type="pad_live", context="map", layers=[]))
        self.expect(reader, "now", context="map", layer="")
        self.finish(peer, reader)

    def test_talking_and_minigame_replace_the_previous_layer(self):
        peer, reader = self.ready()
        self.event(dict(type="pad_live", context="vehicle", keys=["E"], layers=["talking"]))
        self.expect(reader, "now", context="vehicle", layer="talking")
        self.event(dict(type="pad_live", context="minigame", minigame="hotwire", layers=[]))
        self.expect(reader, "now", context="minigame", layer="")
        self.event(dict(type="pad_live", context="gameplay", layers=[]))
        self.expect(reader, "now", context="gameplay", layer="")
        self.finish(peer, reader)

    def test_repeated_rmb_changes_end_in_the_last_state(self):
        def rmb(down):
            self.event(dict(type="pad_live", context="gameplay", confirmed=True,
                            keys=["RMB"] if down else [], layers=["aiming"] if down else []))

        self.start()
        self.event(CAMERA)
        peer, reader = self.accept()
        peer.sendall(line(HELLO))
        # A burst before ready must leave only its final state for the first command.
        for _ in range(100):
            rmb(True)
            rmb(False)
        rmb(True)
        peer.sendall(line(READY))
        self.expect(reader, "keys", text="version = 2\n[keyboard]\neach_vehicle = true\n")
        self.expect(reader, "now", context="gameplay", layer="aiming")
        for _ in range(3):
            rmb(False)
            self.expect(reader, "now", context="gameplay", layer="")
            rmb(True)
            self.expect(reader, "now", context="gameplay", layer="aiming")
        for _ in range(100):
            rmb(True)
            rmb(False)
        self.expect(reader, "now", context="gameplay", layer="")
        self.finish(peer, reader)

    def test_retry_after_no_game_not_playing_and_closed_game(self):
        self.start()
        self.event(dict(type="pad_live", context="vehicle"))
        self.event(dict(type="pad_keys", own=KEYS, layout="compact"))
        self.event(CAMERA)
        for why in ("no_game", "not_playing"):
            peer, reader = self.accept()
            peer.sendall(line(HELLO) + line(dict(type="refused", why=why)))
            self.assertEqual(reader.read(), b"")
        self.assertIn("waiting for normal play", self.messages.get(timeout=2))
        for attempt in range(2):
            peer, reader = self.accept()
            peer.sendall(line(HELLO) + line(READY))
            self.expect(reader, "keys", text=KEY_TEXT)
            self.expect(reader, "now", context="vehicle", layer="")
            if not attempt:
                peer.sendall(line(dict(END, gone=True)))
                self.assertEqual(reader.read(), b"")
            else:
                self.finish(peer, reader)

    def test_no_retry_until_camera_is_good_again(self):
        self.start()
        self.event(CAMERA)
        peer, reader = self.accept()
        self.event(dict(CAMERA, game=False))
        peer.sendall(line(HELLO) + line(dict(type="refused", why="no_game")))
        self.assertEqual(reader.read(), b"")
        self.quiet(self.server)
        self.event(CAMERA)
        peer, reader = self.accept()
        peer.sendall(line(HELLO) + line(dict(type="refused", why="other_version")))
        self.assertIn("NOT STARTED", self.messages.get(timeout=2))
        self.quiet(self.server)

    def test_no_start_after_pad_end(self):
        self.start()
        self.event(dict(type="pad_end"))
        self.event(CAMERA)
        self.worker.stop(1)
        self.quiet(self.server)

    def test_stop_before_ready_waits_and_only_sends_stop(self):
        self.start()
        self.event(CAMERA)
        peer, reader = self.accept()
        peer.sendall(line(HELLO))
        with ThreadPoolExecutor(max_workers=1) as pool:
            stopped = pool.submit(self.worker.stop, 2)
            self.quiet(peer)
            peer.sendall(line(READY))
            self.expect(reader, "stop")
            self.assertFalse(stopped.done())
            peer.sendall(line(END))
            self.assertEqual(reader.read(), b"")
            stopped.result(timeout=2)
        self.assertIn("back as it was", self.messages.get(timeout=1))

    def test_refused_connection(self):
        # A bound port with no listener stays reserved for the duration of this test.
        with socket.socket() as unused:
            unused.bind(("127.0.0.1", 0))
            self.start(unused.getsockname())
            self.event(CAMERA)
            self.assertIn("mod goes on", self.messages.get(timeout=2))
            self.event(dict(type="pad_live", context="menu"))

    def test_no_first_answer(self):
        self.start()
        self.event(CAMERA)
        peer, reader = self.accept()
        # The combined tool waits ten seconds. Only the standalone loader may half-close after two.
        self.assertFalse(select.select([peer], [], [], 9)[0])
        self.assertEqual(reader.read(), b"")
        self.assertIn("did not answer", self.messages.get(timeout=2))
        self.quiet(self.server)

    def test_no_answer_to_stop_expires_even_before_mod_eof(self):
        self.assertEqual(Prompts.END, 45)
        with patch.object(Prompts, "END", .6):
            peer, reader = self.ready()
            self.event(dict(type="pad_end"))
            self.expect(reader, "stop")
            self.quiet(peer)
            self.assertEqual(reader.read(), b"")
            self.assertIn("not certain", self.messages.get(timeout=1))

    def test_hello_but_never_ready_also_expires_on_pad_end(self):
        with patch.object(Prompts, "END", .3):
            self.start()
            self.event(CAMERA)
            peer, reader = self.accept()
            peer.sendall(line(HELLO))
            self.event(dict(type="pad_end"))
            self.assertEqual(reader.read(), b"")
            self.assertIn("not certain", self.messages.get(timeout=1))

    def test_nonreading_peer_cannot_block_mod_events(self):
        # Bound both socket buffers so a single large keys record cannot drain.
        connect = socket.create_connection
        client = None

        def small_buffer(*args, **kwargs):
            nonlocal client
            client = connect(*args, **kwargs)
            client.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096)
            return client

        self.server.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        with patch("socket.create_connection", small_buffer), patch.object(Prompts, "END", .3):
            self.start()
            actions = {"key_" + a + b: ["A" * 20] * 8 for a in "abcdef" for b in "abcdefghijklmnopqrstuvwxyz"}
            self.event(dict(type="pad_keys", own={"gameplay": actions}, layout="standard"))
            self.event(CAMERA)
            peer, _ = self.accept()
            peer.sendall(line(HELLO) + line(READY))
            self.assertTrue(select.select([peer], [], [], 2)[0])  # commands arriving, never read
            # Acknowledging the first bytes may briefly free some space. Keep offering
            # updates until the sender has stayed blocked for two polling intervals.
            for layout in ("compact", "standard") * 5:
                self.event(dict(type="pad_keys", own={"gameplay": actions}, layout=layout))
                peer.sendall(line(dict(type="installed")))
                self.assertIn("active", self.messages.get(timeout=1))
                if not select.select([], [client], [], .1)[1]:
                    break
            else:
                self.fail("send buffer did not fill")
            done = threading.Event()

            def update():
                for _ in range(2500):
                    self.event(dict(type="pad_live", context="vehicle"))
                    self.event(dict(type="pad_live", context="menu"))
                self.event(dict(type="pad_end"))
                done.set()

            threading.Thread(target=update, daemon=True).start()
            self.assertTrue(done.wait(1), "mod blocked by unread commands")
            self.assertIn("not certain", self.messages.get(timeout=2))


MOD = b"synthetic mod program"
CAMERA_LINE = event("pad_camera", 4, hook="installed", game=True, follow_held=True, version="test", version_from="unknown")
KEY_LINE = event("pad_keys", 2, layout="compact", own=KEYS)
LIVE_LINE = event("pad_live", 3, context="vehicle", layers=["radio"], keys=["PrivateTestKey"], buttons=[],
                  left=[128, 128], right=[128, 128], l2=0, r2=0, actions=[], turned=[0, 0], dropped=0)


class PromptsViewer(Loopback):
    def setUp(self):
        super().setUp()
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.env = dict(os.environ, HOME=str(root), XDG_CONFIG_HOME=str(root), XDG_RUNTIME_DIR=str(root))
        self.mod, self.prompts = root / "mod.bin", root / "prompts.bin"
        self.mod.write_bytes(MOD)
        self.prompts.write_bytes(PROGRAM)
        self.log = root / "play.jsonl"
        self.second = root / "play.prompts.jsonl"
        self.base = [*VIEW, "--connect", f"127.0.0.1:{self.address[1]}", "--prompts", self.prompts]
        self.command = [*self.base, "--send", self.mod, "--log", self.log]

    def rejected(self, command):
        result = subprocess.run(command, env=self.env, capture_output=True, timeout=4)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(select.select([self.server], [], [], 0)[0], "unexpected connection")
        return result.stderr

    def test_prompts_requires_both_send_and_log(self):
        for extra in ([], ["--send", self.mod], ["--log", self.log]):
            with self.subTest(extra=extra):
                self.assertIn(b"--prompts requires --send and --log", self.rejected(self.base + extra))
        self.assertFalse(self.log.exists() or self.second.exists())

    def test_existing_logs_are_preserved_before_connecting(self):
        for path, other in ((self.log, self.second), (self.second, self.log)):
            with self.subTest(path=path):
                path.write_bytes(b"keep this")
                self.assertIn(path.name.encode(), self.rejected(self.command))
                self.assertEqual(path.read_bytes(), b"keep this")
                self.assertFalse(other.exists())
                path.unlink()

    def test_missing_prompts_file_starts_nothing(self):
        self.prompts.unlink()
        self.assertIn(self.prompts.name.encode(), self.rejected(self.command))
        self.assertFalse(self.log.exists() or self.second.exists())

    def test_missing_send_file_opens_nothing_and_same_log_can_be_retried(self):
        self.mod.unlink()
        self.assertIn(self.mod.name.encode(), self.rejected(self.command))
        self.assertFalse(self.log.exists())
        self.assertFalse(self.second.exists())

        self.mod.write_bytes(MOD)
        with self.viewer() as session:
            self.finish_session(*session)
        self.assertEqual(self.log.read_bytes(), PLAY + KEY_LINE + CAMERA_LINE + FINISH)

    @contextmanager
    def viewer(self, *args, start=PLAY):
        with subprocess.Popen([*self.command, *args], env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            try:
                mod, _ = self.accept(MOD)
                mod.sendall(start + KEY_LINE + LIVE_LINE + CAMERA_LINE)
                peer, reader = self.accept()
                peer.sendall(line(HELLO) + line(READY))
                self.expect(reader, "keys", text=KEY_TEXT)
                self.expect(reader, "now", context="vehicle", layer="radio")
                yield proc, mod, peer, reader
            finally:
                if proc.poll() is None:
                    proc.kill()

    def finish_session(self, proc, mod, peer, reader):
        mod.sendall(FINISH)
        self.expect(reader, "stop")
        peer.sendall(line(END))
        self.assertEqual(reader.read(), b"")
        mod.shutdown(socket.SHUT_WR)
        output, errors = proc.communicate(timeout=4)
        self.assertEqual(proc.returncode, 0, errors)
        self.assertIn(b"Pad end: pc", output)
        self.assertIn(b"back as it was", output)
        self.assertEqual(self.second.read_bytes(), line(HELLO) + line(READY) + line(END))

    def leave_running(self, reason):
        with self.viewer(start=play_start(0)) as (proc, mod, peer, reader):
            peer.sendall(line(dict(type="waiting")) * 2 + line(dict(type="link")) + line(dict(type="installed")))
            first = read_until(proc.stdout, b"Prompts: active.")
            self.assertIn(b"No time limit", first)
            self.assertEqual(first.count(b"waiting for normal play"), 1)
            self.assertNotIn(b"only while the PC is connected", first)
            if reason == "interrupt":
                proc.send_signal(signal.SIGINT)
            else:
                if reason == "prompts first":
                    peer.shutdown(socket.SHUT_WR)
                    self.assertEqual(reader.read(), b"")
                mod.shutdown(socket.SHUT_WR)
            self.assertEqual(reader.read(), b"")  # no stop command on the second connection
            out, errors = proc.communicate(timeout=5)
            self.assertIn(b"mod may still be running", errors)
            self.assertIn(b"F10", errors)
            self.assertNotIn(b"Ending the button prompts", errors)
            for warning in (b"restart the console", b"restart the game", b"without pad_end"):
                self.assertNotIn(warning, (first + out + errors).lower())

    def test_unlimited_ctrl_c_leaves_prompts_running(self):
        if signal.getsignal(signal.SIGINT) == signal.SIG_IGN:
            signal.signal(signal.SIGINT, signal.default_int_handler)
            self.addCleanup(signal.signal, signal.SIGINT, signal.SIG_IGN)
        self.leave_running("interrupt")

    def test_unlimited_connection_loss_leaves_prompts_running(self):
        self.leave_running("mod first")

    def test_unlimited_connection_loss_with_prompts_disconnected_first(self):
        self.leave_running("prompts first")

    def test_unlimited_f10_still_stops_the_prompts_and_checks_the_result(self):
        with self.viewer(start=play_start(0)) as (proc, mod, peer, reader):
            # Installation alone does not mean the independent link is up.
            peer.sendall(line(dict(type="installed")))
            read_until(proc.stdout, b"only while the PC is connected")
            peer.sendall(line(dict(type="link")))
            read_until(proc.stdout, b"keep working without the PC")
            mod.sendall(FINISH.replace(b'"pc"', b'"f10"'))
            self.expect(reader, "stop")
            peer.sendall(line(END))
            self.assertEqual(reader.read(), b"")
            mod.shutdown(socket.SHUT_WR)
            out, errors = proc.communicate(timeout=4)
            self.assertEqual(proc.returncode, 0, errors)
            self.assertIn(b"Mod stopped with F10.", out)
            self.assertIn(b"back as it was", out)
            self.assertNotIn(b"PC disconnected", errors)
            self.assertNotIn(diag_view.PAD_RESTART.encode(), errors)

    def test_two_connections_separate_logs_and_pad_end_before_eof(self):
        with self.viewer() as (proc, mod, peer, reader):
            for t, (context, layer, keys) in enumerate((("gameplay", "aiming", ["RMB"]),
                                                        ("vehicle", "talking", ["E"]),
                                                        ("minigame", "", [])), 5):
                mod.sendall(event("pad_live", t, context=context, layers=[layer] if layer else [], keys=keys,
                                  minigame="hotwire" if context == "minigame" else "", actions=[], buttons=[],
                                  left=[128, 128], right=[128, 128], l2=0, r2=0, turned=[0, 0], dropped=0))
                self.expect(reader, "now", context=context, layer=layer)
            changed = event("pad_keys", 8, layout="standard", own={})
            mod.sendall(changed)
            self.expect(reader, "keys", text="version = 2\n[keyboard]\neach_vehicle = true\nlayout = standard\n")
            self.finish_session(proc, mod, peer, reader)
        self.assertEqual(self.log.read_bytes(), PLAY + KEY_LINE + CAMERA_LINE + changed + FINISH)
        for path in (self.log, self.second):
            self.assertEqual(path.stat().st_mode & 0o777, 0o600)

    def test_dropped_prompts_leave_mod_and_web_page_running(self):
        with self.viewer("--web") as (proc, mod, peer, reader):
            link = read_until(proc.stderr, b"Input is visible").splitlines()[0].decode()
            reader.close()
            peer.close()
            read_until(proc.stdout, b"connection ended early")
            changed = event("pad_keys", 5, layout="standard", own={})
            mod.sendall(changed)
            read_until(proc.stdout, b"Keys | defaults")
            self.assertEqual(request(link, "GET", "/play.html")[0], 200)
            mod.sendall(FINISH)
            mod.shutdown(socket.SHUT_WR)
            read_until(proc.stderr, b"Input ended")
            status, records = request(link, "GET", "/api/stream")
            self.assertEqual(status, 200)
            self.assertIn(changed, records)
            self.assertIn(b"pad_end", records)
            self.assertNotIn(b"PrivateTestKey", records)
        self.assertEqual(self.log.read_bytes(), PLAY + KEY_LINE + CAMERA_LINE + changed + FINISH)
        self.assertEqual(self.second.read_bytes(), line(HELLO) + line(READY))

    def test_worker_start_failure_leaves_the_mod_running(self):
        with patch.object(Prompts, "start", side_effect=RuntimeError("no thread")), patch.dict(os.environ, self.env), \
                patch.object(sys, "argv", list(map(str, self.command[2:]))), redirect_stdout(io.StringIO()) as out, \
                redirect_stderr(io.StringIO()) as err, ThreadPoolExecutor(max_workers=1) as pool:
            result = pool.submit(diag_view.main)
            mod, _ = self.accept(MOD)
            mod.sendall(PLAY + CAMERA_LINE + FINISH)
            mod.shutdown(socket.SHUT_WR)
            self.assertEqual(result.result(timeout=4), 0)
        self.assertIn("mod goes on", err.getvalue())
        self.assertIn("Pad end: pc", out.getvalue())
        self.assertEqual(self.log.read_bytes(), PLAY + CAMERA_LINE + FINISH)
        self.assertFalse(select.select([self.server], [], [], 0)[0])


if __name__ == "__main__":
    unittest.main()

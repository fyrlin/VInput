#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Only synthetic input and loopback. Optionally point KBM_PAD_SIMULATED and KBM_PROBE at a host build."""
from contextlib import contextmanager, redirect_stderr, redirect_stdout
import http.client
import io
import json
import os
from pathlib import Path
import re
import select
import socket
import subprocess
import tempfile
import threading
import time
import unittest
from unittest.mock import Mock, patch
from urllib.parse import urlsplit

from diagnostic_test import PROGRAM, ROOT, diag_view, event

PROBE = Path(os.environ.get("KBM_PROBE", ROOT / "build/kbm_probe"))
SIMULATOR = Path(os.environ.get("KBM_PAD_SIMULATED", ROOT / "build/kbm_pad_simulated"))


def play_start(seconds=600, **fields):
    return (event("pad_hello", 0, mode="play", seconds=seconds, user=1, version="1", system="simulated", **fields) +
            event("pad_added", 1, ok=True) + event("pad_context", 1, context="menu") +
            event("hello", 1, mode="watch", seconds=seconds, system="simulated", version="1"))


START = play_start()
LIVE = event("pad_live", 541000000, context="gameplay", layers=["aiming"], keys=["PrivateTestKey", "RMB", "W"],
             actions=["aim", "move_forward"], buttons=["L2", "L3"], left=[128, 0], right=[255, 128],
             l2=255, r2=32, turned=[52.1, -3.2], dropped=4)
HOTWIRE = event("pad_live", 542000000, context="minigame", minigame="hotwire", layers=[], keys=["W", "D"],
                actions=["minigame_up", "minigame_right"], buttons=[], left=[218, 37], right=[204, 26],
                l2=0, r2=0, turned=[52.1, -3.2], dropped=4, aim_held=[.6, .8])
DRIVING = dict(context="vehicle", minigame="", buttons=["R2"], left=[128, 128], right=[128, 128], l2=0, r2=255)
REJECTED = dict(DRIVING, confirmed=False, confirmed_time_us=1_048_000)
NEUTRAL = dict(DRIVING, context="gameplay", buttons=[], r2=0, confirmed=True, confirmed_time_us=1_064_000)
AIM = dict(raw=[110, -37], blocked=[7, 0], other=[4, 3], skipped=[-1, 0], sent=[100, -40], to_game=[0, 0],
           degrees=[2.2, -.88], motion_hz=125, usb_lost=3, backend="native", aim_status="unavailable",
           aim_in_use="none", consumed="no_interface")
MOVE = dict(ms=81, reports=10, raw=[100, -40], sent=[100, -40], degrees=[2.2, -.88], peak=2350,
            after_deg=[.125, -.05], stick_tail_ms=None)
END = (event("pad_removed", 551000000, ok=True) + event("end", 552000000, reason="pc") +
       event("pad_end", 551000000, reason="pc"))


@contextmanager
def viewer(tmp, *args):
    with socket.socket() as server:
        server.settimeout(4)
        server.bind(("127.0.0.1", 0))
        server.listen(1)
        cmd = [*PROGRAM, "--web", "--connect", f"127.0.0.1:{server.getsockname()[1]}", *args]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              env=dict(os.environ, XDG_RUNTIME_DIR=str(tmp), XDG_CONFIG_HOME=str(tmp))) as proc:
            try:
                link = proc.stderr.readline().decode().strip()
                with server.accept()[0] as peer:
                    peer.settimeout(4)
                    yield proc, link, peer
            finally:
                proc.terminate()
                proc.wait(timeout=4)


@contextmanager
def stream(link):
    url = urlsplit(link)
    conn = http.client.HTTPConnection(url.hostname, url.port, timeout=4)
    try:
        conn.request("GET", "/api/stream", headers={"X-KBM-Token": url.fragment.split("=")[1]})
        with conn.getresponse() as response:
            yield response
    finally:
        conn.close()


def stream_start(link):
    with stream(link) as response:
        return response.read1(65536)


def request(link, method="POST", path="/api/stop", body=None, **extra):
    url = urlsplit(link)
    conn = http.client.HTTPConnection(url.hostname, url.port, timeout=4)
    try:
        headers = {"X-KBM-Token": url.fragment.split("=")[1], **extra}
        conn.request(method, path, body=body, headers=headers)
        with conn.getresponse() as response:
            return response.status, response.read()
    finally:
        conn.close()


def pc_settings(tmp):
    folder = Path(tmp) / "kbm-workbench"
    folder.mkdir(exist_ok=True)
    (folder / "play-sensitivity.json").write_text(json.dumps(dict(normal=3, aim=1)))
    (folder / "play-keys.json").write_text(json.dumps({"gameplay": {"jump": ["F7"]}}))


class PlayViewer(unittest.TestCase):
    def test_stalled_profile_and_partial_write(self):
        for case in ("deadline", "stop", "partial", "broken"):
            sender, peer = socket.socketpair()
            with self.subTest(case=case), sender, peer, redirect_stderr(io.StringIO()) as err:
                sender.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096)
                if case in ("deadline", "stop"):
                    sender.setblocking(False)
                    with self.assertRaises(BlockingIOError):
                        while True:
                            sender.send(b"x" * 8192)
                if case == "broken":
                    peer.shutdown(socket.SHUT_RD)
                sender.settimeout(150)
                profile = Mock()
                profile.change.return_value = "version = 2\n#" + "x" * 60000
                feed = diag_view.Feed()
                control = diag_view.PlayControl(sender, feed, profile)
                attempted = threading.Event()
                send = control.send

                def observe(data):
                    result = send(data)
                    attempted.set()
                    return result

                control.send = observe
                start = time.monotonic()
                worker = threading.Thread(target=control.write, daemon=True)
                worker.start()
                self.assertTrue(attempted.wait(1))
                if case == "stop":
                    self.assertFalse(control.stop())
                worker.join(2.6 if case == "deadline" else .5)
                self.assertFalse(worker.is_alive())
                self.assertLess(time.monotonic() - start, 2.7 if case == "deadline" else 1)
                self.assertTrue(control.closed.is_set())
                self.assertFalse(control.stop())
                self.assertIn("Use F10 on the keyboard to stop", err.getvalue())
                self.assertIn(b'"viewer_control": false', b"".join(feed.snapshot.values()))
                self.assertEqual(sender.gettimeout(), 150)
                peer.sendall(b"still reading")
                self.assertEqual(sender.recv(13), b"still reading")
                if case == "partial":
                    peer.settimeout(.5)
                    head = peer.recv(65536)
                    self.assertTrue(head.startswith(b'{"play":1'))
                    self.assertNotIn(b"stop", head)
                    self.assertNotIn(b"\n", head)

    def test_replay_preserves_stop_deadline_without_replaying_live_input(self):
        feed = diag_view.Feed()
        current = diag_view.Client(None, None, None)
        feed.clients.add(current)
        switch = event("pad_context", 540000000, context="minigame", minigame="hotwire")
        for line in (START + switch + HOTWIRE).splitlines(keepends=True):
            feed.put(json.loads(line), line)
        self.assertIn(HOTWIRE, current.pending)
        self.assertIn(switch, feed.replay())
        self.assertNotIn(b"pad_live", feed.replay())
        with patch.object(diag_view.time, "monotonic", return_value=10) as clock:
            feed.notice("viewer_stop_ms", 0)
            for age in (.25, 1.75, 4):
                clock.return_value = 10 + age
                self.assertEqual(json.loads(feed.replay().splitlines()[-1]), {"viewer_stop_ms": int(age * 1000)})
        for line in END.splitlines(keepends=True):
            feed.put(json.loads(line), line)
        self.assertNotIn(b"viewer_stop_ms", feed.replay())
        for line in START.splitlines(keepends=True):
            feed.put(json.loads(line), line)
        self.assertEqual(feed.replay(), START)

    def test_measurement_records(self):
        aim = json.loads(event("pad_aim", 100000, **AIM))
        move = json.loads(event("pad_move", 110000, **MOVE))
        for state in ("no_interface", "unknown", "no", "yes"):
            self.assertTrue(diag_view.valid(dict(aim, consumed=state)))
        self.assertTrue(diag_view.valid(move))
        self.assertTrue(diag_view.valid(dict(move, stick_tail_ms=0)))
        for record in (aim, move):
            for key in record:
                self.assertFalse(diag_view.valid({k: v for k, v in record.items() if k != key}), key)
            for bad in (dict(sent=[False, 1]), dict(raw=[.5, 0]), dict(degrees=[float("inf"), 0])):
                self.assertFalse(diag_view.valid(dict(record, **bad)))
        for bad in (dict(backend="guess"), dict(consumed=True), dict(usb_lost=-1), dict(motion_hz=-1),
                    dict(aim_status="ok"), dict(aim_in_use="auto"), dict(to_game=[0])):
            self.assertFalse(diag_view.valid(dict(aim, **bad)))
        for bad in (dict(ms=-1), dict(stick_tail_ms=-1), dict(peak=-1), dict(reports=True), dict(after_deg=0)):
            self.assertFalse(diag_view.valid(dict(move, **bad)))
        for mode in ("keys", "steps"):
            run = diag_view.PadRun(dict(mode=mode, time_us=0))
            self.assertFalse(run.accept(aim))
            self.assertFalse(run.accept(move))

    def test_measurement_log_and_replay(self):
        samples = [event("pad_aim", i * 100000, **AIM) for i in range(1, 12)]
        move = event("pad_move", 550000, **MOVE)
        stream = START + b"".join(samples[:5]) + move + b"".join(samples[5:]) + END
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "measure.jsonl"
            result = subprocess.run([*PROGRAM, "--log", log], input=stream, capture_output=True, check=True, timeout=4)
            self.assertEqual(log.read_bytes(), START + samples[0] + move + samples[-1] + END)
            self.assertEqual(result.stdout.count(b"Calculated only. The game does not receive this."), 2)
            self.assertIn(b"raw=[110, -37]", result.stdout)
            self.assertIn(b"stick_tail_ms=unused", result.stdout)
        feed = diag_view.Feed()
        client = diag_view.Client(None, None, None)
        feed.clients.add(client)
        for line in stream.splitlines(keepends=True):
            feed.put(json.loads(line), line)
        self.assertTrue(all(line in client.pending for line in samples))
        self.assertIn(move, feed.replay())
        self.assertIn(samples[-1], feed.replay())
        self.assertNotIn(samples[0], feed.replay())

    def test_camera_records(self):
        base = dict(hook="installed", game=True, version="01.002.001", version_from="system", follow_held=True)
        def record(**change):
            return json.loads(event("pad_camera", 2_000_000, **{**base, **change}))
        for good in (record(), record(hook="none", game=False, version="", version_from="unknown")):
            self.assertTrue(diag_view.valid(good))
        for bad in (dict(hook="maybe"), dict(hook=[]), dict(game=1), dict(version=1), dict(version_from="x"), dict(follow_held=None)):
            with self.subTest(bad):
                self.assertFalse(diag_view.valid(record(**bad)))
        session = diag_view.Session()
        for line in START.splitlines():
            session.accept(json.loads(line))
        self.assertTrue(session.accept(record()))
        self.assertIn("change in place", session.pad.display(record()))
        self.assertIn("vehicles", session.pad.display(record(follow_held=False)))
        self.assertIn("NOT RESTORED", session.pad.display(record(hook="not_removed")))

    def test_automatic_selection_and_historical_report(self):
        state = dict(context_from="simulated", no_context="no_facts", context_assumed=False)
        aim = dict(aim_status="unavailable", aim_in_use="none")
        for reason in ("no_facts", "incomplete", "dead", "settling", "not_in_control", "changing_seat"):
            message = json.loads(event("pad_context", 2, context=None, **dict(state, no_context=reason)))
            self.assertTrue(diag_view.valid(message), reason)
        for bad in (dict(context_from="player"), dict(context_from=[]), dict(context_assumed=1),
                    dict(context_assumed=True), dict(no_context="none"), dict(no_context="unknown")):
            self.assertFalse(diag_view.valid(dict(message, **bad)), bad)
        self.assertFalse(diag_view.valid(json.loads(event("pad_context", 2, context=None))))
        # A reliable neutral frame has no selection fields. The current mode can differ
        # from the previous confirmed report on a live sample after a rejected write.
        neutral = dict(NEUTRAL, context=None)
        self.assertTrue(diag_view.valid(json.loads(event("pad", 1064000, **neutral))))
        prior = json.loads(event("pad_live", 1064000, **REJECTED, **state, **aim, dropped=2))
        self.assertTrue(diag_view.valid(prior))
        for bad in (dict(aim_status="waiting"), dict(aim_in_use="auto"), dict(no_context=None)):
            self.assertFalse(diag_view.valid(dict(prior, **bad)), bad)
        lockpicking = dict(json.loads(HOTWIRE), **dict(state, no_context="none"), **aim, minigame="lockpicking")
        self.assertTrue(diag_view.valid(lockpicking))
        self.assertFalse(diag_view.valid(dict(lockpicking, context_from="player")))
        self.assertTrue(diag_view.valid(dict(prior, context_from="player", no_context="none", context="boat")))
        self.assertFalse(diag_view.valid(dict(message, context=[])))

    def test_automatic_stream(self):
        state = dict(context_from="simulated", context_assumed=False, no_context="settling")
        pause = event("pad_context", 5, context=None, **state)
        car = event("pad_context", 150005, context="vehicle", **dict(state, context_assumed=True, no_context="none"))
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "auto.jsonl"
            sample = event("pad_live", 100000, context=None, **state, aim_status="unavailable", aim_in_use="none",
                           buttons=[], actions=[], keys=["F5"], layers=[], left=[128, 128], right=[128, 128],
                           l2=0, r2=0, dropped=0, turned=[0, 0])
            result = subprocess.run([*PROGRAM, "--log", log], input=START + pause + sample + car + END, capture_output=True, check=True, timeout=4)
            self.assertIn(b"Automatic (simulated) | waiting for a stable mode", result.stdout)
            self.assertIn(b"vehicle | Automatic (simulated) | assumed", result.stdout)
            self.assertIn(b"F5 automatic", result.stdout)
            self.assertNotIn(b"F6", result.stdout)  # an older log
            self.assertIn(pause, log.read_bytes())
            self.assertNotIn(b"pad_live", log.read_bytes())
        for by_hand, words in ((False, "F6 unlocks"), (True, "F6 locks")):
            message = dict(json.loads(car), by_hand=by_hand)
            self.assertTrue(diag_view.valid(message))
            self.assertIn(words, diag_view.PadRun(dict(time_us=0, mode="play")).display(message))
        self.assertFalse(diag_view.valid(dict(json.loads(car), by_hand=1)))

    def test_hotwire(self):
        switch = event("pad_context", 541900000, context="minigame", minigame="hotwire")
        self.assertTrue(diag_view.valid(json.loads(switch)))
        self.assertTrue(diag_view.valid(dict(json.loads(LIVE), minigame="")))
        point = json.loads(HOTWIRE)
        self.assertTrue(diag_view.valid(point))
        for held in ([0, 0], [.707, .707], [-1, 0]):
            self.assertTrue(diag_view.valid(dict(point, aim_held=held)))
        for bad in ([1], [True, 0], [1.01, 0], [1, 1], [0, "0"], None):
            self.assertFalse(diag_view.valid(dict(point, aim_held=bad)))
        self.assertFalse(diag_view.valid(dict(json.loads(LIVE), aim_held=[0, 0])))
        self.assertFalse(diag_view.valid(dict(point, minigame="")))
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "log"
            result = subprocess.run([*PROGRAM, "--log", log], input=START + LIVE + switch + HOTWIRE + END,
                                    capture_output=True, check=True, timeout=4)
            self.assertIn(b"Pad context: hotwire (F4)", result.stdout)
            self.assertNotIn(b"aim_held", result.stdout)
            self.assertEqual(log.read_bytes(), START + switch + END)

    def test_logging(self):
        config = event("pad_config", 2, id=1, ok=False, text="bad\x1b\nprofile")
        malformed = LIVE[:-5] + b"\n" + LIVE.replace(b'"W"', b'"' + b"x"*90000 + b'"')
        data = START + config + malformed + LIVE + END
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "log"
            result = subprocess.run([*PROGRAM, "--log", log], input=data, capture_output=True, check=True, timeout=4)
            self.assertEqual(log.read_bytes(), START + config + END)
            self.assertNotIn(b"PrivateTestKey", result.stdout + result.stderr)
            self.assertIn(b"Profile #1 rejected bad\\x1b\\nprofile", result.stdout)
            self.assertIn(b"Virtual controller removed", result.stdout)
            self.assertIn(b"limit 600s", result.stdout)

    def test_validation(self):
        for field in ("keys", "actions", "layers", "context", "left", "right", "turned", "dropped"):
            self.assertFalse(diag_view.valid(dict(json.loads(LIVE), **{field: None})))
        self.assertFalse(diag_view.valid(dict(json.loads(LIVE), turned=[1e999, 0])))
        self.assertTrue(diag_view.valid(json.loads(LIVE)))
        with self.assertRaises(ValueError):
            diag_view.command(1, "config", text="\n"*33000)

    def test_confirmation_validation(self):
        for kind in ("pad", "pad_live"):
            record = json.loads(event(kind, 1_056_000, dropped=0, **REJECTED))
            self.assertTrue(diag_view.valid(record))
            for bad in (dict(confirmed=0), dict(confirmed="false"), dict(confirmed=True),
                        dict(confirmed_time_us=None), dict(confirmed_time_us=-1),
                        dict(confirmed_time_us=True), dict(confirmed_time_us=1_056_001),
                        dict(context="unknown"), dict(keys=["W"]), dict(aim_held=[0, 0])):
                self.assertFalse(diag_view.valid(dict(record, **bad)), bad)
            for key in ("confirmed", "confirmed_time_us", "context", "r2"):
                self.assertFalse(diag_view.valid({k: v for k, v in record.items() if k != key}))
            empty = json.loads(event(kind, 100, dropped=0, confirmed=False, confirmed_time_us=None))
            self.assertTrue(diag_view.valid(empty))
            self.assertFalse(diag_view.valid(dict(empty, confirmed=True)))
            self.assertFalse(diag_view.valid(dict(empty, r2=0)))
        status = json.loads(event("pad_status", 10, sent=1, failed=1, longest_gap_us=8000, longest_call_us=10))
        self.assertTrue(diag_view.valid(dict(status, confirmed=False)))
        self.assertFalse(diag_view.valid(dict(status, confirmed=1)))
        run = diag_view.PadRun(dict(time_us=1_050_000, mode="play"))
        self.assertFalse(run.accept(record))  # Last confirmed before this session.

    def test_rejected_release_keeps_accepted_mode_and_time_in_log(self):
        initial = event("pad", 8000, confirmed=False, confirmed_time_us=None)
        select = event("pad_context", 1_056_000, context="gameplay")
        failed = event("pad", 1_056_000, **REJECTED)
        sample = event("pad_live", 1_056_000, dropped=1, **REJECTED)
        recovered = event("pad", 1_064_000, **NEUTRAL)
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "pad.jsonl"
            data = START + initial + select + sample + failed + recovered + END
            result = subprocess.run([*PROGRAM, "--log", log], input=data, capture_output=True, check=True, timeout=4)
            self.assertEqual(log.read_bytes(), data.replace(sample, b""))
            self.assertIn(b"No accepted report yet", result.stdout)
            self.assertIn(b"gameplay (F2) selected", result.stdout)
            self.assertRegex(result.stdout, rb"not confirmed.*may still hold R2.*vehicle \+1\.048s .*R2=255")
            self.assertRegex(result.stdout, rb"gameplay \+1\.064s .*R2=0")

    def test_guard_warning_even_after_neutral_or_without_a_failure_count(self):
        run = diag_view.PadRun(dict(time_us=0, mode="play"))
        for line in (event("pad", 8000, confirmed=False, confirmed_time_us=None),
                     event("pad", 1_064_000, **dict(NEUTRAL, confirmed=False)),
                     event("pad_status", 1_072_000, confirmed=False, sent=10, failed=0,
                           longest_gap_us=8000, longest_call_us=10)):
            record = json.loads(line)
            self.assertTrue(diag_view.valid(record) and run.accept(record))
            self.assertIn("may still hold R2 or other buttons", run.display(record))

    def test_unlimited_and_old_timed_logs_keep_their_own_end_rules(self):
        for seconds in (0, 180, 600):
            with self.subTest(seconds=seconds):
                start = play_start(seconds)
                end = END.replace(b'"pc"', b'"f10"')
                done = subprocess.run(PROGRAM, input=start + end, capture_output=True, timeout=4, check=True)
                self.assertIn(b"Mod stopped with F10." if not seconds else b"Pad end: f10", done.stdout)
                self.assertIn(b"No time limit" if not seconds else f"limit {seconds}s".encode(), done.stdout)
                self.assertNotIn(b"limit 0s", done.stdout)
                self.assertNotIn(diag_view.PAD_RESTART.encode(), done.stderr)
                self.assertNotIn(b"PC disconnected", done.stderr)
                lost = subprocess.run(PROGRAM, input=start, capture_output=True, timeout=4)
                self.assertEqual(diag_view.PAD_RESTART.encode() in lost.stderr, bool(seconds))
                self.assertEqual(b"PC disconnected" in lost.stderr, not seconds)
        for wrong in (-1, False, None, "0"):
            self.assertFalse(diag_view.valid(json.loads(play_start(wrong).splitlines()[0])))

    def test_pad_sees_is_only_logged_in_play_and_requires_three_flags(self):
        apps = event("pad_sees", 20, phone=True, scrolls=False, scope=False)
        scroll = event("pad_sees", 21, phone=True, scrolls=True, scope=False)
        scope = event("pad_sees", 22, phone=False, scrolls=False, scope=True)
        triggers = event("pad_sees", 23, phone=False, scrolls=False, scope=False, shop=False, triggers=True)
        gone = event("pad_sees", 24, phone=False, scrolls=False, scope=False, shop=False, triggers=False)
        record = json.loads(apps)
        self.assertTrue(diag_view.valid(record))
        for flag in ("phone", "scrolls", "scope"):
            missing = record.copy()
            del missing[flag]
            self.assertFalse(diag_view.valid(missing), flag)
            for bad in (0, 1, None, "true", []):
                self.assertFalse(diag_view.valid({**record, flag: bad}), (flag, bad))
        for mode in ("play", "keys"):
            run = diag_view.PadRun(dict(time_us=10, mode=mode, seconds=600))
            self.assertTrue(run.accept(dict(type="pad_added", time_us=11, ok=True)))
            self.assertEqual(run.accept(record), mode == "play")
            self.assertIsNone(run.display(record))
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "log"
            reports = apps + scroll + scope + triggers + gone
            result = subprocess.run([*PROGRAM, "--log", log], input=START + reports + LIVE + END,
                                    capture_output=True, check=True, timeout=4)
            self.assertEqual(log.read_bytes(), START + reports + END)
            self.assertNotIn(b"pad_sees", result.stdout + result.stderr)

    def test_pad_facts_reach_the_log(self):
        # As MoreFacts::news writes them. play-native-38 sent them, and the viewer dropped them all.
        def facts(at, **fields):
            return (json.dumps(dict(diag=1, type="pad_facts", time_us=at, **fields)) + "\n").encode()
        none = facts(20, kind=None, listens=[], known=0)
        some = facts(21, kind=8, listens=["JUMP", "PARACHUTE_TURN_LR"], known=24)
        for good in (none, some):
            self.assertTrue(diag_view.valid(json.loads(good)))
        for bad in (dict(kind="8"), dict(kind=-1), dict(listens="JUMP"), dict(listens=[1]), dict(known=None)):
            self.assertFalse(diag_view.valid({**json.loads(some), **bad}), bad)
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "log"
            result = subprocess.run([*PROGRAM, "--log", log], input=START + none + some + END, capture_output=True, check=True, timeout=4)
            self.assertEqual(log.read_bytes(), START + none + some + END)
            self.assertNotIn(b"pad_facts", result.stdout + result.stderr)

    def test_the_viewer_knows_every_line_of_the_mod(self):
        viewer = (ROOT / "tools/diag_view.py").read_text()
        source = "".join(p.read_text() for p in (ROOT / "apps/console").glob("pad_*.cpp"))
        sent = set(re.findall(r'\bline\("(pad_[a-z_]+)"', source))
        self.assertIn("pad_facts", sent)
        for kind in sorted(sent):
            self.assertRegex(viewer, rf'kind (?:== |in \([^)]*)"{kind}"', kind)

    def test_menu_click_is_read_and_shown_only_in_play(self):
        click = dict(diag=1, type="pad_click", time_us=20, id=1, x=300, y=400, result="done", presses=3, ms=412)
        self.assertTrue(diag_view.valid(click))
        for change in (dict(result="else"), dict(result=[]), dict(x=-1), dict(presses=None), dict(ms="1")):
            self.assertFalse(diag_view.valid({**click, **change}), change)
        for mode in ("play", "keys"):
            run = diag_view.PadRun(dict(time_us=10, mode=mode, seconds=600))
            self.assertTrue(run.accept(dict(type="pad_added", time_us=11, ok=True)))
            self.assertEqual(run.accept(click), mode == "play")
        self.assertEqual(run.display(click), "Menu click | done | 3 rows, 412 ms")
        source = (Path(diag_view.__file__).parents[1] / "apps/console/pad_test.cpp").read_text()
        ends = {w for line in source.splitlines() if "end_click(" in line for w in re.findall(r'"([a-z_]+)"', line)} - {"pad_click"}
        self.assertEqual(ends, set(diag_view.CLICKS))

    def test_old_log_accepts_earlier_closing_times_without_rewinding_other_reports(self):
        # Older Play logs stamp the final camera record later than the records that follow it.
        for hook in ("removed", "not_removed", "installed"):
            with self.subTest(hook=hook):
                run = diag_view.PadRun(dict(time_us=10, mode="play", seconds=600))
                self.assertTrue(run.accept(dict(type="pad_added", time_us=11, ok=True)))
                self.assertFalse(run.accept(dict(type="pad_removed", time_us=10, ok=True)))
                self.assertTrue(run.accept(dict(type="pad_camera", time_us=30, hook=hook)))
                self.assertFalse(run.accept(dict(type="pad_saved", time_us=9, ok=True)))
                closing = hook != "installed"
                self.assertEqual(run.accept(dict(type="pad_saved", time_us=20, ok=True)), closing)
                self.assertFalse(run.accept(dict(type="pad_context", time_us=17, context="menu")))
                self.assertEqual(run.accept(dict(type="pad_removed", time_us=20, ok=True)), closing)
                self.assertEqual(run.accept(dict(type="pad_end", time_us=20, reason="f10")), closing)
                self.assertEqual(run.ended, closing)

    @unittest.skipUnless(SIMULATOR.exists(), "build kbm_pad_simulated")
    def test_unlimited_auto_simulator_keeps_running_after_the_viewer_leaves(self):
        with subprocess.Popen([SIMULATOR, "auto", "0"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as sim:
            try:
                self.assertTrue(select.select([sim.stdout], [], [], 4)[0])
                hello = json.loads(sim.stdout.readline())
                self.assertEqual((hello["type"], hello["seconds"]), ("pad_hello", 0))
                sim.stdin.close()
                sim.stdout.close()
                # Returning the simulated devices itself takes three seconds.
                with self.assertRaises(subprocess.TimeoutExpired):
                    sim.wait(timeout=3.5)
                sim.terminate()
                self.assertEqual(sim.wait(timeout=5), 0)
            finally:
                if sim.poll() is None:
                    sim.kill()

    def test_stop_and_late_join(self):
        with tempfile.TemporaryDirectory() as tmp, viewer(tmp) as (proc, link, peer):
            self.assertEqual(request(link)[0], 409)
            peer.sendall(START + LIVE)
            self.assertEqual(request(link, "GET", "/play.html")[0], 200)
            self.assertEqual(request(link, "GET")[0], 405)
            self.assertEqual(request(link, **{"X-KBM-Token": "bad"})[0], 403)
            self.assertEqual(request(link, Origin="null")[0], 403)
            self.assertEqual(request(link)[0], 202)
            with peer.makefile("rb") as reader:
                self.assertEqual(json.loads(reader.readline()), {"play": 1, "id": 1, "op": "stop"})
            self.assertEqual(request(link)[0], 409)
            peer.sendall(END)
            peer.shutdown(socket.SHUT_WR)
            self.assertIn(b"Input is visible", proc.stderr.readline())
            self.assertIn(b"Input ended", proc.stderr.readline())
            status, records = request(link, "GET", "/api/stream")
            self.assertEqual(status, 200)
            self.assertNotIn(b"PrivateTestKey", records)
            self.assertIn(b"pad_removed", records)
            self.assertIn(b"pad_hello", records)

    def test_sensitivity_is_sent_kept_and_sent_again(self):
        with tempfile.TemporaryDirectory() as tmp:
            kept = Path(tmp) / "kbm-workbench/play-sensitivity.json"
            with viewer(tmp) as (proc, link, peer), peer.makefile("rb") as reader:
                self.assertEqual(request(link, path="/api/sensitivity/2/0.5")[0], 409)  # not playing
                peer.sendall(START)
                while request(link, path="/api/sensitivity/2/0.5")[0] == 409:
                    time.sleep(.02)
                self.assertEqual(json.loads(reader.readline()),
                                 dict(play=1, id=1, op="sensitivity", normal=2.0, aim=.5))
                peer.sendall(event("pad_config", 2, id=1, ok=True, text="sensitivity"))
                for path in ("0/1", "1/0.01", "9/1", "1", "1/1/1", "nan/1", "1e0/1", "-1/1", "1/1?x"):
                    self.assertEqual(request(link, path="/api/sensitivity/" + path)[0], 400, path)
                self.assertEqual(request(link, "GET", "/api/sensitivity/1/1")[0], 405)
                self.assertEqual(request(link, path="/api/sensitivity/1/1", **{"X-KBM-Token": "bad"})[0], 403)
                self.assertEqual(json.loads(kept.read_text()), dict(normal=2, aim=.5))
                peer.sendall(END)
            with viewer(tmp) as (proc, link, peer), peer.makefile("rb") as reader:
                peer.sendall(START)  # the next session begins with the kept values
                self.assertEqual(json.loads(reader.readline()),
                                 dict(play=1, id=1, op="sensitivity", normal=2, aim=.5))
                peer.sendall(END)
            for broken in ("[]", '{"normal":0,"aim":1}', '{"normal":true,"aim":1}', "x"):
                kept.write_text(broken)
                with viewer(tmp) as (proc, link, peer), peer.makefile("rb") as reader:
                    peer.sendall(START)
                    self.assertEqual(request(link)[0] if self.playing(link) else None, 202)
                    self.assertEqual(json.loads(reader.readline())["op"], "stop")
                    peer.sendall(END)

    def test_plain_vehicle_profile_stays_plain_until_a_new_edit_is_accepted(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, XDG_CONFIG_HOME=tmp):
            folder = Path(tmp) / "kbm-workbench"
            folder.mkdir()
            path = folder / "play-keys.json"
            old = {"vehicle": {"fire": ["F8"]}}
            path.write_text(json.dumps(old))
            profile = diag_view.PageSettings()
            profile.begin("none")
            self.assertEqual(profile.change(), ("keys", {"text": "version = 2\n[bindings.vehicle]\nfire = F8\n"}))
            profile.answered(True)
            self.assertEqual(json.loads(path.read_text()), old)
            fresh = {"vehicle": {"fire": ["F8"]}, "plane": {"fire": ["F9"]}}
            wire = "version = 2\n[keyboard]\neach_vehicle = true\n[bindings.vehicle]\nfire = F8\n[bindings.plane]\nfire = F9\n"
            for accepted in (False, True):
                profile.set_keys(fresh)
                self.assertEqual(profile.change(), ("keys", {"text": wire}))
                profile.answered(accepted)
                self.assertEqual(json.loads(path.read_text()), {"each_vehicle": True, "keys": fresh} if accepted else old)
            self.assertEqual(diag_view.PageSettings().change(), ("keys", {"text": wire}))

    def test_an_edit_queued_while_importing_cannot_relabel_the_previous_profile(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, XDG_CONFIG_HOME=tmp):
            folder = Path(tmp) / "kbm-workbench"
            folder.mkdir()
            path = folder / "play-keys.json"
            old = {"vehicle": {"fire": ["F8"]}}
            path.write_text(json.dumps(old))
            profile = diag_view.PageSettings()
            self.assertNotIn("each_vehicle", profile.change()[1]["text"])
            profile.set_keys({"plane": {"fire": ["F9"]}})
            profile.answered(True)
            self.assertIn("each_vehicle = true", profile.change()[1]["text"])
            profile.answered(False)
            self.assertEqual(json.loads(path.read_text()), old)

    def test_keys_are_sent_and_kept_once_taken(self):
        def post(link, own, **extra):
            return request(link, path="/api/keys", body=own if isinstance(own, str) else json.dumps(own), **extra)[0]
        with tempfile.TemporaryDirectory() as tmp:
            kept = Path(tmp) / "kbm-workbench/play-keys.json"
            own = {"gameplay": {"jump": ["B", "LShift+G:hold"], "phone": []}}
            text = "version = 2\n[keyboard]\neach_vehicle = true\n[bindings.gameplay]\njump = B, LShift+G:hold\nphone = none\n"
            with viewer(tmp) as (proc, link, peer), peer.makefile("rb") as reader:
                self.assertEqual(post(link, own), 409)  # not playing
                peer.sendall(START)
                self.assertTrue(self.playing(link))
                bad = ("", "[]", "x", {"gameplay": []}, {"gameplay": {"jump": "B"}}, {"gameplay": {"jump": ["B\n[mouse]"]}},
                       {"game]play": {}}, {"gameplay": {"jump = B\nfire": []}}, {"gameplay": {"jump": [1]}}, {"gameplay": {"jump": ["B"] * 9}})
                for wrong in bad:
                    self.assertEqual(post(link, wrong), 400, wrong)
                self.assertEqual(post(link, "x" * 40000), 413)
                self.assertEqual(post(link, own, **{"X-KBM-Token": "bad"}), 403)
                self.assertEqual(post(link, own, Origin="http://example.com"), 403)
                self.assertEqual(request(link, "GET", "/api/keys")[0], 405)
                self.assertEqual(post(link, own), 202)
                self.assertEqual(json.loads(reader.readline()), dict(play=1, id=1, op="keys", text=text))
                self.assertFalse(kept.exists())
                peer.sendall(event("pad_config", 2, id=1, ok=True, text="keys"))
                self.assertEqual(post(link, {"gameplay": {"pause": []}}), 202)
                self.assertEqual(json.loads(reader.readline())["id"], 2)
                self.assertEqual(json.loads(kept.read_text()), {"each_vehicle": True, "keys": own})
                peer.sendall(event("pad_config", 3, id=2, ok=False, text="pause needs a key") + END)
            self.assertEqual(json.loads(kept.read_text()), {"each_vehicle": True, "keys": own})  # what was refused is not kept
            with viewer(tmp) as (proc, link, peer), peer.makefile("rb") as reader:
                peer.sendall(START)
                self.assertEqual(json.loads(reader.readline()), dict(play=1, id=1, op="keys", text=text))
                peer.sendall(END)

    def test_settings_console_skips_pc_files_but_accepts_later_edits(self):
        with tempfile.TemporaryDirectory() as tmp:
            pc_settings(tmp)
            with viewer(tmp) as (_, link, peer), peer.makefile("rb") as reader:
                peer.sendall(play_start(settings="console"))
                self.assertTrue(self.playing(link))
                self.assertFalse(select.select([peer], [], [], .25)[0])
                self.assertEqual(request(link, path="/api/sensitivity/2/0.5")[0], 202)
                self.assertEqual(json.loads(reader.readline()), dict(play=1, id=1, op="sensitivity", normal=2, aim=.5))
                peer.sendall(event("pad_config", 2, id=1, ok=True, text="sensitivity"))
                own = {"gameplay": {"jump": ["F8"]}}
                self.assertEqual(request(link, path="/api/keys", body=json.dumps(own))[0], 202)
                self.assertEqual(json.loads(reader.readline()),
                                 dict(play=1, id=2, op="keys", text="version = 2\n[keyboard]\neach_vehicle = true\n[bindings.gameplay]\njump = F8\n"))
                peer.sendall(event("pad_config", 3, id=2, ok=True, text="keys") + END)

    def test_settings_first_import_and_sensitivity_fallback(self):
        text = "version = 2\n[bindings.gameplay]\njump = F7\n"
        for source in ("none", "invalid"):
            for ok in (True, False):
                with self.subTest(source=source, ok=ok), tempfile.TemporaryDirectory() as tmp:
                    pc_settings(tmp)
                    with viewer(tmp) as (_, link, peer), peer.makefile("rb") as reader:
                        peer.sendall(play_start(settings=source))
                        self.assertEqual(json.loads(reader.readline()),
                                         dict(play=1, id=1, op="keys", text=text, normal=3, aim=1))
                        peer.sendall(event("pad_config", 2, id=1, ok=ok, text="keys" if ok else "bad binding"))
                        if not ok:
                            self.assertEqual(json.loads(reader.readline()),
                                             dict(play=1, id=2, op="sensitivity", normal=3, aim=1))
                            peer.sendall(event("pad_config", 3, id=2, ok=True, text="sensitivity"))
                        # The next edit must be fresh. No second half or extra retry.
                        self.assertEqual(request(link, path="/api/keys", body="{}")[0], 202)
                        self.assertEqual(json.loads(reader.readline()),
                                         dict(play=1, id=2 if ok else 3, op="keys", text="version = 2\n[keyboard]\neach_vehicle = true\n"))
                        peer.sendall(END)

    def test_settings_older_program_gets_separate_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            pc_settings(tmp)
            with viewer(tmp) as (_, _, peer), peer.makefile("rb") as reader:
                peer.sendall(START)
                self.assertEqual(json.loads(reader.readline()), dict(play=1, id=1, op="sensitivity", normal=3, aim=1))
                peer.sendall(event("pad_config", 2, id=1, ok=True, text="sensitivity"))
                self.assertEqual(json.loads(reader.readline()),
                                 dict(play=1, id=2, op="keys", text="version = 2\n[bindings.gameplay]\njump = F7\n"))
                peer.sendall(END)

    def test_settings_save_results_in_terminal_and_page_stream(self):
        for bad in (None, [], {}, "unknown", True):
            self.assertFalse(diag_view.valid(json.loads(play_start(settings=bad).splitlines()[0])))
        for bad in (dict(ok=1, text=""), dict(ok=True), dict(ok=False, text=[])):
            self.assertFalse(diag_view.valid(json.loads(event("pad_saved", 2, **bad))))
        feed = diag_view.Feed()
        client = diag_view.Client(None, None, None)
        feed.clients.add(client)
        saved = event("pad_saved", 2, ok=True, text="")
        failure = event("pad_saved", 3, ok=False, text="disk full")
        recovered = event("pad_saved", 4, ok=True, text="")
        data = play_start(settings="console") + saved * 2 + failure + recovered + END
        with redirect_stdout(io.StringIO()) as out:
            self.assertFalse(diag_view.consume(io.BytesIO(data), None, feed))
        self.assertIn("Loaded from PS5", out.getvalue())
        self.assertEqual(out.getvalue().count("saved on PS5"), 2)
        self.assertIn("Couldn't save on PS5: disk full", out.getvalue())
        self.assertIn(saved * 2 + failure + recovered, client.pending)
        self.assertIn(recovered, feed.replay())
        self.assertNotIn(failure, feed.replay())

    @unittest.skipUnless(SIMULATOR.exists(), "build kbm_pad_simulated")
    def test_settings_survive_restarts_with_same_and_different_pc_files(self):
        own = {"gameplay": {"jump": ["F8"]}}
        with tempfile.TemporaryDirectory() as tmp:
            console = Path(tmp) / "console"
            pc = Path(tmp) / "kbm-workbench"
            for run in ("change", "same", "different"):
                if run == "different":
                    pc_settings(tmp)
                with self.subTest(run=run), viewer(tmp) as (_, link, peer), stream(link) as reply:
                    events = []

                    def until(kind):
                        deadline = time.monotonic() + 6
                        for line in reply:
                            if time.monotonic() > deadline:
                                break
                            if line.strip():
                                e = json.loads(line)
                                events.append(e.get("type"))
                                if e.get("type") == kind:
                                    return e
                        self.fail(f"Missing {kind} in {events}")

                    with subprocess.Popen([SIMULATOR, "play", "6", console], stdin=peer, stdout=peer) as sim:
                        self.assertEqual(until("pad_hello")["settings"], "none" if run == "change" else "console")
                        sensitivity = until("pad_sensitivity")
                        keys = until("pad_keys")
                        if run == "change":
                            self.assertEqual(keys["own"], {})
                            self.assertEqual(request(link, path="/api/sensitivity/2/0.5")[0], 202)
                            self.assertTrue(until("pad_config")["ok"])
                            sensitivity = until("pad_sensitivity")
                            self.assertEqual(request(link, path="/api/keys", body=json.dumps(own))[0], 202)
                            self.assertTrue(until("pad_config")["ok"])
                            keys = until("pad_keys")
                        self.assertEqual((sensitivity["normal"], sensitivity["aim"]), (2, .5))
                        self.assertEqual(keys["own"], own)
                        self.assertEqual(request(link)[0], 202)
                        self.assertEqual(sim.wait(timeout=7), 0)
                    peer.shutdown(socket.SHUT_WR)
                    if run == "change":
                        self.assertTrue(until("pad_saved")["ok"])
                        self.assertEqual(json.loads((pc / "play-keys.json").read_text()), {"each_vehicle": True, "keys": own})
                        self.assertEqual(json.loads((pc / "play-sensitivity.json").read_text()), dict(normal=2, aim=.5))
                    self.assertTrue(until("pad_removed")["ok"])
                    self.assertEqual(until("pad_end")["reason"], "pc")
                    if run != "change":
                        self.assertNotIn("pad_config", events)
                        self.assertNotIn("pad_saved", events)

    @unittest.skipUnless(PROBE.exists(), "build kbm_probe to compare the buttons")
    def test_the_page_knows_the_current_buttons(self):
        page = (ROOT / "ui/web/pad-buttons.js").read_text()
        now = subprocess.run([PROBE, "--pad-layout"], capture_output=True, check=True, text=True).stdout
        self.assertEqual(json.loads(page[page.index("["):page.rindex(";")]), json.loads(now))

    @staticmethod
    def playing(link):
        until = time.monotonic() + 3
        while time.monotonic() < until:
            if b"pad_added" in stream_start(link):
                return True
            time.sleep(.02)
        return False

    @unittest.skipUnless(PROBE.exists(), "build kbm_probe for profile checks")
    def test_profile_saves_and_timeout(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "profile.cfg"
            old = (ROOT / "fixtures/version1-standard.cfg").read_bytes()
            path.write_bytes(old)
            elf = Path(tmp) / "kbm_play.elf"
            elf.write_bytes(b"synthetic upload")
            with viewer(tmp, "--profile", path, "--probe", PROBE, "--send", elf) as (proc, link, peer):
                with peer.makefile("rb") as reader:
                    self.assertEqual(reader.read(elf.stat().st_size), elf.read_bytes())
                    peer.sendall(START)
                    first = json.loads(reader.readline())
                    self.assertEqual(first, dict(play=1, id=1, op="config", text=old.decode()))
                    self.assertEqual(path.read_bytes(), old)
                    peer.sendall(event("pad_config", 2, id=1, ok=True, text=""))
                    self.assertIn(b"Input is visible", proc.stderr.readline())
                    self.assertIn(b"Waiting for profile #1", proc.stderr.readline())
                    for bad in (b"version = 2\n[mouse]\nsensitivity = 0\n", b"\xff", b"x"*65537):
                        path.write_bytes(bad)
                        self.assertIn(b"Profile not sent", proc.stderr.readline())
                    save = path.with_suffix(".tmp")
                    new = b"version = 2\r\n[mouse]\r\nsensitivity = 2\r\n"
                    save.write_bytes(new)
                    save.replace(path)
                    self.assertEqual(json.loads(reader.readline()), dict(play=1, id=2, op="config", text=new.decode()))
                    self.assertIn(b"Waiting for profile #2", proc.stderr.readline())
                    peer.sendall(event("pad_config", 3, id=1, ok=True, text=""))
                    self.assertIn(b"cannot be changed live", proc.stderr.readline())
                    self.assertEqual(request(link)[0], 202)
                    self.assertEqual(json.loads(reader.readline())["op"], "stop")
                    peer.sendall(END)
                    self.assertEqual(path.read_bytes(), new)

    @unittest.skipUnless(PROBE.exists() and SIMULATOR.exists(), "build kbm_probe and kbm_pad_simulated")
    def test_simulator(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "run.jsonl"
            path = ROOT / "fixtures/default.cfg"
            with viewer(tmp, "--profile", path, "--probe", PROBE, "--log", log) as (proc, link, peer):
                with subprocess.Popen([SIMULATOR, "play", "8"], stdin=peer, stdout=peer) as sim:
                    self.assertIn(b"Input is visible", proc.stderr.readline())
                    self.assertIn(b"Waiting for profile", proc.stderr.readline())
                    for _ in range(50):
                        if b"Profile #1 applied" in proc.stdout.readline():
                            break
                    else:
                        self.fail("No answer from simulator")
                    self.assertEqual(request(link)[0], 202)
                    self.assertEqual(sim.wait(timeout=7), 0)
                peer.shutdown(socket.SHUT_WR)
                self.assertIn(b"Input ended", proc.stderr.readline())
                lines = [json.loads(line) for line in log.read_bytes().splitlines()]
                self.assertEqual(lines[-1]["reason"], "pc")
                self.assertNotIn("pad_live", [e["type"] for e in lines])


if __name__ == "__main__":
    unittest.main()

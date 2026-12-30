#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Standalone viewer checks. All network peers are local and all input is synthetic."""
import http.client
import io
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
from contextlib import contextmanager, ExitStack, redirect_stderr, redirect_stdout
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = [sys.executable, "-B", str(ROOT / "tools/diag_view.py")]
SAMPLES = ROOT / "tests/stress/diagnostic"
sys.path.insert(0, str(ROOT / "tools"))
import diag_view  # noqa: E402


def event(kind, t, **values):
    return (json.dumps(dict(diag=1, type=kind, time_us=t, **values)) + "\n").encode()


def device(n, t):
    iface = dict(number=0, endpoint=129, max_packet=64, interval=1, longest_report=8,
                 keyboard=True, mouse=True, boot=True, described=True, system_driver=True)
    return event("device", t, id=n, path="synthetic <device>", vendor=65534, product=12,
                 usable=True, interfaces=[iface])


HELLO = event("hello", 0, mode="watch", version="v1", system="Simulated desktop", seconds=120)
START = HELLO + device(1, 1) + event("taken", 2, id=1, ok=True, system_driver=False, refused=1)
INPUT = event("input", 3, id=1, keys=["W", "Mouse4"], motion=[-120, 25], wheel=-2, reports=301, lost=1)
STATUS = event("status", 4, id=1, rate_hz=750, reports=750, lost=1, longest_gap_us=5120,
               stalled=0, failed=0, not_understood=1, system_driver=False)
ERROR = event("error", 5, where="test", errno=5, text="<script>oops()</script>\x1b[31mred\nline 2\u202e")
GONE = event("gone", 6, id=1)
END = event("end", 12, reason="signal")
BAD = (b"\x1b]bad\x07\nnot json\nnull\n[]\n" + b"x"*80000 + b"\n" +
       event("future", 400) + event("input", 99, id=1, keys="bad") + b"\xff\n")
SAMPLE = START + BAD + INPUT + STATUS + ERROR + GONE + INPUT.replace(b'"time_us": 3', b'"time_us": 9') + END
DRIVER_SAMPLE = START + INPUT + STATUS + event("returned", 5, id=1, ok=True, system_driver=True) + END


def with_unknown_drivers(stream, *kinds):
    records = [json.loads(line) for line in stream.splitlines()]
    for record in records:
        if record["type"] in kinds:
            target = record["interfaces"][0] if record["type"] == "device" else record
            target["system_driver"] = None
    return b"".join((json.dumps(record) + "\n").encode() for record in records)


@contextmanager
def viewer(directory):
    env = dict(os.environ, XDG_RUNTIME_DIR=str(directory))
    with subprocess.Popen([*PROGRAM, "--web"], env=env, stdin=subprocess.PIPE, stderr=subprocess.PIPE,
                          stdout=subprocess.DEVNULL) as process:
        try:
            link = process.stderr.readline().decode().strip()
            if not link.startswith("http://127.0.0.1:"):
                raise RuntimeError(link)
            yield process, link
        finally:
            process.terminate()
            process.wait(timeout=5)


def pad_hello(mode="steps", t=0):
    return event("pad_hello", t, mode=mode, user=1, version="v1", system="Simulated desktop")


class PadViewer(unittest.TestCase):
    def run_viewer(self, data, code=0, *flags):
        run = subprocess.run([*PROGRAM, *flags], input=data, capture_output=True, timeout=10)
        self.assertEqual(run.returncode, code, run.stderr)
        self.assertTrue(all(b == 10 or 32 <= b < 127 for b in run.stdout))
        return run.stdout, run.stderr

    def test_steps_timing_status_filter_and_exact_log(self):
        start = 8765432
        data = pad_hello(t=start) + event("pad_added", start, ok=True)
        data += event("pad_step", start, number=0, text="neutral")
        for n in range(1, 21):
            t = start + n * 1000000
            data += event("pad_status", t, sent=n * 125, failed=int(n >= 3) + int(n >= 11),
                          longest_call_us=123, longest_gap_us=50001 if n == 7 else 50000)
            if n == 5:
                data += event("pad_step", t + 200000, number=2, text="move right\x1b[31m\nline")
        data += event("pad_removed", t, ok=True) + event("pad_end", t, reason="done")
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "pad.jsonl"
            out, err = self.run_viewer(data, 0, "--log", log)
            self.assertEqual(log.read_bytes(), data)
            self.assertEqual(log.stat().st_mode & 0o777, 0o600)
        self.assertIn(b"steps | Simulated desktop | v1 | user=1", out)
        self.assertIn(b"Virtual controller added", out)
        self.assertIn(b">>> STEP 0  +0.000s", out)
        self.assertIn(b">>> STEP 2  +5.200s | move right", out)
        self.assertEqual([line.split()[1] for line in out.splitlines() if line.startswith(b"Pad sent=")],
                         [f"sent={125*n}".encode() for n in (3, 7, 10, 11, 20)])
        self.assertIn(b"gap=50001us call=123us", out)
        self.assertIn(b"Virtual controller removed\nPad end: done", out)
        self.assertNotIn(b"without", err)

    def test_keys_and_usb_have_separate_end_records(self):
        data = (pad_hello("keys") + event("pad_added", 0, ok=True) +
                event("pad_context", 0, context="menu") + START + STATUS +
                event("pad_context", 4, context="gameplay") +
                event("pad", 5, buttons=["R1", "Cross"], left=[128, 0], right=[255, 128], l2=42, r2=255) +
                event("pad_context", 6, context="vehicle") + event("pad_removed", 7, ok=True) +
                event("returned", 8, id=1, ok=True, system_driver=True))
        # The pad timestamp precedes the USB driver check, even though its
        # end record is sent last.
        end = event("pad_end", 7, reason="usb_ended")
        out, err = self.run_viewer(data + END + end)
        for fragment in (b"menu (F1)", b"gameplay (F2)", b"vehicle (F3)", b"#1 taken", b"750 Hz",
                         b"Pad buttons=[R1 Cross] left=[128, 0] right=[255, 128] L2=42 R2=255",
                         b"restart_accepted=True", b"End: signal\nPad end: usb_ended"):
            self.assertIn(fragment, out)
        self.assertNotIn(b"restart the console", err)
        _, err = self.run_viewer(data + END, 1)
        self.assertIn(b"without pad_end", err)
        self.assertNotIn(b"restart the console", err)
        _, err = self.run_viewer(data + end, 1)
        self.assertIn(b"USB watch ended without an end", err)
        _, err = self.run_viewer(data + end + END, 1)
        self.assertIn(b"USB watch ended without an end", err)

    def test_missing_failed_or_invalid_removal(self):
        start = pad_hello() + event("pad_added", 1, ok=True)
        end = event("pad_end", 5, reason="signal")
        for tail in (b"", end, event("pad_removed", 2, ok=1) + end,
                     event("pad_removed", 0, ok=True) + end, end + event("pad_removed", 6, ok=True)):
            _, err = self.run_viewer(start + tail, 1)
            self.assertIn(diag_view.PAD_RESTART.encode(), err)
        out, err = self.run_viewer(start + event("pad_removed", 2, ok=False, text="failure") + end, 1)
        self.assertIn(b"RESTART THE CONSOLE", out)
        self.assertIn(diag_view.PAD_RESTART.encode(), err)
        clean = start + event("pad_removed", 2, ok=True) + end
        _, err = self.run_viewer(start + end + clean, 1)
        self.assertIn(diag_view.PAD_RESTART.encode(), err)

    def test_early_error_and_refused_add(self):
        out, err = self.run_viewer(event("error", 0, where="profile", errno=22, text="invalid"), 1)
        self.assertIn(b"Error profile (22): invalid", out)
        self.assertNotIn(b"restart the console", err)
        data = (pad_hello() + event("pad_added", 0, ok=False, errno=5, text="refused") +
                event("pad_removed", 0, ok=True) + event("pad_end", 0, reason="not_added"))
        out, _ = self.run_viewer(data)
        self.assertIn(b"Could not add virtual controller (5): refused", out)
        self.assertIn(b"Pad end: not_added", out)

    def test_disconnect_and_interruption_warn_immediately(self):
        class Interrupted(io.BytesIO):
            def readline(self, limit):
                line = super().readline(limit)
                if not line:
                    raise self.error
                return line

        data = pad_hello() + event("pad_added", 1, ok=True)
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()) as err:
            peer = Interrupted(data)
            peer.error = ConnectionResetError()
            self.assertIn(diag_view.PAD_RESTART, diag_view.consume(peer, None, None))
            peer.seek(0)
            peer.error = KeyboardInterrupt()
            with self.assertRaises(KeyboardInterrupt):
                diag_view.consume(peer, None, None)
            self.assertIn(diag_view.PAD_RESTART, err.getvalue())

    def test_invalid_pad_records_do_not_advance_the_clock(self):
        bad = (event("pad", 40, buttons=[], left=[0, 256], right=[128, 0], l2=0, r2=0) +
               event("pad", 40, buttons=["R1"], left=[0, 0], right=[0, 0], l2=True, r2=0) +
               event("pad_status", 40, sent=1, failed=-1, longest_gap_us=9, longest_call_us=1) +
               event("pad_context", 40, context=[]) + event("pad_step", 40, number="0", text="bad"))
        data = pad_hello("keys") + event("pad_added", 0, ok=True) + START + bad
        data += event("pad", 4, buttons=["X\x1b[31m"], left=[0, 0], right=[128, 128], l2=0, r2=255)
        out, _ = self.run_viewer(data + event("pad_removed", 7, ok=True) + END + event("pad_end", 12, reason="done"))
        self.assertEqual(out.count(b"Pad buttons="), 1)
        self.assertIn(b"X\\x1b[31m", out)


class Diagnostic(unittest.TestCase):
    def test_terminal_and_raw_log(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "raw"
            result = subprocess.run([*PROGRAM, "--log", log], input=SAMPLE, capture_output=True, check=True)
            self.assertEqual(log.read_bytes(), SAMPLE)
            self.assertEqual(log.stat().st_mode & 0o777, 0o600)
            self.assertNotEqual(subprocess.run([*PROGRAM, "--log", log], input=b"", capture_output=True).returncode, 0)
            self.assertEqual(log.read_bytes(), SAMPLE)
        out = result.stdout
        self.assertTrue(all(b == 10 or 32 <= b < 127 for b in out))
        self.assertIn(b"fffe:000c", out)
        self.assertIn(b"report=8B", out)
        self.assertIn(b"refused=1", out)
        self.assertEqual(out.count(b"keys=[W] buttons=[Mouse4] x=-120 y=25 wheel=-2"), 1)
        self.assertIn(b"750 Hz", out)
        self.assertIn(b"lost=1", out)
        self.assertIn(b"Unplugged", out)
        self.assertIn(b"End: signal", out)

    def test_unknown_driver(self):
        for kind, prefix in (("device", "IF 0"), ("taken", "#1 taken"), ("status", "#1 750 Hz"),
                             ("returned", "#1 restart_accepted=True")):
            with self.subTest(kind=kind):
                data = with_unknown_drivers(DRIVER_SAMPLE, kind)
                result = subprocess.run(PROGRAM, input=data, capture_output=True, check=True)
                lines = result.stdout.decode().splitlines()
                self.assertTrue(any(prefix in line and "driver=unknown" in line for line in lines), lines)
                self.assertIn(b"keys=[W] buttons=[Mouse4]", result.stdout)
                self.assertIn(b"750 Hz", result.stdout)

    def test_send_and_read_same_loopback_socket(self):
        payload = b"synthetic file only\x00\xff" * 8000
        received = bytearray()
        with tempfile.TemporaryDirectory() as tmp, socket.socket() as listener:
            path = Path(tmp) / "test.elf"
            path.write_bytes(payload)
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            listener.settimeout(4)

            def peer():
                with listener.accept()[0] as client:
                    client.settimeout(4)
                    while chunk := client.recv(4096):
                        received.extend(chunk)
                    client.sendall(START + INPUT + END)

            thread = threading.Thread(target=peer)
            thread.start()
            result = subprocess.run([*PROGRAM, "--connect", f"127.0.0.1:{listener.getsockname()[1]}",
                                     "--send", path], capture_output=True, check=True, timeout=8)
            thread.join(5)
            self.assertFalse(thread.is_alive())
            self.assertEqual(received, payload)
            self.assertIn(b"keys=[W]", result.stdout)

    def test_no_output_and_truncated_stream(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            listener.settimeout(4)
            with subprocess.Popen([*PROGRAM, "--connect", f"127.0.0.1:{listener.getsockname()[1]}"],
                                  stderr=subprocess.PIPE, stdout=subprocess.PIPE) as process:
                listener.accept()[0].close()
                out, err = process.communicate(timeout=5)
                self.assertEqual(process.returncode, 1)
                self.assertEqual(out, b"")
                self.assertIn(b"without a single line", err)
                self.assertIn(b"No hello", err)
        for data, message in [(b"noise\\n", b"without a diagnostic v1 hello"),
                              (START + INPUT, b"without an end record")]:
            result = subprocess.run(PROGRAM, input=data, capture_output=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn(message, result.stderr)

    def test_busy_port_does_not_stop_input(self):
        with socket.socket() as busy:
            busy.bind(("127.0.0.1", 0))
            busy.listen(1)
            result = subprocess.run([*PROGRAM, "--web", "--port", str(busy.getsockname()[1])],
                                    input=START + END, timeout=5, capture_output=True, check=True)
            self.assertIn(b"Web view unavailable", result.stderr)
            self.assertIn(b"End: signal", result.stdout)

    def test_slow_page_isolated_and_snapshot_resets(self):
        feed = diag_view.Feed()
        slow = diag_view.Client(None, None, None)
        fast = diag_view.Client(None, None, None)
        feed.clients.update((slow, fast))
        for line in START.splitlines(keepends=True):
            feed.put(json.loads(line), line)
        slow.pending = bytearray(diag_view.MAX_QUEUE)
        fast.pending.clear()
        feed.put(json.loads(INPUT), INPUT)
        self.assertIsNone(slow.pending)
        self.assertEqual(fast.pending, INPUT)
        self.assertEqual(b"".join(feed.snapshot.values()), START + INPUT)
        feed.put(json.loads(HELLO), HELLO)
        self.assertEqual(b"".join(feed.snapshot.values()), HELLO)

    def test_restricted_http_and_late_join(self):
        with tempfile.TemporaryDirectory() as tmp, viewer(tmp) as (proc, link), ExitStack() as stack:
            url = urlsplit(link)
            token = url.fragment.split("=")[1]
            self.assertGreaterEqual(len(token), 32)
            self.assertEqual((Path(tmp) / "kbm-workbench/diag-token").stat().st_mode & 0o777, 0o600)

            def get(path="/api/stream", key=token, **extra):
                conn = http.client.HTTPConnection(url.hostname, url.port, timeout=4)
                stack.callback(conn.close)
                if key:
                    extra["X-KBM-Token"] = key
                conn.request("GET", path, headers=extra)
                response = stack.enter_context(conn.getresponse())
                self.assertIsNone(response.getheader("Access-Control-Allow-Origin"))
                return response

            for opts in (dict(key=None), dict(key="bad"), dict(Host="example.org"),
                         dict(Origin="null"), dict(Origin="http://example.org")):
                self.assertEqual(get(**opts).status, 403)
            self.assertEqual(get("/", Host="example.org").status, 403)
            self.assertEqual(get("/../tools/diag_view.py").status, 404)
            self.assertEqual(get("/%2e%2e/README.md").status, 404)
            page = get("/")
            self.assertEqual(page.status, 200)
            self.assertEqual(page.getheader("Cache-Control"), "no-store")
            self.assertEqual(page.getheader("X-Frame-Options"), "DENY")
            self.assertNotIn(token.encode(), page.read())
            self.assertEqual(get(**{"Content-Length": "999999"}).status, 413)
            self.assertEqual(get(**{"X-Oversized": "a" * 8300}).status, 431)
            first = get(Origin="http://" + url.netloc)
            proc.stdin.write(START + INPUT + STATUS)
            proc.stdin.flush()
            self.assertEqual([json.loads(first.readline())["type"] for _ in range(5)],
                             ["hello", "device", "taken", "input", "status"])
            pages = [get() for _ in range(3)]
            self.assertEqual(get().status, 503)
            for page in pages:
                self.assertEqual([json.loads(page.readline())["type"] for _ in range(5)],
                                 ["hello", "device", "taken", "input", "status"])
            proc.stdin.write(GONE + END)
            proc.stdin.close()
            self.assertEqual([json.loads(l)["type"] for l in first.read().splitlines() if l], ["gone", "end"])

    @unittest.skipUnless(SAMPLES.is_dir(), "integration samples from phase-5-validation")
    def test_validation_streams(self):
        for name, expected in (("list", ["usable=False", "why=unclear", "End: done"]),
                               ("good", ["Unplugged", "#4 keys=[] buttons=[Mouse4] x=-512 y=256", "lost=1"]),
                               ("broken", ["keys=[W]", "keys=[]", "system_driver=unknown", "End: nothing_to_read"])):
            stream = (SAMPLES / (name + ".jsonl")).read_bytes()
            out = subprocess.check_output(PROGRAM, input=stream)
            for item in expected:
                self.assertIn(item.encode(), out)
            self.assertNotIn(b"\x1b", out)
            if name == "broken":
                self.assertNotIn(b"keys=[A]", out)


if __name__ == "__main__":
    unittest.main()

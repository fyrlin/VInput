#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the actual loopback server without a window or physical devices."""
import http.client
import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from urllib.parse import urlsplit


executable = str(Path(sys.argv.pop(1)).resolve())


class Live(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.config = self.root / "settings.cfg"
        self.runtime = self.root / "runtime"
        self.runtime.mkdir(mode=0o700)
        self.web = self.root / "ui/web"
        self.web.mkdir(parents=True)
        (self.web / "index.html").write_text("live")
        self.addCleanup(self.stop)
        self.start()

    def launch(self, port):
        return subprocess.Popen(
            [executable, "--config", str(self.config), "--root", str(self.root), "--port", str(port)],
            env={**os.environ, "XDG_RUNTIME_DIR": str(self.runtime)}, text=True,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def start(self, port=0):
        self.program = self.launch(port)
        url = urlsplit(self.program.stdout.readline().strip())
        self.assertEqual(url.hostname, "127.0.0.1")
        self.port = url.port
        self.host = url.netloc
        self.token = url.fragment.removeprefix("token=")
        self.assertGreaterEqual(len(self.token), 32)

    def stop(self):
        if self.program is None:
            return
        process, self.program = self.program, None
        process.stdin.close()
        try:
            self.assertEqual(process.wait(timeout=4), 0)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            process.stdout.close()

    def event(self, *lines):
        self.program.stdin.write("\n".join(lines) + "\nframe\n")
        self.program.stdin.flush()
        return json.loads(self.program.stdout.readline())

    def http(self, path, status, headers=None, body=None, stream=False):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        conn.request("GET" if body is None else "POST", path, body=body, headers=headers or {})
        response = conn.getresponse()
        self.assertEqual(response.status, status, path)
        self.assertEqual(response.getheader("X-Content-Type-Options"), "nosniff")
        self.assertEqual(response.getheader("X-Frame-Options"), "DENY")
        self.assertEqual(response.getheader("Cache-Control"), "no-store")
        self.assertIsNone(response.getheader("Access-Control-Allow-Origin"))
        if stream:
            self.addCleanup(response.close)
            return response
        with response:
            return response.read()

    def page(self, status=200):
        response = self.http("/api/stream", status, {"X-KBM-Token": self.token}, stream=status == 200)
        if status != 200:
            return None
        hello = json.loads(response.readline())
        self.assertEqual((hello["type"], hello["contract"]), ("hello", 1))
        self.assertIsInstance(hello["client"], int)
        frame = json.loads(response.readline())
        self.assertEqual((frame["type"], frame["state"]["schema"]), ("state", 2))
        return response, hello

    def post(self, page, op, status=202, **fields):
        body = json.dumps(dict(api=2, id=1, op=op, **fields))
        result = self.http("/api/request", status, {
            "X-KBM-Client": str(page[1]["client"]), "X-KBM-Token": self.token,
            "Origin": "http://" + self.host, "Content-Type": "application/json"}, body)
        self.assertEqual(result, b"")

    def line(self, page, kind, condition=lambda m: True):
        limit = time.monotonic() + 5
        while time.monotonic() < limit:
            message = json.loads(page[0].readline())
            if message["type"] == kind and condition(message.get(kind)):
                return message.get(kind)
        self.fail("no " + kind)

    def call(self, page, op, **fields):
        self.post(page, op, **fields)
        return self.line(page, "reply")

    def test_access_and_files(self):
        self.http("/", 302)
        for headers in [{}, {"X-KBM-Token": "x"*len(self.token)},
                        {"X-KBM-Token": self.token, "Host": "foreign.invalid"},
                        {"X-KBM-Token": self.token, "Origin": "null"},
                        {"X-KBM-Token": self.token, "Origin": "http://localhost:" + str(self.port)},
                        {"X-KBM-Token": self.token, "Origin": "https://foreign.invalid"}]:
            self.http("/api/stream", 403, headers)
            self.http("/api/request", 403, headers, "{}")
        self.http("/ui/web/index.html", 403, {"Host": "localhost:1"})
        self.assertEqual(self.http("/ui/web/index.html", 200, {"Host": "localhost:" + str(self.port)}), b"live")
        (self.root / "private.js").write_text("never served")
        (self.web / "link.js").symlink_to(self.root / "private.js")
        (self.web / "out").symlink_to(self.root)
        (self.web / "other.cfg").write_text("private")
        for path in ["../../private.js", "%2e%2e/private.js", "link.js", "out/private.js",
                     "other.cfg", "/index.html", "..%2fprivate.js", "index.html%00.js"]:
            self.http("/ui/web/" + path, 404)
        self.http("/private.js", 404)
        for path in ["ui/keyglyph-map.json", "assets/KeyGlyph/idle/svg/a.svg"]:
            file = self.root / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text("asset")
            self.assertEqual(self.http("/" + path, 200), b"asset")
        self.http("/api/request", 409, {"X-KBM-Token": self.token}, "{}")

    def test_limits_and_disconnection(self):
        pages = [self.page() for _ in range(4)]
        self.page(503)
        self.assertEqual(len({h["client"] for _, h in pages}), 4)
        self.assertEqual(self.call(pages[0], "capture_start", revision=0)["waiting"], True)
        pages[0][0].close()
        limit = time.monotonic() + 3
        while self.event()["capture"]["waiting"]:
            self.assertLess(time.monotonic(), limit)
        other = self.page()
        self.post(pages[0], "read", 409)
        self.assertTrue(self.call(other, "read")["ok"])
        self.stop()
        self.assertEqual(other[0].read()[-1:], b"")

    def test_request_limits(self):
        def raw(extra):
            sock = socket.create_connection(("127.0.0.1", self.port), timeout=6)
            self.addCleanup(sock.close)
            sock.sendall(("POST /api/request HTTP/1.1\r\nHost: " + self.host +
                          "\r\nX-KBM-Token: " + self.token + "\r\n" + extra).encode())
            return sock
        header = raw("X-Slow: ")
        body = raw("Content-Length: 24\r\nX-KBM-Client: 1\r\n\r\n{}")
        for extra, code in [("X-Long: " + "x"*8192, 431),
                            ("Content-Length: 65537\r\n\r\n", 413),
                            ("Content-Length: 0\r\nContent-Length: 1\r\n\r\n", 400),
                            ("Transfer-Encoding: chunked\r\n\r\n", 400)]:
            self.assertIn(str(code).encode(), raw(extra).recv(256))
        p = self.page()
        self.assertTrue(self.call(p, "read")["ok"])
        self.assertIsNone(self.line(p, "ping"))
        for sock in (header, body):
            self.assertIn(b"408", sock.recv(256))

    def test_slow_page(self):
        slow, fast = self.page(), self.page()
        for i in range(180):
            conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=4)
            conn.request("POST", "/api/request", body='{"api":2,"id":2,"op":"describe"}',
                         headers={"X-KBM-Token": self.token, "X-KBM-Client": str(slow[1]["client"])})
            with conn.getresponse() as r:
                if r.status == 409:
                    break
                self.assertEqual(r.status, 202)
            if i % 10 == 0:
                self.assertTrue(self.call(fast, "read")["ok"])
        else:
            self.fail("a page which never reads was not dropped")
        self.assertTrue(self.call(fast, "read")["ok"])

    def test_shared_input_and_persistence(self):
        a, b = self.page(), self.page()
        read = self.call(a, "read")
        self.assertEqual(read["file"], "missing")
        first = self.call(b, "read")
        default = read["config"]
        self.assertEqual(default["settings"]["mouse.sensitivity"], 1)
        self.assertEqual(default["bindings"]["vehicle"]["draw_weapon"], ["Tab:short"])
        self.assertEqual(default["bindings"]["boat"]["sharp_turn"], ["Space"])
        common = dict(context="gameplay", action="jump")
        draft = self.call(a, "rebind", config=default, slot=0, key="B", **common)["config"]
        self.assertEqual(self.call(a, "reset", config=draft, **common)["config"], default)
        draft["settings"]["mouse.sensitivity"] = 2.5
        revision = self.call(a, "apply", revision=read["applied_revision"], config=draft)["applied_revision"]
        self.assertFalse(self.config.exists())
        self.line(b, "state", lambda s: s["config_revision"] == revision)
        self.assertEqual(self.call(b, "apply", config=default, revision=first["applied_revision"])["error"], "stale")
        self.assertEqual(self.call(b, "save", revision=first["applied_revision"])["error"], "stale")
        frame = self.event("down B")
        self.assertTrue(any(k["held"] and k["action"] == "jump" for k in frame["bindings"]))
        self.event("up B", "context boat", "controller")
        self.line(b, "state", lambda s: s["device"] == "controller" and s["context"] == "boat")
        self.event("blur")
        self.assertEqual(self.call(a, "capture_start", revision=revision)["error"], "unfocused")
        self.event("focus")
        self.assertTrue(self.call(a, "capture_start", revision=revision)["waiting"])
        self.event("down E", "up E")
        self.assertEqual(self.line(a, "reply")["key"], "E")
        self.assertTrue(self.call(a, "save", revision=revision)["ok"])
        self.assertTrue(self.call(a, "apply", revision=revision, config=default)["ok"])
        self.event("reload")
        self.assertEqual(self.call(a, "save", revision=revision + 1)["error"], "stale")
        self.assertEqual(self.call(a, "read")["config"], draft)
        token = self.runtime / "kbm-workbench/live-token"
        self.assertEqual(stat.S_IMODE(token.parent.stat().st_mode), 0o700)
        self.assertEqual(stat.S_IMODE(token.stat().st_mode), 0o600)
        old = self.token
        with self.launch(self.port) as taken:
            self.assertEqual(taken.wait(timeout=4), 1)
        self.stop()
        self.start(self.port)
        self.assertEqual(self.token, old)
        c = self.page()
        self.assertNotEqual(c[1]["instance"], a[1]["instance"])
        self.post(a, "read", 409)
        result = self.call(c, "read")
        self.assertEqual(result["config"], draft)
        self.assertEqual(result["saved_config"], draft)


if __name__ == "__main__":
    unittest.main()
